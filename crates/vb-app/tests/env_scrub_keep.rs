//! Start-up environment steps of the shell: the keep list used only by the `e2e` test build, and
//! forcing the engine sandbox (feasibility findings S1, S5). Process-environment checks only; that
//! the engine honors them is verified at level L4 (`tests/e2e-linux/`).

use vb_security::events::MemorySink;

/// A single test, so no other thread of this binary reads the environment.
#[test]
fn keep_list_spares_only_the_named_variables_and_the_sandbox_is_forced_on() {
    // SAFETY: the only test in this binary (see above).
    unsafe {
        std::env::set_var("WEBKIT_INSPECTOR_SERVER", "127.0.0.1:9222");
        std::env::set_var("TAURI_WEBVIEW_AUTOMATION", "true");
        std::env::set_var("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1");
        std::env::set_var("WEBKIT_FORCE_SANDBOX", "0");
    }
    let sink = MemorySink::new();
    // SAFETY: see above.
    let removed = unsafe {
        vb_app::startup::scrub_engine_environment_keeping(
            &sink,
            &["webkit_inspector_server", "TAURI_WEBVIEW_AUTOMATION"],
        )
    };
    assert!(
        removed
            .iter()
            .any(|n| n == "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS")
    );
    // Not an engine debugging variable: a user value stays until the shell overwrites it below.
    assert!(!removed.iter().any(|n| n == "WEBKIT_FORCE_SANDBOX"));
    assert!(!removed.iter().any(|n| n == "WEBKIT_INSPECTOR_SERVER"));
    assert!(!removed.iter().any(|n| n == "TAURI_WEBVIEW_AUTOMATION"));
    assert!(std::env::var_os("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS").is_none());
    assert_eq!(
        std::env::var("TAURI_WEBVIEW_AUTOMATION").as_deref(),
        Ok("true")
    );
    assert_eq!(sink.events().len(), removed.len());

    // Without a keep list (every build but `e2e`), automation is removed too (S5).
    // SAFETY: see above.
    let removed = unsafe { vb_app::startup::scrub_engine_environment(&sink) };
    assert!(removed.iter().any(|n| n == "TAURI_WEBVIEW_AUTOMATION"));
    assert!(removed.iter().any(|n| n == "WEBKIT_INSPECTOR_SERVER"));
    assert!(std::env::var_os("TAURI_WEBVIEW_AUTOMATION").is_none());

    // The shell then sets its own value, whatever the user's environment held (S1).
    // SAFETY: see above.
    unsafe { vb_app::startup::force_engine_sandbox() };
    assert_eq!(
        std::env::var(vb_app::startup::FORCE_SANDBOX_VAR).as_deref(),
        Ok("1")
    );
}
