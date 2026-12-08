//! Process start-up steps that must run before any engine or thread is created.

use vb_security::events::{SecurityEvent, SecuritySink};
use vb_security::forbidden::env_vars_to_scrub;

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
    let present: Vec<String> = std::env::vars_os()
        .filter_map(|(k, _)| k.into_string().ok())
        .collect();
    let names = env_vars_to_scrub(present.iter().map(String::as_str));
    for name in &names {
        // SAFETY: the caller guarantees no other thread is running (see `# Safety`).
        unsafe { std::env::remove_var(name) };
        sink.record(SecurityEvent::EnvironmentVariableIgnored { name: name.clone() });
    }
    names
}
