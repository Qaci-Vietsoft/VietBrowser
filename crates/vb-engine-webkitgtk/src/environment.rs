//! Engine environment variables (trust-boundaries/forbidden-engine-configuration#engine-debugging-enabled-through-the-environment).
//!
//! Variables such as the WebKit remote inspector server or the sandbox kill switch would change
//! the engine from outside the build. The shell removes them before GTK starts
//! ([`scrub_engine_environment`], recording a security diagnostics event per variable), and
//! [`crate::WebKitEngine::new`] refuses to start if any is still set ([`forbidden_present`]), so
//! a shell that forgot the scrub cannot run an inspectable or unsandboxed engine.
//!
//! The lists are `vb-security`'s ([`vb_security::forbidden::env_vars_to_scrub`]). The e2e test
//! build keeps the variables WebDriver needs (`e2e.rs`).

use vb_security::events::{SecurityEvent, SecuritySink};
use vb_security::forbidden::env_vars_to_scrub;

/// Variables the e2e test build keeps.
fn kept() -> &'static [&'static str] {
    #[cfg(feature = "e2e")]
    {
        crate::e2e::KEPT_ENGINE_VARIABLES
    }
    #[cfg(not(feature = "e2e"))]
    {
        &[]
    }
}

/// The forbidden engine variables among `names`.
pub fn forbidden_among<'a>(names: impl IntoIterator<Item = &'a str>) -> Vec<String> {
    env_vars_to_scrub(names)
        .into_iter()
        .filter(|n| !kept().iter().any(|k| k.eq_ignore_ascii_case(n)))
        .collect()
}

/// The forbidden engine variables set in this process.
pub fn forbidden_present() -> Vec<String> {
    let names: Vec<String> = std::env::vars_os()
        .filter_map(|(k, _)| k.into_string().ok())
        .collect();
    forbidden_among(names.iter().map(String::as_str))
}

/// Removes the forbidden engine variables from the process environment and records a
/// [`SecurityEvent::EnvironmentVariableIgnored`] for each. Returns the removed names.
///
/// # Safety
///
/// Call this before any other thread starts (GTK, the engine, loggers, an async runtime):
/// changing the environment while another thread reads it is undefined behavior.
pub unsafe fn scrub_engine_environment(sink: &dyn SecuritySink) -> Vec<String> {
    let names = forbidden_present();
    for name in &names {
        // SAFETY: the caller guarantees that no other thread is running (see `# Safety`).
        unsafe { std::env::remove_var(name) };
        sink.record(SecurityEvent::EnvironmentVariableIgnored { name: name.clone() });
    }
    names
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn engine_variables_and_families_are_forbidden() {
        use vb_security::forbidden::ENGINE_ENV_VARS;
        // The names come from vb-security's list: this file must not spell them out
        // (config-scan flags them in adapter sources).
        let names =
            forbidden_among(
                ENGINE_ENV_VARS
                    .iter()
                    .copied()
                    .chain(["PATH", "HOME", "JSC_useJIT"]),
            );
        assert!(names.iter().any(|n| n == "JSC_useJIT"));
        assert!(!names.iter().any(|n| n == "PATH" || n == "HOME"));
        for v in ENGINE_ENV_VARS {
            assert_eq!(names.iter().any(|n| n == v), !kept().contains(v), "{v}");
        }
    }
}
