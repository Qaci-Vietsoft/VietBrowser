//! Process start-up steps that must run before any engine or thread is created.
//!
//! Order in `main` (design D5, D6; feasibility findings S1, S5): [`scrub_engine_environment`]
//! first, then [`force_engine_sandbox`], then everything else (logging, pre-flight checks, GTK,
//! Tauri, the IO actor). Both change the process environment, which is only sound while the
//! process has a single thread.

use vb_security::events::{SecurityEvent, SecuritySink};
use vb_security::forbidden::env_vars_to_scrub;

/// The WebKitGTK variable that turns the web-process sandbox on for every `WebKitWebContext` the
/// process creates (WebKitGTK 2.50: only the value `1` is honored; other values are ignored with
/// a warning, never a way to turn the sandbox off).
pub const FORCE_SANDBOX_VAR: &str = "WEBKIT_FORCE_SANDBOX";

/// Removes engine debugging and inspection variables (design D5) from this process's
/// environment, so the engine never reads them, and records one
/// [`SecurityEvent::EnvironmentVariableIgnored`] per variable (the name, never the value).
///
/// Returns the removed names, sorted.
///
/// # Safety
///
/// Call this from `main` before any other thread starts, including the async runtime, the
/// engine and the logger threads: changing the environment while another thread reads it is
/// undefined behavior.
pub unsafe fn scrub_engine_environment(sink: &dyn SecuritySink) -> Vec<String> {
    // SAFETY: forwarded from the caller.
    unsafe { scrub_engine_environment_keeping(sink, &[]) }
}

/// As [`scrub_engine_environment`], but leaves the variables named in `keep` (compared without
/// regard to case) in place. Only the `e2e` test build passes a non-empty list: WebDriver
/// reaches the chrome through variables every other build removes.
///
/// # Safety
///
/// As for [`scrub_engine_environment`].
pub unsafe fn scrub_engine_environment_keeping(
    sink: &dyn SecuritySink,
    keep: &[&str],
) -> Vec<String> {
    let present: Vec<String> = std::env::vars_os()
        .filter_map(|(k, _)| k.into_string().ok())
        .collect();
    let names: Vec<String> = env_vars_to_scrub(present.iter().map(String::as_str))
        .into_iter()
        .filter(|n| !keep.iter().any(|k| k.eq_ignore_ascii_case(n)))
        .collect();
    for name in &names {
        // SAFETY: the caller guarantees no other thread is running (see `# Safety`).
        unsafe { std::env::remove_var(name) };
        sink.record(SecurityEvent::EnvironmentVariableIgnored { name: name.clone() });
    }
    names
}

/// Turns the WebKitGTK web-process sandbox on for every engine context of the process, including
/// the chrome context that Tauri (wry) creates without it (feasibility finding S1). It must be
/// set before the first `WebKitWebContext` exists, so before GTK or Tauri start.
///
/// # Safety
///
/// As for [`scrub_engine_environment`]: only while the process has a single thread.
pub unsafe fn force_engine_sandbox() {
    // SAFETY: the caller guarantees no other thread is running (see `# Safety`).
    unsafe { std::env::set_var(FORCE_SANDBOX_VAR, "1") };
}
