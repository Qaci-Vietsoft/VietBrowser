//! Forbidden engine configuration (design D5, task 2.6;
//! `trust-boundaries/forbidden-engine-configuration`).
//!
//! Three enforcement points share the lists in this module:
//!
//! 1. **Build-time scan** (`config-scan`, run by `cargo xtask check`): each adapter's
//!    `engine-config.toml` is checked with [`check_webkitgtk`] / [`check_webview2`], and adapter and
//!    application sources are searched for direct forbidden calls ([`scan_source`]).
//! 2. **Startup environment scrub**: [`env_vars_to_scrub`] names the engine-related environment
//!    variables the application removes before the engine starts (the removal itself is in
//!    `vb-app`, because changing the process environment is `unsafe` in Rust 2024).
//! 3. **Release verification probe** for debugging and inspector endpoints (`cargo xtask
//!    release-verify`, task 5.29).
//!
//! None of this applies to the `e2e` test build, which is never a release artifact.

use serde::Deserialize;
use std::collections::BTreeMap;

/// A forbidden item found in a configuration or source file.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Violation {
    /// The engine (`webkitgtk`, `webview2`).
    pub engine: &'static str,
    /// The forbidden switch, setting, variable or call, as named in the forbidden list.
    pub item: String,
    /// Where it was found (configuration path or `file:line`).
    pub location: String,
}

impl std::fmt::Display for Violation {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(
            f,
            "{}: forbidden {} configuration `{}`",
            self.location, self.engine, self.item
        )
    }
}

/// Chromium switches forbidden in the WebView2 content environment.
pub const WEBVIEW2_FORBIDDEN_SWITCHES: &[&str] = &[
    "--remote-debugging-port",
    "--remote-debugging-pipe",
    "--remote-debugging-address",
    "--remote-allow-origins",
    "--disable-web-security",
    "--no-sandbox",
    "--disable-site-isolation-trials",
    "--allow-running-insecure-content",
    "--ignore-certificate-errors",
    "--ignore-certificate-errors-spki-list",
    "--user-data-dir",
    "--load-extension",
];

/// WebView2 settings that must be `false` in every non-e2e build.
pub const WEBVIEW2_MUST_BE_FALSE: &[&str] = &[
    "are-browser-extensions-enabled",
    "are-dev-tools-enabled",
    "is-web-message-enabled",
];

/// WebKitGTK settings that must be `false` on every view in every non-e2e build.
pub const WEBKITGTK_MUST_BE_FALSE: &[&str] = &[
    "enable-developer-extras",
    "enable-write-console-messages-to-stdout",
    "allow-file-access-from-file-urls",
    "allow-universal-access-from-file-urls",
];

/// Engine-related environment variables removed at startup in every non-e2e build: they would
/// open an inspector, disable the sandbox, inject code or arguments, or copy page data to logs.
pub const ENGINE_ENV_VARS: &[&str] = &[
    "WEBKIT_INSPECTOR_SERVER",
    "WEBKIT_INSPECTOR_HTTP_SERVER",
    "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS",
    "WEBKIT_INJECTED_BUNDLE_PATH",
    "WEBKIT_EXEC_PATH",
    "WEBKIT_DEBUG",
    // tauri-runtime-wry enables WebKit automation on the chrome context when it is `true`
    // (feasibility finding S5); only the `e2e` test build keeps it, for WebDriver.
    "TAURI_WEBVIEW_AUTOMATION",
    "WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
    "WEBVIEW2_PIPE_FOR_SCRIPT_DEBUGGER",
    "WEBVIEW2_BROWSER_EXECUTABLE_FOLDER",
    "WEBVIEW2_USER_DATA_FOLDER",
    "WEBVIEW2_RELEASE_CHANNEL_PREFERENCE",
];

/// Prefixes of variable families removed at startup (JavaScriptCore options can disable security
/// mitigations; any future inspector variable).
pub const ENGINE_ENV_PREFIXES: &[&str] = &["JSC_", "WEBKIT_INSPECTOR"];

/// The names, among `vars`, that the startup scrub removes.
pub fn env_vars_to_scrub<'a>(vars: impl IntoIterator<Item = &'a str>) -> Vec<String> {
    let mut out: Vec<String> = vars
        .into_iter()
        .filter(|n| {
            ENGINE_ENV_VARS.iter().any(|v| v.eq_ignore_ascii_case(n))
                || ENGINE_ENV_PREFIXES
                    .iter()
                    .any(|p| n.to_ascii_uppercase().starts_with(p))
        })
        .map(str::to_owned)
        .collect();
    out.sort();
    out.dedup();
    out
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
struct WebKitConfig {
    context: WebKitContext,
    content: ViewSettings,
    chrome: ViewSettings,
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields, rename_all = "kebab-case")]
struct WebKitContext {
    sandbox: bool,
    tls_errors_policy: String,
    automation_allowed: bool,
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
struct ViewSettings {
    settings: BTreeMap<String, toml::Value>,
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
struct WebView2Config {
    environment: WebView2Environment,
    content: ViewSettings,
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields, rename_all = "kebab-case")]
struct WebView2Environment {
    additional_browser_arguments: Vec<String>,
    are_browser_extensions_enabled: bool,
}

fn violation(engine: &'static str, item: impl Into<String>, location: &str) -> Violation {
    Violation {
        engine,
        item: item.into(),
        location: location.to_owned(),
    }
}

/// Checks a WebKitGTK `engine-config.toml`. `location` names the file in messages.
pub fn check_webkitgtk(toml_text: &str, location: &str) -> Result<(), Vec<Violation>> {
    const E: &str = "webkitgtk";
    let cfg: WebKitConfig = toml::from_str(toml_text).map_err(|e| {
        vec![violation(
            E,
            format!("unreadable configuration: {}", e.message()),
            location,
        )]
    })?;
    let mut v = Vec::new();
    if !cfg.context.sandbox {
        v.push(violation(E, "sandbox = false", location));
    }
    if cfg.context.tls_errors_policy != "fail" {
        v.push(violation(
            E,
            format!("tls-errors-policy = {}", cfg.context.tls_errors_policy),
            location,
        ));
    }
    if cfg.context.automation_allowed {
        v.push(violation(E, "automation-allowed = true", location));
    }
    for (view, settings) in [
        ("content", &cfg.content.settings),
        ("chrome", &cfg.chrome.settings),
    ] {
        for name in WEBKITGTK_MUST_BE_FALSE {
            match settings.get(*name) {
                Some(toml::Value::Boolean(false)) => {}
                Some(other) => v.push(violation(E, format!("{view}.{name} = {other}"), location)),
                // Every forbidden setting must be stated explicitly, so a changed engine default
                // cannot enable it silently.
                None => v.push(violation(
                    E,
                    format!("{view}.{name} (not set to false)"),
                    location,
                )),
            }
        }
    }
    if v.is_empty() { Ok(()) } else { Err(v) }
}

/// Checks a WebView2 `engine-config.toml`.
pub fn check_webview2(toml_text: &str, location: &str) -> Result<(), Vec<Violation>> {
    const E: &str = "webview2";
    let cfg: WebView2Config = toml::from_str(toml_text).map_err(|e| {
        vec![violation(
            E,
            format!("unreadable configuration: {}", e.message()),
            location,
        )]
    })?;
    let mut v = Vec::new();
    for arg in &cfg.environment.additional_browser_arguments {
        v.extend(forbidden_switch(arg).map(|s| violation(E, s, location)));
    }
    if cfg.environment.are_browser_extensions_enabled {
        v.push(violation(E, "AreBrowserExtensionsEnabled=true", location));
    }
    for name in WEBVIEW2_MUST_BE_FALSE
        .iter()
        .filter(|n| **n != "are-browser-extensions-enabled")
    {
        match cfg.content.settings.get(*name) {
            Some(toml::Value::Boolean(false)) => {}
            Some(other) => v.push(violation(E, format!("content.{name} = {other}"), location)),
            None => v.push(violation(
                E,
                format!("content.{name} (not set to false)"),
                location,
            )),
        }
    }
    if v.is_empty() { Ok(()) } else { Err(v) }
}

/// The forbidden switch an argument string contains, if any (`--no-sandbox`,
/// `--remote-debugging-port=9222`, or several switches in one string).
pub fn forbidden_switch(args: &str) -> Option<String> {
    args.split_whitespace().find_map(|a| {
        let name = a.split('=').next().unwrap_or(a).to_ascii_lowercase();
        WEBVIEW2_FORBIDDEN_SWITCHES
            .contains(&name.as_str())
            .then(|| name.to_string())
    })
}

/// Direct calls and literals that would enable a forbidden option, by engine.
const SOURCE_PATTERNS: &[(&str, &str, &str)] = &[
    // (engine, pattern, item named in the violation)
    (
        "webkitgtk",
        "set_enable_developer_extras(true",
        "enable-developer-extras",
    ),
    (
        "webkitgtk",
        "set_enable_write_console_messages_to_stdout(true",
        "enable-write-console-messages-to-stdout",
    ),
    (
        "webkitgtk",
        "set_allow_file_access_from_file_urls(true",
        "allow-file-access-from-file-urls",
    ),
    (
        "webkitgtk",
        "set_allow_universal_access_from_file_urls(true",
        "allow-universal-access-from-file-urls",
    ),
    (
        "webkitgtk",
        "TLSErrorsPolicy::Ignore",
        "tls-errors-policy ignore",
    ),
    ("webkitgtk", "set_sandbox_enabled(false", "sandbox disabled"),
    (
        "webkitgtk",
        "set_automation_allowed(true",
        "automation-allowed",
    ),
    (
        "webkitgtk",
        "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS",
        "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS",
    ),
    (
        "webkitgtk",
        "WEBKIT_INSPECTOR_SERVER",
        "WEBKIT_INSPECTOR_SERVER",
    ),
    (
        "webkitgtk",
        "WEBKIT_INSPECTOR_HTTP_SERVER",
        "WEBKIT_INSPECTOR_HTTP_SERVER",
    ),
    (
        "webview2",
        "SetAreBrowserExtensionsEnabled(true",
        "AreBrowserExtensionsEnabled=true",
    ),
    (
        "webview2",
        "SetAreDevToolsEnabled(true",
        "AreDevToolsEnabled=true",
    ),
];

/// Searches one source file for forbidden switches, calls and variables. Lines in `//` comments
/// are ignored. `location` names the file in messages.
pub fn scan_source(text: &str, location: &str) -> Vec<Violation> {
    let mut v = Vec::new();
    for (i, line) in text.lines().enumerate() {
        let code = line.split("//").next().unwrap_or("");
        let compact: String = code.chars().filter(|c| !c.is_whitespace()).collect();
        let at = format!("{location}:{}", i + 1);
        for (engine, pat, item) in SOURCE_PATTERNS {
            let pat_compact: String = pat.chars().filter(|c| !c.is_whitespace()).collect();
            if compact.contains(&pat_compact) {
                v.push(violation(engine, *item, &at));
            }
        }
        for switch in WEBVIEW2_FORBIDDEN_SWITCHES {
            // A switch name inside a string literal, e.g. "--remote-debugging-port=9222".
            if code.contains(&format!("\"{switch}"))
                || code.contains(&format!(" {switch}")) && code.contains('"')
            {
                v.push(violation("webview2", *switch, &at));
            }
        }
    }
    v
}
