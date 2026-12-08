//! Start-up of the WebKitGTK adapter (task 5.1, L3-linux): the runtime version check, the data
//! directories of the two engine environments, separate storage, the engine-variable guard and
//! the hardening of the content context. Each test runs in its own child process (`support`).

#![cfg(feature = "real-engine")]

mod support;

use gtk::prelude::*;
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::Duration;
use support::child::{self, ChildOpts};
use support::harness::{GtkHarness, outcome, spin, spin_until};
use vb_engine::{EngineHost, EnvKind, NavOutcome};
use vb_engine_webkitgtk::{
    DataLayout, EngineOptions, MINIMUM_VERSION, RuntimeVersion, StartupError, WebKitEngine,
    installed_version, preflight,
};
use vb_security::events::{MemorySink, SecurityEvent};
use webkit2gtk::{SettingsExt, WebContextExt, WebViewExt, WebsiteDataManagerExt};

fn layout() -> DataLayout {
    DataLayout::from_env().expect("layout from the child's XDG variables")
}

fn exists_any(layout: &DataLayout) -> Vec<PathBuf> {
    layout
        .directories()
        .iter()
        .filter(|d| d.exists())
        .map(|d| d.to_path_buf())
        .collect()
}

// covers: engine-host/runtime-availability-check#runtime-present
#[test]
fn runtime_present() {
    child::run("runtime_present", ChildOpts::default(), || {
        let installed = installed_version();
        child::report(format!(
            "installed WebKitGTK {installed}, minimum {MINIMUM_VERSION}"
        ));
        assert!(installed >= MINIMUM_VERSION);
        // The pre-flight the shell runs before GTK passes on this system...
        preflight::preflight(&layout(), installed).expect("pre-flight passes");
        // ...and the browser window opens normally: the adapter starts in a window and loads a
        // page.
        let mut h = GtkHarness::with_chrome();
        let view = h.content_view();
        let url = h.servers.https_url("vb-a.test", "/titled/present");
        h.load_ok(view, &url);
        assert!(h.window.is_visible());
        assert!(
            h.engine
                .web_view(view)
                .is_some_and(|w| w.is_mapped() && w.uri().is_some_and(|u| u.as_str() == url))
        );
    });
}

// covers: engine-host/runtime-availability-check#runtime-below-minimum-version
#[test]
fn runtime_below_minimum_version() {
    child::run(
        "runtime_below_minimum_version",
        ChildOpts::default(),
        || {
            let old = RuntimeVersion {
                major: 2,
                minor: 40,
                micro: 0,
            };
            let layout = layout();
            // The shell's pre-flight, before GTK.
            let err = preflight::preflight(&layout, old).expect_err("2.40 is refused");
            assert_eq!(
                err,
                StartupError::RuntimeTooOld {
                    installed: old,
                    required: MINIMUM_VERSION
                }
            );
            let message = err.to_string();
            assert!(
                message.contains("2.40.0") && message.contains(&MINIMUM_VERSION.to_string()),
                "the message names both versions: {message}"
            );
            // The adapter itself refuses too (stubbed version source), before creating anything.
            let sink = MemorySink::new();
            let mut opts = EngineOptions::new(layout.clone(), Arc::new(sink));
            opts.runtime_version = || RuntimeVersion {
                major: 2,
                minor: 40,
                micro: 0,
            };
            match WebKitEngine::new(opts) {
                Err(StartupError::RuntimeTooOld {
                    installed,
                    required,
                }) => {
                    assert_eq!(installed, old);
                    assert_eq!(required, MINIMUM_VERSION);
                }
                other => panic!("expected RuntimeTooOld, got {:?}", other.err()),
            }
            assert!(
                exists_any(&layout).is_empty(),
                "nothing is created for a refused runtime: {:?}",
                exists_any(&layout)
            );
            child::report(format!("refused runtime message: {message}"));
        },
    );
}

// covers: engine-host/engine-environments#first-launch-creates-data-directories
#[test]
fn first_launch_creates_data_directories() {
    const NAME: &str = "first_launch_creates_data_directories";
    if child::is_child(NAME) {
        launch_phase();
        return;
    }
    // Two launches on one profile: two child processes sharing the XDG data and cache homes.
    let shared = tempfile::Builder::new()
        .prefix("vbl3-prof-")
        .tempdir_in("/tmp")
        .expect("shared profile");
    let data = shared.path().join("data");
    let cache = shared.path().join("cache");
    std::fs::create_dir_all(&data).expect("data home");
    std::fs::create_dir_all(&cache).expect("cache home");
    for phase in ["first", "second"] {
        let opts = ChildOpts {
            env: vec![
                ("XDG_DATA_HOME".into(), data.display().to_string()),
                ("XDG_CACHE_HOME".into(), cache.display().to_string()),
                ("VB_L3_PHASE".into(), phase.into()),
            ],
            ..ChildOpts::default()
        };
        child::run(NAME, opts, launch_phase);
    }
}

/// One launch of [`first_launch_creates_data_directories`] (phase `VB_L3_PHASE`).
fn launch_phase() {
    let phase = std::env::var("VB_L3_PHASE").expect("phase");
    let layout = layout();
    if phase == "first" {
        assert!(
            exists_any(&layout).is_empty(),
            "a first launch starts without directories"
        );
    } else {
        assert_eq!(exists_any(&layout).len(), 4, "the second launch finds them");
    }
    let mut h = GtkHarness::with_chrome();
    // Separate directories for the chrome and the content environment, under the
    // per-user data location.
    let dirs = layout.directories();
    for d in dirs {
        assert!(d.is_dir(), "{} exists", d.display());
    }
    let data_home = PathBuf::from(std::env::var("XDG_DATA_HOME").unwrap());
    assert!(
        layout
            .chrome_data
            .starts_with(data_home.join("vietbrowser"))
    );
    assert!(
        layout
            .content_data
            .starts_with(data_home.join("vietbrowser"))
    );
    for (i, a) in dirs.iter().enumerate() {
        for b in &dirs[i + 1..] {
            assert!(
                !a.starts_with(b) && !b.starts_with(a),
                "{} and {} overlap",
                a.display(),
                b.display()
            );
        }
    }
    let view = h.content_view();
    if phase == "first" {
        let url = h.servers.https_url("vb-a.test", "/set-cookie");
        h.load_ok(view, &url);
        // The content environment wrote into its own directory.
        assert!(
            spin_until(Duration::from_secs(5), || layout
                .content_data
                .join("cookies.sqlite")
                .exists()),
            "cookies.sqlite in the content data directory"
        );
        spin(Duration::from_millis(1500));
        child::report(format!(
            "first launch created {:?}",
            layout
                .directories()
                .iter()
                .map(|d| d.display().to_string())
                .collect::<Vec<_>>()
        ));
    } else {
        // Reused across launches: the cookie the first launch stored is sent again.
        let url = h.servers.https_url("vb-a.test", "/cookie");
        h.load_ok(view, &url);
        let cookie = h.page_state_of(view, "cookie").unwrap_or_default();
        assert!(
            cookie.contains("vbcookie=persisted"),
            "cookie from the first launch: {cookie:?}"
        );
    }
}

// covers: engine-host/engine-environments#data-directory-not-writable
#[test]
fn data_directory_not_writable() {
    child::run("data_directory_not_writable", ChildOpts::default(), || {
        let layout = layout();
        let sink = MemorySink::new();
        // 1. The directory cannot be created: a file is in the way.
        let blocker = layout.content_data.parent().unwrap().parent().unwrap();
        std::fs::create_dir_all(blocker.parent().unwrap()).unwrap();
        std::fs::write(blocker, b"not a directory").unwrap();
        let opts = EngineOptions::new(layout.clone(), Arc::new(sink.clone()));
        let Err(err) = WebKitEngine::new(opts) else {
            panic!("the adapter started");
        };
        check_names(&err, &layout.content_data);
        assert_eq!(
            preflight::preflight(&layout, installed_version())
                .err()
                .as_ref()
                .map(ToString::to_string),
            Some(err.to_string())
        );
        // No fallback: nothing after the failing directory was created elsewhere.
        assert!(!layout.content_cache.exists(), "no content cache created");
        std::fs::remove_file(blocker).unwrap();

        // 2. The directory exists but cannot be written.
        std::fs::create_dir_all(&layout.content_data).unwrap();
        set_mode(&layout.content_data, 0o500);
        let opts = EngineOptions::new(layout.clone(), Arc::new(sink));
        let Err(err) = WebKitEngine::new(opts) else {
            panic!("the adapter started");
        };
        check_names(&err, &layout.content_data);
        assert!(
            std::fs::read_dir(&layout.content_data)
                .unwrap()
                .next()
                .is_none(),
            "nothing written into the read-only directory"
        );
        set_mode(&layout.content_data, 0o700);
        child::report(format!("unwritable data directory message: {err}"));
    });
}

fn check_names(err: &StartupError, path: &Path) {
    match err {
        StartupError::DataDirectory { path: p, .. } => assert_eq!(p, path),
        other => panic!("expected DataDirectory, got {other:?}"),
    }
    assert!(
        err.to_string().contains(&path.display().to_string()),
        "the message names the path: {err}"
    );
}

fn set_mode(path: &Path, mode: u32) {
    use std::os::unix::fs::PermissionsExt;
    std::fs::set_permissions(path, std::fs::Permissions::from_mode(mode)).unwrap();
}

// covers: trust-boundaries/separate-engine-environments#storage-is-not-shared
#[test]
fn storage_is_not_shared() {
    child::run("storage_is_not_shared", ChildOpts::default(), || {
        let mut h = GtkHarness::with_chrome();
        let origin_page = h.servers.https_url("vb-a.test", "/titled/chrome-store");
        // The chrome environment stores values: in an internal page, and (as the strongest case)
        // under the very origin the content page will use.
        let chrome = h
            .engine
            .create_view(vb_engine::CreateView {
                env: EnvKind::Chrome,
                host: support::harness::HOST,
                popup_for: None,
            })
            .expect("a chrome view");
        h.engine.set_visible(chrome, true);
        let internal = "vietbrowser://settings/";
        let ev = h.load(chrome, internal);
        assert_eq!(outcome(&ev, chrome), Some(NavOutcome::Succeeded));
        let stored = h
            .eval(
                chrome,
                "(function () { try { localStorage.setItem('secret', 'chrome-value'); return localStorage.getItem('secret'); } catch (e) { return 'error:' + e.name; } })()",
            )
            .unwrap();
        child::report(format!("internal page localStorage: {stored:?}"));
        h.load_ok(chrome, &origin_page);
        let stored = h
            .eval(
                chrome,
                "localStorage.setItem('secret', 'chrome-value'); document.cookie = 'chromecookie=1; path=/; max-age=600'; localStorage.getItem('secret')",
            )
            .unwrap();
        assert_eq!(stored.as_deref(), Some("chrome-value"));

        // A web page in a tab reads local storage: its own origin (the same origin as above)
        // and nothing else is reachable.
        let view = h.content_view();
        let read_page = h.servers.https_url("vb-a.test", "/titled/content-read");
        h.load_ok(view, &read_page);
        let seen = h
            .eval(
                view,
                "JSON.stringify({ secret: localStorage.getItem('secret'), length: localStorage.length, cookie: document.cookie })",
            )
            .unwrap()
            .unwrap();
        let v: serde_json::Value = serde_json::from_str(&seen).unwrap();
        assert!(v["secret"].is_null(), "chrome value visible: {seen}");
        assert_eq!(v["length"], 0, "{seen}");
        assert!(
            !v["cookie"].as_str().unwrap_or("").contains("chromecookie"),
            "{seen}"
        );
        // The content request did not carry the chrome's cookie either.
        let sent = h.servers.requests_to("/titled/content-read");
        assert!(!sent.is_empty());
        assert!(
            sent.iter()
                .all(|r| !r.header("cookie").unwrap_or("").contains("chromecookie"))
        );
        // The internal page's storage is not reachable from content: the scheme is not loadable.
        assert!(
            h.engine
                .navigate(view, &vb_engine::Url::parse(internal).unwrap())
                .is_err()
        );
        // On disk the content environment holds nothing of the chrome's.
        spin(Duration::from_millis(500));
        assert!(
            !dir_contains(&h.layout.content_data, b"chrome-value"),
            "the content data directory holds the chrome's value"
        );
        h.engine.close_view(view);
        h.engine.close_view(chrome);
    });
}

fn dir_contains(dir: &Path, needle: &[u8]) -> bool {
    let Ok(entries) = std::fs::read_dir(dir) else {
        return false;
    };
    entries.flatten().any(|e| {
        let p = e.path();
        if p.is_dir() {
            dir_contains(&p, needle)
        } else {
            std::fs::read(&p).is_ok_and(|b| b.windows(needle.len()).any(|w| w == needle))
        }
    })
}

// covers: trust-boundaries/forbidden-engine-configuration#engine-debugging-enabled-through-the-environment
#[test]
fn engine_debugging_enabled_through_the_environment() {
    // Two distinct free ports: both listeners are held while the ports are read.
    let (l1, l2) = (
        std::net::TcpListener::bind("127.0.0.1:0").unwrap(),
        std::net::TcpListener::bind("127.0.0.1:0").unwrap(),
    );
    let (p1, p2) = (
        l1.local_addr().unwrap().port(),
        l2.local_addr().unwrap().port(),
    );
    drop((l1, l2));
    let opts = ChildOpts {
        env: vec![
            ("WEBKIT_INSPECTOR_SERVER".into(), format!("127.0.0.1:{p1}")),
            (
                "WEBKIT_INSPECTOR_HTTP_SERVER".into(),
                format!("127.0.0.1:{p2}"),
            ),
            (
                "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS".into(),
                "1".into(),
            ),
            ("VB_L3_PORTS".into(), format!("{p1},{p2}")),
        ],
        ..ChildOpts::default()
    };
    child::run(
        "engine_debugging_enabled_through_the_environment",
        opts,
        || {
            let names = [
                "WEBKIT_INSPECTOR_SERVER",
                "WEBKIT_INSPECTOR_HTTP_SERVER",
                "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS",
            ];
            let sink = MemorySink::new();
            // A shell that forgot the scrub: the adapter refuses to start and says why.
            let opts = EngineOptions::new(layout(), Arc::new(sink.clone()));
            match WebKitEngine::new(opts) {
                Err(StartupError::ForbiddenEnvironment { names: found }) => {
                    for n in names {
                        assert!(found.iter().any(|f| f == n), "{n} reported: {found:?}");
                    }
                }
                other => panic!("expected ForbiddenEnvironment, got {:?}", other.err()),
            }
            // The shell's scrub, before GTK starts: each variable is removed and named in a
            // security diagnostics event.
            // SAFETY: test child process; the only other thread (libtest's main thread) waits for
            // this test and reads no environment variable; GTK has not started.
            let removed =
                unsafe { vb_engine_webkitgtk::environment::scrub_engine_environment(&sink) };
            for n in names {
                assert!(removed.iter().any(|r| r == n));
                assert!(std::env::var_os(n).is_none());
                assert!(
                sink.events().iter().any(
                    |e| matches!(e, SecurityEvent::EnvironmentVariableIgnored { name } if name == n)
                ),
                "event for {n}"
            );
            }
            // The variables have no effect on the engine: it starts sandboxed, pages load, and no
            // inspector endpoint listens.
            let mut h = GtkHarness::new();
            let view = h.content_view();
            let url = h.servers.https_url("vb-a.test", "/titled/inspect-me");
            h.load_ok(view, &url);
            let ports = std::env::var("VB_L3_PORTS").unwrap();
            for p in ports.split(',') {
                let addr: std::net::SocketAddr = format!("127.0.0.1:{p}").parse().unwrap();
                assert!(
                    std::net::TcpStream::connect_timeout(&addr, Duration::from_millis(500))
                        .is_err(),
                    "something listens on the inspector port {p}"
                );
            }
            let pid = h.web_process_of(view).expect("the page's web process");
            assert!(sandboxed(pid), "web process {pid} is not in the sandbox");
            child::report(format!(
                "scrubbed {removed:?}; web process {pid} sandboxed; inspector ports {ports} closed"
            ));
        },
    );
}

/// Whether `pid` runs in a pid namespace of its own (WebKit's bubblewrap sandbox) under `bwrap`.
fn sandboxed(pid: i32) -> bool {
    let ns = |p: &str| std::fs::read_link(format!("/proc/{p}/ns/pid")).ok();
    let own = ns("self");
    let theirs = ns(&pid.to_string());
    let parent_is_bwrap = support::harness::all_procs()
        .iter()
        .find(|p| p.0 == pid)
        .and_then(|p| {
            support::harness::all_procs()
                .into_iter()
                .find(|q| q.0 == p.1)
        })
        .is_some_and(|pp| pp.2 == "bwrap");
    own.is_some() && theirs.is_some() && own != theirs && parent_is_bwrap
}

/// The content context's hardening (tasks 5.1; findings S6, S7): sandbox on, automation off,
/// TLS errors fail, forbidden settings off, no script message handler, wake lock disabled,
/// permission queries answered "denied".
#[test]
fn content_context_is_hardened() {
    child::run("content_context_is_hardened", ChildOpts::default(), || {
        let mut h = GtkHarness::new();
        let ctx = h.engine.content_context();
        assert!(ctx.is_sandbox_enabled());
        assert!(!ctx.is_automation_allowed());
        let data = ctx.website_data_manager().expect("data manager");
        assert_eq!(data.tls_errors_policy(), webkit2gtk::TLSErrorsPolicy::Fail);
        assert_eq!(
            data.base_data_directory()
                .map(|d| PathBuf::from(d.as_str())),
            Some(h.layout.content_data.clone())
        );
        let view = h.content_view();
        let web = h.engine.web_view(view).unwrap();
        let s = support::harness::settings_of(&web);
        assert!(!s.enables_developer_extras());
        assert!(!s.allows_file_access_from_file_urls());
        assert!(!s.allows_universal_access_from_file_urls());
        assert!(!s.enables_write_console_messages_to_stdout());
        assert!(!s.is_javascript_can_access_clipboard());
        let url = h.servers.https_url("vb-a.test", "/titled/hardened");
        h.load_ok(view, &url);
        let probe = h
            .eval(
                view,
                "JSON.stringify({ handlers: !!(window.webkit && window.webkit.messageHandlers), wakeLock: typeof navigator.wakeLock })",
            )
            .unwrap()
            .unwrap();
        let v: serde_json::Value = serde_json::from_str(&probe).unwrap();
        assert_eq!(v["handlers"], false, "{probe}");
        h.eval(
            view,
            "['geolocation', 'notifications', 'camera', 'microphone'].forEach(function (n) {\
               navigator.permissions.query({ name: n }).then(function (s) { vbSet('query.' + n, s.state); },\
                 function (e) { vbSet('query.' + n, 'error:' + e.name); }); });\
             if (navigator.wakeLock) { navigator.wakeLock.request('screen').then(function () { vbSet('wake', 'granted'); },\
               function (e) { vbSet('wake', 'rejected:' + e.name); }); } else { vbSet('wake', 'absent'); }\
             'ok'",
        )
        .unwrap();
        assert!(spin_until(Duration::from_secs(5), || h
            .page_state_of(view, "wake")
            .is_some()));
        let geo = h.page_state_of(view, "query.geolocation");
        let wake = h.page_state_of(view, "wake");
        child::report(format!(
            "permission queries: geolocation {geo:?}, notifications {:?}, camera {:?}, microphone {:?}; wake lock {wake:?} (typeof {})",
            h.page_state_of(view, "query.notifications"),
            h.page_state_of(view, "query.camera"),
            h.page_state_of(view, "query.microphone"),
            v["wakeLock"]
        ));
        // The adapter answers "denied"; WebKit 2.50 shows pages "prompt" instead (its
        // anti-fingerprinting rule), so the check is that nothing reads as granted.
        for kind in ["geolocation", "notifications", "camera", "microphone"] {
            let state = h.page_state_of(view, &format!("query.{kind}"));
            assert!(
                matches!(state.as_deref(), Some("denied" | "prompt")),
                "{kind}: {state:?}"
            );
        }
        assert_ne!(wake.as_deref(), Some("granted"));
        assert_eq!(v["wakeLock"], "undefined", "{probe}");
    });
}
