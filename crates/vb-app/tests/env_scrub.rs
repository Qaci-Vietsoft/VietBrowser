//! Start-up environment scrub (task 2.6). Simulated: this checks that the process environment
//! is cleaned and logged; that the engine ignores the variables is verified in task 5.1.

use vb_security::events::{MemorySink, SecurityEvent};

// covers: trust-boundaries/forbidden-engine-configuration#engine-debugging-enabled-through-the-environment
#[test]
fn engine_debugging_variables_are_removed_and_logged_without_values() {
    // SAFETY: this test binary has a single test, so no other thread reads the environment.
    unsafe {
        std::env::set_var("WEBKIT_INSPECTOR_SERVER", "127.0.0.1:9222");
        std::env::set_var("WEBKIT_INSPECTOR_HTTP_SERVER", "127.0.0.1:9223");
        std::env::set_var(
            "WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
            "--remote-debugging-port=9222",
        );
        std::env::set_var("JSC_useJIT", "secret-value");
        std::env::set_var("VB_UNRELATED_SETTING", "kept");
    }
    let sink = MemorySink::new();
    // SAFETY: see above.
    let removed = unsafe { vb_app::startup::scrub_engine_environment(&sink) };

    for name in [
        "JSC_useJIT",
        "WEBKIT_INSPECTOR_HTTP_SERVER",
        "WEBKIT_INSPECTOR_SERVER",
        "WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
    ] {
        assert!(
            removed.iter().any(|n| n == name),
            "{name} not removed: {removed:?}"
        );
        assert!(std::env::var_os(name).is_none(), "{name} still set");
    }
    assert_eq!(std::env::var("VB_UNRELATED_SETTING").as_deref(), Ok("kept"));

    let events = sink.events();
    assert_eq!(events.len(), removed.len());
    for e in &events {
        assert!(matches!(
            e,
            SecurityEvent::EnvironmentVariableIgnored { .. }
        ));
        let line = e.to_log_line();
        for value in [
            "127.0.0.1",
            "9222",
            "secret-value",
            "--remote-debugging-port",
        ] {
            assert!(!line.contains(value), "value leaked: {line}");
        }
    }
}
