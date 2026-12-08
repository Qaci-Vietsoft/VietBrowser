//! Startup scrub of engine-related environment variables (design D5, enforcement point 2).
//! Mirrors `ENGINE_ENV_VARS` / `ENGINE_ENV_PREFIXES` in `crates/vb-security/src/forbidden.rs`.

const VARS: &[&str] = &[
    "WEBKIT_INSPECTOR_SERVER",
    "WEBKIT_INSPECTOR_HTTP_SERVER",
    "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS",
    "WEBKIT_INJECTED_BUNDLE_PATH",
    "WEBKIT_EXEC_PATH",
    "WEBKIT_DEBUG",
];
const PREFIXES: &[&str] = &["JSC_", "WEBKIT_INSPECTOR"];

/// Variables the e2e build keeps: WebKitWebDriver starts the app with `WEBKIT_INSPECTOR_SERVER`
/// to reach its automation session.
#[cfg(feature = "e2e")]
const E2E_KEEP: &[&str] = &["WEBKIT_INSPECTOR_SERVER"];
#[cfg(not(feature = "e2e"))]
const E2E_KEEP: &[&str] = &[];

/// Removes the variables from this process's environment before GTK, WebKit or any thread starts.
/// Returns the names removed (values are never logged).
pub fn scrub_engine_env() -> Vec<String> {
    let names: Vec<String> = std::env::vars_os()
        .filter_map(|(k, _)| k.into_string().ok())
        .filter(|n| {
            let up = n.to_ascii_uppercase();
            (VARS.iter().any(|v| *v == up) || PREFIXES.iter().any(|p| up.starts_with(p)))
                && !E2E_KEEP.iter().any(|k| *k == up)
        })
        .collect();
    for n in &names {
        // Edition 2021: safe; called first thing in main(), single-threaded.
        std::env::remove_var(n);
    }
    names
}
