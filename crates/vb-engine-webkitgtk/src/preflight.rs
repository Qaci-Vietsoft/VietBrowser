//! Start-up checks of the Linux engine (engine-host/runtime-availability-check, feasibility
//! finding S4).
//!
//! # Minimum WebKitGTK version
//!
//! The minimum is the highest "since" version among the WebKitGTK APIs the adapter calls:
//! **2.42**, set by `webkit_settings_set_feature_enabled` (used to switch off the screen wake
//! lock, finding S6). The next highest are 2.40 (`webkit_response_policy_decision_is_main_frame_main_resource`,
//! `query-permission-state` / `webkit_permission_state_query_finish`). The 2.42 symbols are
//! resolved at run time, after this check, so an older library reaches the check instead of
//! failing to load; 2.40 symbols are linked (the Linux package's dependency on the runtime
//! prevents anything older from being installed).
//!
//! # Sandbox pre-flight
//!
//! If the web process sandbox (bubblewrap) cannot start, WebKitGTK aborts the whole UI process
//! (S4) instead of failing a page. The pre-flight therefore refuses to start, with the browser's
//! own message, when unprivileged user namespaces are unavailable to `bwrap`, when `bwrap` or
//! `xdg-dbus-proxy` is missing, or when the runtime directory is so long that WebKit's proxy
//! socket paths would not fit a Unix socket address. There is never a fallback to an
//! unsandboxed content context.

use std::fmt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

/// A WebKitGTK version.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct RuntimeVersion {
    /// Major version.
    pub major: u32,
    /// Minor version.
    pub minor: u32,
    /// Micro version.
    pub micro: u32,
}

impl RuntimeVersion {
    /// A version.
    pub const fn new(major: u32, minor: u32, micro: u32) -> Self {
        RuntimeVersion {
            major,
            minor,
            micro,
        }
    }
}

impl fmt::Display for RuntimeVersion {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{}.{}.{}", self.major, self.minor, self.micro)
    }
}

/// The oldest WebKitGTK the adapter supports.
pub const MINIMUM_VERSION: RuntimeVersion = RuntimeVersion::new(2, 42, 0);

/// The API that sets [`MINIMUM_VERSION`].
pub const MINIMUM_VERSION_API: &str = "webkit_settings_set_feature_enabled";

/// Longest runtime directory for which WebKit's proxy sockets
/// (`<runtime dir>/webkitgtk/a11y-proxy-XXXXXX`, 28 more bytes) fit `sun_path` (107 bytes plus
/// the terminating NUL).
pub const MAX_RUNTIME_DIR_LEN: usize = 107 - "/webkitgtk/a11y-proxy-XXXXXX".len();

/// Why the engine refuses to start. Every variant is shown to the user by the shell as a native
/// message; none falls back to a weaker configuration.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum StartupError {
    /// The installed WebKitGTK is older than [`MINIMUM_VERSION`].
    RuntimeTooOld {
        /// What is installed.
        installed: RuntimeVersion,
        /// What the adapter requires.
        required: RuntimeVersion,
    },
    /// Unprivileged user namespaces are not available to the sandbox.
    UserNamespacesUnavailable {
        /// What was found.
        detail: String,
    },
    /// A program the sandbox needs is not installed.
    SandboxToolMissing {
        /// `bwrap` or `xdg-dbus-proxy`.
        tool: &'static str,
    },
    /// A trial sandbox could not be started.
    SandboxProbeFailed {
        /// What failed.
        detail: String,
    },
    /// The runtime directory is too long for WebKit's sandbox proxy sockets.
    RuntimeDirTooLong {
        /// The directory.
        path: PathBuf,
        /// Its length in bytes.
        len: usize,
        /// The longest that works.
        max: usize,
    },
    /// An engine data directory cannot be created or written.
    DataDirectory {
        /// The directory.
        path: PathBuf,
        /// The error.
        error: String,
    },
    /// Engine debugging or sandbox variables are still set (they must be scrubbed first).
    ForbiddenEnvironment {
        /// The variables.
        names: Vec<String>,
    },
    /// The engine configuration enables something on the forbidden list.
    ForbiddenConfiguration {
        /// The forbidden items.
        items: Vec<String>,
    },
    /// The engine could not be set up.
    Engine(String),
}

impl fmt::Display for StartupError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            StartupError::RuntimeTooOld {
                installed,
                required,
            } => write!(
                f,
                "WebKitGTK {installed} is installed, but VietBrowser requires WebKitGTK {required} \
                 or newer. Update the libwebkit2gtk-4.1 package."
            ),
            StartupError::UserNamespacesUnavailable { detail } => write!(
                f,
                "The web page sandbox needs unprivileged user namespaces, which this system does \
                 not allow ({detail})."
            ),
            StartupError::SandboxToolMissing { tool } => write!(
                f,
                "The web page sandbox needs the program {tool}, which is not installed."
            ),
            StartupError::SandboxProbeFailed { detail } => {
                write!(f, "The web page sandbox cannot start: {detail}")
            }
            StartupError::RuntimeDirTooLong { path, len, max } => write!(
                f,
                "The runtime directory {} is {len} bytes long; the web page sandbox needs at most \
                 {max}.",
                path.display()
            ),
            StartupError::DataDirectory { path, error } => write!(
                f,
                "The browser data directory {} cannot be created or written: {error}",
                path.display()
            ),
            StartupError::ForbiddenEnvironment { names } => write!(
                f,
                "Engine debugging or sandbox variables are set: {}",
                names.join(", ")
            ),
            StartupError::ForbiddenConfiguration { items } => write!(
                f,
                "The engine configuration enables forbidden options: {}",
                items.join(", ")
            ),
            StartupError::Engine(m) => write!(f, "The web engine could not start: {m}"),
        }
    }
}

impl std::error::Error for StartupError {}

/// Accepts `installed` if it is at least [`MINIMUM_VERSION`].
pub fn check_version(installed: RuntimeVersion) -> Result<(), StartupError> {
    if installed >= MINIMUM_VERSION {
        Ok(())
    } else {
        Err(StartupError::RuntimeTooOld {
            installed,
            required: MINIMUM_VERSION,
        })
    }
}

/// The start-up checks that need neither GTK nor an engine context, in order: no engine
/// variable is left in the environment (the shell scrubs them first), the runtime is recent
/// enough (`installed`, normally [`crate::installed_version`]), the web process sandbox can
/// start, the compiled-in engine configuration passes the forbidden-setting check, and the data
/// directories of `layout` exist and are writable (created if missing, reused otherwise).
///
/// The shell runs this before GTK starts (`EngineProvider::preflight`); [`crate::WebKitEngine`]
/// runs it again when it is created. A failure is the message the shell shows; nothing falls back
/// to an unsandboxed engine or to another directory.
pub fn preflight(
    layout: &crate::layout::DataLayout,
    installed: RuntimeVersion,
) -> Result<(), StartupError> {
    let forbidden = crate::environment::forbidden_present();
    if !forbidden.is_empty() {
        return Err(StartupError::ForbiddenEnvironment { names: forbidden });
    }
    check_version(installed)?;
    SandboxProbe::of_system().check()?;
    crate::config::EngineConfig::compiled_in()?;
    layout.ensure()
}

/// What the system offers the web process sandbox.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SandboxProbe {
    /// A kernel setting that disables unprivileged user namespaces, if one does.
    pub userns_disabled_by: Option<String>,
    /// The `bwrap` executable.
    pub bwrap: Option<PathBuf>,
    /// The `xdg-dbus-proxy` executable.
    pub dbus_proxy: Option<PathBuf>,
    /// The directory WebKit puts its proxy sockets in.
    pub runtime_dir: PathBuf,
    /// The result of running a trial sandbox with `bwrap` (`None` when not tried).
    pub trial: Option<Result<(), String>>,
}

impl SandboxProbe {
    /// Inspects this system, including a trial run of `bwrap` with the namespaces WebKit's web
    /// processes use.
    pub fn of_system() -> Self {
        let userns_disabled_by = userns_disabled_by(|p| std::fs::read_to_string(p).ok());
        let bwrap = find_program("bwrap");
        let dbus_proxy = find_program("xdg-dbus-proxy");
        let trial = bwrap.as_deref().map(trial_sandbox);
        SandboxProbe {
            userns_disabled_by,
            bwrap,
            dbus_proxy,
            runtime_dir: runtime_dir(),
            trial,
        }
    }

    /// Whether the sandbox can start.
    pub fn check(&self) -> Result<(), StartupError> {
        if self.bwrap.is_none() {
            return Err(StartupError::SandboxToolMissing { tool: "bwrap" });
        }
        if self.dbus_proxy.is_none() {
            return Err(StartupError::SandboxToolMissing {
                tool: "xdg-dbus-proxy",
            });
        }
        let len = self.runtime_dir.as_os_str().len();
        if len > MAX_RUNTIME_DIR_LEN {
            return Err(StartupError::RuntimeDirTooLong {
                path: self.runtime_dir.clone(),
                len,
                max: MAX_RUNTIME_DIR_LEN,
            });
        }
        match &self.trial {
            Some(Err(detail)) => Err(match &self.userns_disabled_by {
                Some(setting) => StartupError::UserNamespacesUnavailable {
                    detail: format!("{setting}; {detail}"),
                },
                None => StartupError::SandboxProbeFailed {
                    detail: detail.clone(),
                },
            }),
            Some(Ok(())) => Ok(()),
            None => match &self.userns_disabled_by {
                Some(setting) => Err(StartupError::UserNamespacesUnavailable {
                    detail: setting.clone(),
                }),
                None => Ok(()),
            },
        }
    }
}

/// The kernel setting that disables unprivileged user namespaces, if any. `read` returns a
/// `/proc/sys` file's contents.
pub fn userns_disabled_by(read: impl Fn(&str) -> Option<String>) -> Option<String> {
    for (file, off) in [
        ("/proc/sys/kernel/unprivileged_userns_clone", "0"),
        ("/proc/sys/user/max_user_namespaces", "0"),
    ] {
        if read(file).is_some_and(|v| v.trim() == off) {
            return Some(format!("{file} = {off}"));
        }
    }
    None
}

/// The runtime directory as GLib resolves it: `$XDG_RUNTIME_DIR`, else the user cache directory.
pub fn runtime_dir() -> PathBuf {
    if let Some(p) = std::env::var_os("XDG_RUNTIME_DIR").map(PathBuf::from)
        && p.is_absolute()
    {
        return p;
    }
    if let Some(p) = std::env::var_os("XDG_CACHE_HOME").map(PathBuf::from)
        && p.is_absolute()
    {
        return p;
    }
    std::env::var_os("HOME")
        .map(|h| PathBuf::from(h).join(".cache"))
        .unwrap_or_else(|| PathBuf::from("/"))
}

/// An executable in WebKit's install location (`/usr/bin`) or on `PATH`.
pub fn find_program(name: &str) -> Option<PathBuf> {
    let usr = Path::new("/usr/bin").join(name);
    let path_dirs = std::env::var_os("PATH")
        .map(|p| std::env::split_paths(&p).collect::<Vec<_>>())
        .unwrap_or_default();
    std::iter::once(usr)
        .chain(path_dirs.into_iter().map(|d| d.join(name)))
        .find(|p| is_executable(p))
}

fn is_executable(p: &Path) -> bool {
    use std::os::unix::fs::PermissionsExt;
    std::fs::metadata(p).is_ok_and(|m| m.is_file() && m.permissions().mode() & 0o111 != 0)
}

/// Runs `true` inside a bubblewrap sandbox with the namespaces WebKit's web processes use.
pub fn trial_sandbox(bwrap: &Path) -> Result<(), String> {
    let mut child = Command::new(bwrap)
        .args([
            "--unshare-user-try",
            "--unshare-pid",
            "--unshare-ipc",
            "--unshare-uts",
            "--unshare-net",
            "--die-with-parent",
            "--ro-bind",
            "/",
            "/",
            "--proc",
            "/proc",
            "--dev",
            "/dev",
            "--",
            "true",
        ])
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("cannot run {}: {e}", bwrap.display()))?;
    let deadline = Instant::now() + Duration::from_secs(10);
    loop {
        match child.try_wait() {
            Ok(Some(status)) if status.success() => return Ok(()),
            Ok(Some(status)) => {
                let mut err = String::new();
                if let Some(mut e) = child.stderr.take() {
                    use std::io::Read;
                    let _ = e.read_to_string(&mut err);
                }
                return Err(format!("bwrap exited with {status}: {}", err.trim()));
            }
            Ok(None) if Instant::now() < deadline => std::thread::sleep(Duration::from_millis(5)),
            Ok(None) => {
                let _ = child.kill();
                let _ = child.wait();
                return Err("bwrap did not finish within 10 s".into());
            }
            Err(e) => return Err(format!("waiting for bwrap: {e}")),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn minimum_is_2_42_set_by_the_feature_flag_api() {
        assert_eq!(MINIMUM_VERSION, RuntimeVersion::new(2, 42, 0));
        assert_eq!(MINIMUM_VERSION_API, "webkit_settings_set_feature_enabled");
    }

    #[test]
    fn versions_below_the_minimum_are_refused_with_both_versions() {
        assert!(check_version(RuntimeVersion::new(2, 42, 0)).is_ok());
        assert!(check_version(RuntimeVersion::new(2, 50, 4)).is_ok());
        assert!(check_version(RuntimeVersion::new(3, 0, 0)).is_ok());
        for old in [
            RuntimeVersion::new(2, 40, 5),
            RuntimeVersion::new(2, 41, 99),
        ] {
            let err = check_version(old).unwrap_err();
            assert_eq!(
                err,
                StartupError::RuntimeTooOld {
                    installed: old,
                    required: MINIMUM_VERSION
                }
            );
            let msg = err.to_string();
            assert!(
                msg.contains(&old.to_string()) && msg.contains("2.42.0"),
                "{msg}"
            );
        }
    }

    fn probe() -> SandboxProbe {
        SandboxProbe {
            userns_disabled_by: None,
            bwrap: Some("/usr/bin/bwrap".into()),
            dbus_proxy: Some("/usr/bin/xdg-dbus-proxy".into()),
            runtime_dir: "/run/user/1000".into(),
            trial: Some(Ok(())),
        }
    }

    #[test]
    fn sandbox_check_refuses_every_missing_prerequisite() {
        assert_eq!(probe().check(), Ok(()));
        let p = SandboxProbe {
            bwrap: None,
            trial: None,
            ..probe()
        };
        assert_eq!(
            p.check(),
            Err(StartupError::SandboxToolMissing { tool: "bwrap" })
        );
        let p = SandboxProbe {
            dbus_proxy: None,
            ..probe()
        };
        assert_eq!(
            p.check(),
            Err(StartupError::SandboxToolMissing {
                tool: "xdg-dbus-proxy"
            })
        );
        let long = format!("/tmp/{}", "x".repeat(MAX_RUNTIME_DIR_LEN));
        let p = SandboxProbe {
            runtime_dir: long.clone().into(),
            ..probe()
        };
        assert!(matches!(
            p.check(),
            Err(StartupError::RuntimeDirTooLong { len, max: 79, .. }) if len == long.len()
        ));
        let p = SandboxProbe {
            userns_disabled_by: Some("/proc/sys/kernel/unprivileged_userns_clone = 0".into()),
            trial: Some(Err("bwrap: No permissions to create new namespace".into())),
            ..probe()
        };
        assert!(matches!(
            p.check(),
            Err(StartupError::UserNamespacesUnavailable { .. })
        ));
        let p = SandboxProbe {
            trial: Some(Err("bwrap: setting up uid map: Permission denied".into())),
            ..probe()
        };
        assert!(matches!(
            p.check(),
            Err(StartupError::SandboxProbeFailed { .. })
        ));
    }

    #[test]
    fn runtime_dir_limit_matches_finding_s4() {
        // sun_path holds 108 bytes; WebKit appends "/webkitgtk/a11y-proxy-XXXXXX".
        assert_eq!(MAX_RUNTIME_DIR_LEN, 79);
    }

    #[test]
    fn user_namespace_settings_are_read_from_proc() {
        let off = |file: &str| (file == "/proc/sys/user/max_user_namespaces").then(|| "0\n".into());
        assert_eq!(
            userns_disabled_by(off).as_deref(),
            Some("/proc/sys/user/max_user_namespaces = 0")
        );
        let on = |file: &str| {
            Some(
                if file.ends_with("clone") {
                    "1"
                } else {
                    "63000"
                }
                .to_string(),
            )
        };
        assert_eq!(userns_disabled_by(on), None);
        assert_eq!(userns_disabled_by(|_| None), None);
    }
}
