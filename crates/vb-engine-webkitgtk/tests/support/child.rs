//! Runs each L3 test body in a fresh child process.
//!
//! GTK and WebKit keep process-wide state (one GTK main thread, one network process per data
//! directory, environment read once), so every test runs its body in a child process of the test
//! binary: `<binary> <test name> --exact`, with the variable [`CHILD_VAR`] naming the test. The
//! child gets fresh XDG directories (`HOME`, data, cache, config, state and a short runtime
//! directory) under a new directory in `/tmp`, no inherited `WEBKIT_*`/`JSC_*` variables, and
//! `WEBKIT_FORCE_SANDBOX=1` as the shell sets it.
//!
//! In hermetic mode (the default) the child runs inside an outer `bwrap` that changes nothing but
//! name resolution and the trust store: `/etc/hosts` maps the test host names to 127.0.0.1, other
//! names do not resolve (no DNS server), and the system CA bundle is replaced by the throwaway
//! test CA. WebKit's own sandbox nests inside it unchanged. Tests never reach the network beyond
//! localhost.
//!
//! Each child also gets its own D-Bus session (`dbus-run-session`), so that the services the
//! engine has the bus start (the accessibility bus) belong to the child and write into its
//! captured output, not into the test binary's.
//!
//! The parent passes only if the child exits successfully having run exactly one passing test.
//! Lines the child prints starting with `VB-L3:` (measurements) are copied to the file named by
//! `VB_L3_REPORT`, and to the parent's standard error unless that is the same file as its standard
//! output (`xvfb-run` merges them, and test runners read outcomes from standard output).

use super::certs;
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

/// Names the test a child process runs.
pub const CHILD_VAR: &str = "VB_L3_CHILD";
/// The directory of the test certificates, passed to the child.
pub const CERTS_VAR: &str = "VB_L3_CERTS";
/// The per-test scratch directory, passed to the child.
pub const SCRATCH_VAR: &str = "VB_L3_SCRATCH";

/// Host names the hermetic `/etc/hosts` maps to 127.0.0.1.
pub const TEST_HOSTS: &[&str] = &[
    "vb-a.test",
    "vb-b.test",
    "vb-hsts.test",
    "vb-bad.test",
    "vb-wrong.test",
];

/// How a child runs.
#[derive(Debug, Clone)]
pub struct ChildOpts {
    /// Run inside the outer `bwrap` (test hosts, test CA, no DNS).
    pub hermetic: bool,
    /// Extra environment for the child.
    pub env: Vec<(String, String)>,
    /// Kill the child after this long.
    pub timeout: Duration,
}

impl Default for ChildOpts {
    fn default() -> Self {
        ChildOpts {
            hermetic: true,
            env: Vec::new(),
            timeout: Duration::from_secs(180),
        }
    }
}

/// Whether this process is the child for test `name`.
pub fn is_child(name: &str) -> bool {
    std::env::var(CHILD_VAR).is_ok_and(|v| v == name)
}

/// The scratch directory of the running child test.
pub fn scratch() -> PathBuf {
    PathBuf::from(std::env::var(SCRATCH_VAR).expect("running in an L3 child"))
}

/// Prints a measurement line the parent copies to the run log.
pub fn report(line: impl AsRef<str>) {
    println!("VB-L3: {}", line.as_ref());
}

/// Runs `body` in a child process for test `name` (the `#[test]` function's name).
pub fn run(name: &str, opts: ChildOpts, body: impl FnOnce()) {
    if is_child(name) {
        body();
        return;
    }
    let out = spawn(name, &opts);
    copy_reports(&out.output);
    if !out.ok {
        panic!(
            "L3 child for `{name}` failed ({}):\n{}",
            out.status,
            tail(&out.output, 400)
        );
    }
}

/// Runs the child for `name` and returns its output without judging it (tests that expect a
/// child to fail, such as a refused start).
pub fn run_raw(name: &str, opts: ChildOpts) -> ChildOutput {
    spawn(name, &opts)
}

/// What a child did.
#[derive(Debug)]
pub struct ChildOutput {
    /// Exit status text.
    pub status: String,
    /// Exited successfully having run exactly one passing test.
    pub ok: bool,
    /// Standard output and error, interleaved per stream.
    pub output: String,
}

fn spawn(name: &str, opts: &ChildOpts) -> ChildOutput {
    let exe = std::env::current_exe().expect("test binary path");
    let tmp = tempfile::Builder::new()
        .prefix("vbl3-")
        .tempdir_in("/tmp")
        .expect("scratch directory");
    let root = tmp.path();
    let dirs = ["home", "data", "cache", "config", "state", "run", "scratch"];
    for d in dirs {
        std::fs::create_dir_all(root.join(d)).expect("scratch subdirectory");
    }
    set_mode(&root.join("run"), 0o700);
    let certs = certs::dir();

    let mut argv: Vec<String> = Vec::new();
    if std::env::var_os("DISPLAY").is_none() {
        argv.extend(["xvfb-run", "-a", "-s", "-screen 0 1600x1000x24"].map(String::from));
    }
    if opts.hermetic {
        write(root.join("hosts"), &hosts_file());
        write(root.join("nsswitch.conf"), "hosts: files\n");
        write(root.join("resolv.conf"), "nameserver 127.0.0.9\n");
        let bwrap = ["/usr/bin/bwrap", "/bin/bwrap"]
            .iter()
            .find(|p| Path::new(p).exists())
            .expect("bwrap is installed (the engine sandbox needs it too)");
        argv.push((*bwrap).to_string());
        // `--dev-bind / /` first: the binds after it win.
        argv.extend(["--dev-bind", "/", "/", "--die-with-parent"].map(String::from));
        for (src, dst) in [
            (root.join("hosts"), "/etc/hosts"),
            (root.join("nsswitch.conf"), "/etc/nsswitch.conf"),
            (root.join("resolv.conf"), "/etc/resolv.conf"),
            (certs.join("ca.pem"), "/etc/ssl/certs/ca-certificates.crt"),
        ] {
            argv.push("--ro-bind".into());
            argv.push(src.display().to_string());
            argv.push(dst.into());
        }
        argv.push("--".into());
    }
    if let Some(dbus) = in_path("dbus-run-session") {
        argv.extend([dbus.display().to_string(), "--".into()]);
    }
    argv.push(exe.display().to_string());
    argv.extend([name, "--exact", "--test-threads=1", "--nocapture"].map(String::from));

    let mut cmd = Command::new(&argv[0]);
    cmd.args(&argv[1..]);
    for (k, _) in std::env::vars_os() {
        let k = k.to_string_lossy().into_owned();
        if k.starts_with("WEBKIT_")
            || k.starts_with("JSC_")
            || vb_security::forbidden::ENGINE_ENV_VARS.contains(&k.as_str())
        {
            cmd.env_remove(&k);
        }
    }
    cmd.env(CHILD_VAR, name)
        .env(CERTS_VAR, &certs)
        .env(SCRATCH_VAR, root.join("scratch"))
        .env("HOME", root.join("home"))
        .env("XDG_DATA_HOME", root.join("data"))
        .env("XDG_CACHE_HOME", root.join("cache"))
        .env("XDG_CONFIG_HOME", root.join("config"))
        .env("XDG_STATE_HOME", root.join("state"))
        .env("XDG_RUNTIME_DIR", root.join("run"))
        .env("XDG_DOWNLOAD_DIR", root.join("scratch/downloads"))
        .env("GDK_BACKEND", "x11")
        .env("NO_AT_BRIDGE", "1")
        .env("RUST_BACKTRACE", "1")
        // As the shell sets it before GTK starts.
        .env("WEBKIT_FORCE_SANDBOX", "1")
        .env_remove("GTK_MODULES")
        .stdin(Stdio::null())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());
    for (k, v) in &opts.env {
        cmd.env(k, v);
    }
    let started = Instant::now();
    let mut child = match cmd.spawn() {
        Ok(c) => c,
        Err(e) => {
            return ChildOutput {
                status: format!("cannot start {}: {e}", argv[0]),
                ok: false,
                output: String::new(),
            };
        }
    };
    let mut so = child.stdout.take().expect("piped stdout");
    let mut se = child.stderr.take().expect("piped stderr");
    let t_out = std::thread::spawn(move || {
        let mut s = Vec::new();
        let _ = so.read_to_end(&mut s);
        s
    });
    let t_err = std::thread::spawn(move || {
        let mut s = Vec::new();
        let _ = se.read_to_end(&mut s);
        s
    });
    let status = loop {
        match child.try_wait() {
            Ok(Some(s)) => break Some(s),
            Ok(None) if started.elapsed() > opts.timeout => {
                let _ = child.kill();
                let _ = child.wait();
                break None;
            }
            Ok(None) => std::thread::sleep(Duration::from_millis(50)),
            Err(_) => break None,
        }
    };
    let out = String::from_utf8_lossy(&t_out.join().unwrap_or_default()).into_owned();
    let err = String::from_utf8_lossy(&t_err.join().unwrap_or_default()).into_owned();
    let output = format!("{out}\n--- stderr ---\n{err}");
    let (status, success) = match status {
        Some(s) => (s.to_string(), s.success()),
        None => (format!("timed out after {:?}", opts.timeout), false),
    };
    let ok = success && out.contains("test result: ok. 1 passed; 0 failed");
    drop(tmp);
    ChildOutput { status, ok, output }
}

fn hosts_file() -> String {
    let mut s = String::from("127.0.0.1 localhost\n::1 localhost\n");
    for h in TEST_HOSTS {
        s.push_str(&format!("127.0.0.1 {h}\n"));
    }
    s
}

fn write(path: PathBuf, text: &str) {
    std::fs::write(&path, text).unwrap_or_else(|e| panic!("writing {}: {e}", path.display()));
}

fn set_mode(path: &Path, mode: u32) {
    use std::os::unix::fs::PermissionsExt;
    let _ = std::fs::set_permissions(path, std::fs::Permissions::from_mode(mode));
}

/// Copies the child's `VB-L3:` lines to this process's standard error (opened as a file, so
/// libtest's output capture does not hold them back) and, when `VB_L3_REPORT` names a file,
/// appends them there.
pub fn copy_reports(output: &str) {
    let lines: Vec<&str> = output
        .lines()
        .filter_map(|l| l.find("VB-L3:").map(|i| &l[i..]))
        .collect();
    if lines.is_empty() {
        return;
    }
    let mut targets: Vec<std::fs::File> = Vec::new();
    if !stderr_is_stdout()
        && let Ok(f) = std::fs::OpenOptions::new().append(true).open("/dev/stderr")
    {
        targets.push(f);
    }
    if let Some(path) = std::env::var_os("VB_L3_REPORT")
        && let Ok(f) = std::fs::OpenOptions::new()
            .create(true)
            .append(true)
            .open(path)
    {
        targets.push(f);
    }
    for t in &mut targets {
        for line in &lines {
            let _ = writeln!(t, "{line}");
        }
    }
}

/// Whether this process's standard error is the same file as its standard output.
fn stderr_is_stdout() -> bool {
    let id = |fd: libc::c_int| {
        // SAFETY: libc FFI; fstat(2) on a standard descriptor into a zeroed, owned stat buffer.
        let mut st: libc::stat = unsafe { std::mem::zeroed() };
        // SAFETY: as above; `st` is valid for writes.
        (unsafe { libc::fstat(fd, &mut st) } == 0).then_some((st.st_dev, st.st_ino))
    };
    matches!((id(1), id(2)), (Some(a), Some(b)) if a == b)
}

/// The first `name` in `PATH`.
fn in_path(name: &str) -> Option<PathBuf> {
    std::env::var_os("PATH").and_then(|p| {
        std::env::split_paths(&p)
            .map(|d| d.join(name))
            .find(|f| f.is_file())
    })
}

fn tail(text: &str, lines: usize) -> String {
    let all: Vec<&str> = text.lines().collect();
    all[all.len().saturating_sub(lines)..].join("\n")
}
