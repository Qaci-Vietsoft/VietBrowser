//! VietBrowser for Linux (binary `vietbrowser`; feature `shell`).
//!
//! Start-up order (design D5, D6; feasibility findings S1, S4, S5):
//!
//! 1. Remove engine debugging and inspection variables from the environment, while the process
//!    has one thread (the `e2e` test build keeps the two WebDriver needs).
//! 2. Force the WebKitGTK web-process sandbox on for every engine context, the chrome's included.
//! 3. Resolve and create the data directories, open the diagnostics log and record what step 1
//!    removed.
//! 4. The engine adapter's pre-flight checks (runtime version, sandbox prerequisites). A failure
//!    is shown in a native dialog with the browser's own message, and the browser does not start.
//! 5. GTK and Tauri; the core, storage and the adapter run on the GTK main thread.

use std::process::ExitCode;
use std::sync::Arc;
use vb_app::paths::DataDirs;
use vb_app::shell::engine::EngineProvider;
use vb_app::shell::{self, Boot, ChromeOnlyProvider};
use vb_app::startup;
use vb_core::diagnostics::{DiagnosticsLog, Field};
use vb_security::events::{MemorySink, SecuritySink};

/// The engine adapter of this build. Until the WebKitGTK adapter is plugged in (task 5.7), the
/// shell runs with an engine host that has no web views.
fn provider() -> Box<dyn EngineProvider> {
    Box::new(ChromeOnlyProvider)
}

fn main() -> ExitCode {
    let early = MemorySink::new();
    // SAFETY: nothing has started another thread yet: this is the first statement after the
    // buffer above, before GTK, Tauri, the storage actor or the logger exist.
    unsafe {
        #[cfg(feature = "e2e")]
        startup::scrub_engine_environment_keeping(&early, vb_app::e2e::SCRUB_KEEP);
        #[cfg(not(feature = "e2e"))]
        startup::scrub_engine_environment(&early);
        startup::force_engine_sandbox();
    }

    let preferred_languages = vb_i18n::linux_preferred_languages(|k| std::env::var(k).ok());
    let preferred: Vec<&str> = preferred_languages.iter().map(String::as_str).collect();
    let lang = vb_i18n::initial_language(&preferred);

    let Ok(dirs) = DataDirs::from_process_env() else {
        shell::show_startup_error(lang, "startup-failed", &[]);
        return ExitCode::FAILURE;
    };
    let log = match dirs
        .create_all()
        .and_then(|()| DiagnosticsLog::open(&dirs.logs))
    {
        Ok(log) => Arc::new(log),
        Err(_) => {
            shell::show_startup_error(lang, "startup-failed", &[]);
            return ExitCode::FAILURE;
        }
    };
    for event in early.events() {
        log.record(event);
    }

    let provider = provider();
    if let Err(failure) = provider.preflight(&dirs) {
        log.log(
            "shell",
            &[
                ("event", Field::Static("preflight_failed")),
                ("engine", Field::Static(provider.name())),
                ("reason", Field::Static(failure.reason)),
            ],
        );
        shell::show_startup_error(lang, failure.message, &failure.args);
        return ExitCode::FAILURE;
    }

    shell::run(
        provider,
        Boot {
            dirs,
            log,
            preferred_languages,
        },
    )
}
