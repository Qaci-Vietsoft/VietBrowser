//! The engine configuration the adapter applies (`engine-config.toml`, design D5, task 5.1).
//!
//! The file is compiled into the adapter. At start-up the adapter checks it against the
//! WebKitGTK forbidden list of `vb-security` (the same check `config-scan` runs in
//! `cargo xtask check`), applies every setting to the views of each environment, and reads the
//! forbidden settings back from WebKit, so that a changed engine default cannot enable one.

use crate::preflight::StartupError;
use serde::Deserialize;
use std::collections::BTreeMap;

/// The configuration file, as compiled in.
pub const ENGINE_CONFIG_TOML: &str = include_str!("../engine-config.toml");

/// A `WebKitSettings` property value.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum SettingValue {
    /// A boolean property.
    Bool(bool),
    /// An integer property.
    Int(i64),
    /// A string property.
    Str(String),
}

/// The parsed configuration.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EngineConfig {
    /// The web process sandbox; always `true` (checked).
    pub sandbox: bool,
    /// Always `fail` (checked).
    pub tls_errors_policy: String,
    /// Always `false` outside the e2e build (checked).
    pub automation_allowed: bool,
    /// `WebKitSettings` of content views, by property name.
    pub content_settings: BTreeMap<String, SettingValue>,
    /// `WebKitSettings` of chrome views (internal pages), by property name.
    pub chrome_settings: BTreeMap<String, SettingValue>,
}

#[derive(Deserialize)]
#[serde(rename_all = "kebab-case")]
struct Raw {
    context: RawContext,
    content: RawView,
    chrome: RawView,
}

#[derive(Deserialize)]
#[serde(rename_all = "kebab-case")]
struct RawContext {
    sandbox: bool,
    tls_errors_policy: String,
    automation_allowed: bool,
}

#[derive(Deserialize)]
struct RawView {
    settings: BTreeMap<String, toml::Value>,
}

impl EngineConfig {
    /// The compiled-in configuration, checked.
    pub fn compiled_in() -> Result<Self, StartupError> {
        Self::parse(ENGINE_CONFIG_TOML)
    }

    /// Parses and checks a configuration: anything on the WebKitGTK forbidden list is refused.
    pub fn parse(text: &str) -> Result<Self, StartupError> {
        if let Err(violations) = vb_security::forbidden::check_webkitgtk(text, "engine-config.toml")
        {
            return Err(StartupError::ForbiddenConfiguration {
                items: violations.into_iter().map(|v| v.item).collect(),
            });
        }
        let raw: Raw = toml::from_str(text)
            .map_err(|e| StartupError::Engine(format!("engine-config.toml: {}", e.message())))?;
        let convert = |m: BTreeMap<String, toml::Value>| -> Result<_, StartupError> {
            m.into_iter()
                .map(|(k, v)| {
                    let v = match v {
                        toml::Value::Boolean(b) => SettingValue::Bool(b),
                        toml::Value::Integer(i) => SettingValue::Int(i),
                        toml::Value::String(s) => SettingValue::Str(s),
                        other => {
                            return Err(StartupError::Engine(format!(
                                "engine-config.toml: unsupported value for {k}: {other}"
                            )));
                        }
                    };
                    Ok((k, v))
                })
                .collect()
        };
        Ok(EngineConfig {
            sandbox: raw.context.sandbox,
            tls_errors_policy: raw.context.tls_errors_policy,
            automation_allowed: raw.context.automation_allowed,
            content_settings: convert(raw.content.settings)?,
            chrome_settings: convert(raw.chrome.settings)?,
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use vb_security::forbidden::WEBKITGTK_MUST_BE_FALSE;

    #[test]
    fn compiled_in_configuration_is_hardened() {
        let c = EngineConfig::compiled_in().unwrap();
        assert!(c.sandbox);
        assert_eq!(c.tls_errors_policy, "fail");
        assert!(!c.automation_allowed);
        for view in [&c.content_settings, &c.chrome_settings] {
            for name in WEBKITGTK_MUST_BE_FALSE {
                assert_eq!(view.get(*name), Some(&SettingValue::Bool(false)), "{name}");
            }
            assert_eq!(
                view.get("allow-modal-dialogs"),
                Some(&SettingValue::Bool(false))
            );
        }
        // A7: content pages may call window.open without a gesture so that `create` sees the
        // request and the adapter decides (reporting the blocked popup).
        assert_eq!(
            c.content_settings
                .get("javascript-can-open-windows-automatically"),
            Some(&SettingValue::Bool(true))
        );
        assert_eq!(
            c.content_settings.get("allow-top-navigation-to-data-urls"),
            Some(&SettingValue::Bool(false))
        );
    }

    #[test]
    fn forbidden_settings_are_refused() {
        let bad = ENGINE_CONFIG_TOML.replacen(
            "enable-developer-extras = false",
            "enable-developer-extras = true",
            1,
        );
        assert!(matches!(
            EngineConfig::parse(&bad),
            Err(StartupError::ForbiddenConfiguration { items }) if items.iter().any(|i| i.contains("enable-developer-extras"))
        ));
        let bad = ENGINE_CONFIG_TOML.replacen("sandbox = true", "sandbox = false", 1);
        assert!(matches!(
            EngineConfig::parse(&bad),
            Err(StartupError::ForbiddenConfiguration { .. })
        ));
        let bad = ENGINE_CONFIG_TOML.replacen(
            "tls-errors-policy = \"fail\"",
            "tls-errors-policy = \"ignore\"",
            1,
        );
        assert!(matches!(
            EngineConfig::parse(&bad),
            Err(StartupError::ForbiddenConfiguration { .. })
        ));
    }
}
