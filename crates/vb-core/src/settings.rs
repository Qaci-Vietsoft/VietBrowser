//! Typed, validated, persisted settings (browser-settings spec; tasks 2.15, 2.16).
//!
//! Every setting is declared in [`SCHEMA`] with its key, section, value kind, default,
//! validation rule, restart requirement, sensitivity, and platform availability. Values are kept
//! in the preferences store ([`PrefsBackend`], implemented for `vb_storage::PrefsHandle`).
//!
//! - Reading an unset setting returns its default. A setting the platform does not provide
//!   (the reputation service on Linux) is reported as unavailable with its off value, never as
//!   enabled, and cannot be changed.
//! - A write is validated first; a rejected write leaves the stored value unchanged and returns an
//!   error naming the setting. An accepted write is persisted before it returns and produces a
//!   [`SettingsChanged`] event for every window.
//! - Unknown keys (written by a newer version) are preserved and ignored. Stored values that fail
//!   validation are copied to a backup file, removed, and replaced by defaults, and the load
//!   report asks the core to show the "settings were reset" notice.

use serde_json::{Value, json};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use vb_i18n::Lang;
use vb_omnibox::{BUILTIN_ENGINES, BuiltinEngine, SearchTemplate};
use vb_protocol::limits::MAX_URL_LEN;
use vb_protocol::{ErrorBody, ErrorCode, InternalPage, SettingEntry, SettingKind, SettingsChanged};
use vb_security::url_policy::{self, Decision, Frame, Initiator};

/// The platform the browser runs on; decides which settings are available.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Platform {
    /// Windows (WebView2): SmartScreen is the reputation service.
    Windows,
    /// Linux (WebKitGTK): no reputation service (design C15, D18).
    Linux,
    /// macOS: development only, no engine.
    MacOs,
}

impl Platform {
    /// The platform this build runs on.
    pub const fn current() -> Self {
        if cfg!(windows) {
            Platform::Windows
        } else if cfg!(target_os = "macos") {
            Platform::MacOs
        } else {
            Platform::Linux
        }
    }

    /// Whether the platform's engine provides a reputation service.
    pub const fn has_reputation_service(self) -> bool {
        matches!(self, Platform::Windows)
    }
}

/// Where a setting exists.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Availability {
    /// On every platform.
    Always,
    /// Only where the platform provides a reputation service.
    ReputationService,
}

/// How a setting's value is validated.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Rule {
    /// `true` or `false`.
    Bool,
    /// One of the kind's options.
    Choice,
    /// An http or https URL, or the new tab page (`vietbrowser://newtab/`).
    HomePage,
    /// Empty, or a valid search template (`SearchTemplate::parse`).
    SearchTemplate,
}

/// The default value of a setting.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Default {
    /// A fixed value.
    Bool(bool),
    /// A fixed string.
    Str(&'static str),
    /// The first-run UI language (from the operating-system language list).
    InitialLanguage,
}

/// A declared setting.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct SettingDef {
    /// The key, `<area>.<name>`.
    pub key: &'static str,
    /// The settings page section; `settings.reset` works per section.
    pub section: &'static str,
    /// The options of a choice setting (empty for others).
    pub options: &'static [&'static str],
    /// The validation rule.
    pub rule: Rule,
    /// The default.
    pub default: Default,
    /// Whether a change takes effect only after a restart.
    pub restart_required: bool,
    /// The less safe value whose selection needs confirmation (`confirmed: true`).
    pub less_safe: Option<bool>,
    /// Where it exists.
    pub availability: Availability,
}

impl SettingDef {
    fn kind(&self) -> SettingKind {
        match self.rule {
            Rule::Bool => SettingKind::Bool,
            Rule::Choice => SettingKind::Choice {
                options: self.options.iter().map(|s| (*s).to_owned()).collect(),
            },
            Rule::HomePage | Rule::SearchTemplate => SettingKind::Text,
        }
    }

    fn sensitive(&self) -> bool {
        self.less_safe.is_some()
    }
}

/// Engine ids offered by `search.defaultEngine`, built-ins first.
pub const SEARCH_ENGINE_OPTIONS: &[&str] = &["google", "bing", "coccoc", "custom"];
/// The UI languages.
pub const LANGUAGE_OPTIONS: &[&str] = &["vi", "en"];
/// Content language orders: `auto` follows the UI language, the other language second.
pub const CONTENT_LANGUAGE_OPTIONS: &[&str] = &["auto", "vi,en", "en,vi"];
/// The new tab page URL, accepted as a home page.
pub const NEW_TAB_URL: &str = "vietbrowser://newtab/";

/// The foundation settings (browser-settings: foundation settings).
pub const SCHEMA: &[SettingDef] = &[
    SettingDef {
        key: "search.defaultEngine",
        section: "search",
        options: SEARCH_ENGINE_OPTIONS,
        rule: Rule::Choice,
        default: Default::Str("google"),
        restart_required: false,
        less_safe: None,
        availability: Availability::Always,
    },
    SettingDef {
        key: "search.customTemplate",
        section: "search",
        options: &[],
        rule: Rule::SearchTemplate,
        default: Default::Str(""),
        restart_required: false,
        less_safe: None,
        availability: Availability::Always,
    },
    SettingDef {
        key: "startup.behavior",
        section: "startup",
        options: &["newTab", "homePage"],
        rule: Rule::Choice,
        default: Default::Str("newTab"),
        restart_required: false,
        less_safe: None,
        availability: Availability::Always,
    },
    SettingDef {
        key: "general.homePage",
        section: "startup",
        options: &[],
        rule: Rule::HomePage,
        default: Default::Str(NEW_TAB_URL),
        restart_required: false,
        less_safe: None,
        availability: Availability::Always,
    },
    SettingDef {
        key: "newTab.content",
        section: "startup",
        options: &["topSites", "blank"],
        rule: Rule::Choice,
        default: Default::Str("topSites"),
        restart_required: false,
        less_safe: None,
        availability: Availability::Always,
    },
    SettingDef {
        key: "general.language",
        section: "languages",
        options: LANGUAGE_OPTIONS,
        rule: Rule::Choice,
        default: Default::InitialLanguage,
        restart_required: false,
        less_safe: None,
        availability: Availability::Always,
    },
    SettingDef {
        key: "general.contentLanguages",
        section: "languages",
        options: CONTENT_LANGUAGE_OPTIONS,
        rule: Rule::Choice,
        default: Default::Str("auto"),
        restart_required: false,
        less_safe: None,
        availability: Availability::Always,
    },
    SettingDef {
        key: "privacy.reputationChecking",
        section: "privacy",
        options: &[],
        rule: Rule::Bool,
        default: Default::Bool(true),
        restart_required: false,
        less_safe: Some(false),
        availability: Availability::ReputationService,
    },
];

/// Looks up a declared setting.
pub fn def(key: &str) -> Option<&'static SettingDef> {
    SCHEMA.iter().find(|d| d.key == key)
}

/// The sections, in page order.
pub fn sections() -> Vec<&'static str> {
    let mut out: Vec<&'static str> = Vec::new();
    for d in SCHEMA {
        if !out.contains(&d.section) {
            out.push(d.section);
        }
    }
    out
}

/// Storage for setting values (`prefs.sqlite`). Writes must be durable when they return.
pub trait PrefsBackend {
    /// Every stored key and value.
    fn all(&self) -> Result<BTreeMap<String, Value>, String>;
    /// Stores a value.
    fn set(&self, key: &str, value: &Value) -> Result<(), String>;
    /// Removes a key.
    fn remove(&self, key: &str) -> Result<(), String>;
}

fn unix_ms() -> i64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

impl PrefsBackend for vb_storage::PrefsHandle {
    fn all(&self) -> Result<BTreeMap<String, Value>, String> {
        vb_storage::PrefsHandle::all(self).map_err(|e| e.to_string())
    }
    fn set(&self, key: &str, value: &Value) -> Result<(), String> {
        vb_storage::PrefsHandle::set(self, key, value.clone(), unix_ms()).map_err(|e| e.to_string())
    }
    fn remove(&self, key: &str) -> Result<(), String> {
        vb_storage::PrefsHandle::remove(self, key)
            .map(|_| ())
            .map_err(|e| e.to_string())
    }
}

/// What [`Settings::load`] found.
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct LoadReport {
    /// Show the "settings were reset" notice (the store was reset, or stored values were invalid).
    pub show_reset_notice: bool,
    /// Keys whose stored values failed validation and were replaced by defaults.
    pub invalid_keys: Vec<String>,
    /// Where the invalid values were saved.
    pub backup: Option<PathBuf>,
    /// Stored keys this version does not know; preserved and ignored.
    pub unknown_keys: Vec<String>,
}

/// The settings of one profile.
#[derive(Debug)]
pub struct Settings<B: PrefsBackend> {
    backend: B,
    platform: Platform,
    initial_language: Lang,
    stored: BTreeMap<String, Value>,
}

fn storage_error(e: String) -> ErrorBody {
    // The backend's message names the store, never a setting value.
    ErrorBody::new(ErrorCode::Storage, format!("settings store: {e}"))
}

impl<B: PrefsBackend> Settings<B> {
    /// Loads the settings.
    ///
    /// `store_was_reset` is set when the storage layer replaced an unreadable preferences
    /// database (its backup is kept by the storage layer). Invalid stored values are written to
    /// `settings-invalid-<unix ms>.json` in `backup_dir` and removed. On first run the UI
    /// language from `initial_language` is stored.
    pub fn load(
        backend: B,
        platform: Platform,
        initial_language: Lang,
        store_was_reset: bool,
        backup_dir: &Path,
    ) -> Result<(Self, LoadReport), ErrorBody> {
        let stored = backend.all().map_err(storage_error)?;
        let mut s = Self {
            backend,
            platform,
            initial_language,
            stored,
        };
        let mut report = LoadReport {
            show_reset_notice: store_was_reset,
            ..LoadReport::default()
        };
        let mut invalid = serde_json::Map::new();
        for (key, value) in &s.stored {
            match def(key) {
                None => report.unknown_keys.push(key.clone()),
                Some(d) if s.validate(d, value).is_err() => {
                    report.invalid_keys.push(key.clone());
                    invalid.insert(key.clone(), value.clone());
                }
                Some(_) => {}
            }
        }
        if !invalid.is_empty() {
            let path = backup_dir.join(format!("settings-invalid-{}.json", unix_ms()));
            let text = serde_json::to_string_pretty(&Value::Object(invalid))
                .map_err(|e| ErrorBody::new(ErrorCode::Storage, e.to_string()))?;
            std::fs::create_dir_all(backup_dir)
                .and_then(|()| std::fs::write(&path, text))
                .map_err(|e| ErrorBody::new(ErrorCode::Storage, format!("settings backup: {e}")))?;
            for key in &report.invalid_keys {
                s.backend.remove(key).map_err(storage_error)?;
                s.stored.remove(key);
            }
            report.backup = Some(path);
            report.show_reset_notice = true;
        }
        // First run: keep the language chosen from the operating-system list.
        if !s.stored.contains_key("general.language") {
            let v = json!(initial_language.tag());
            s.backend
                .set("general.language", &v)
                .map_err(storage_error)?;
            s.stored.insert("general.language".into(), v);
        }
        Ok((s, report))
    }

    /// The platform the settings were loaded for.
    pub fn platform(&self) -> Platform {
        self.platform
    }

    fn available(&self, d: &SettingDef) -> bool {
        match d.availability {
            Availability::Always => true,
            Availability::ReputationService => self.platform.has_reputation_service(),
        }
    }

    fn default_value(&self, d: &SettingDef) -> Value {
        match d.default {
            Default::Bool(b) => json!(b),
            Default::Str(s) => json!(s),
            Default::InitialLanguage => json!(self.initial_language.tag()),
        }
    }

    /// The effective value: stored, or the default; an unavailable setting reads as off.
    pub fn get(&self, key: &str) -> Option<Value> {
        let d = def(key)?;
        if !self.available(d) {
            return Some(match d.rule {
                Rule::Bool => json!(false),
                _ => self.default_value(d),
            });
        }
        Some(
            self.stored
                .get(key)
                .cloned()
                .unwrap_or_else(|| self.default_value(d)),
        )
    }

    fn get_str(&self, key: &str) -> String {
        self.get(key)
            .and_then(|v| v.as_str().map(str::to_owned))
            .unwrap_or_default()
    }

    /// A setting as the settings page sees it.
    pub fn entry(&self, key: &str) -> Option<SettingEntry> {
        let d = def(key)?;
        let available = self.available(d);
        Some(SettingEntry {
            key: d.key.to_owned(),
            section: d.section.to_owned(),
            kind: d.kind(),
            value: self.get(key)?,
            is_default: !available || !self.stored.contains_key(key),
            restart_required: d.restart_required,
            sensitive: d.sensitive(),
            available,
        })
    }

    /// The requested settings (all when `keys` is empty). An unknown key is an error.
    pub fn entries(&self, keys: &[String]) -> Result<Vec<SettingEntry>, ErrorBody> {
        if keys.is_empty() {
            return Ok(SCHEMA.iter().filter_map(|d| self.entry(d.key)).collect());
        }
        keys.iter()
            .map(|k| {
                self.entry(k).ok_or_else(|| {
                    ErrorBody::with_field(ErrorCode::NotFound, "unknown setting", "keys")
                })
            })
            .collect()
    }

    fn validate(&self, d: &SettingDef, value: &Value) -> Result<(), String> {
        match d.rule {
            Rule::Bool => value
                .as_bool()
                .map(|_| ())
                .ok_or("must be true or false".into()),
            Rule::Choice => match value.as_str() {
                Some(s) if d.options.contains(&s) => Ok(()),
                _ => Err(format!("must be one of: {}", d.options.join(", "))),
            },
            Rule::HomePage => {
                let s = value.as_str().ok_or("must be text")?;
                if s.len() > MAX_URL_LEN {
                    return Err("too long".into());
                }
                let parsed = url::Url::parse(s).map_err(|_| "must be an http or https address")?;
                match url_policy::decide_url(&parsed, Initiator::User, Frame::TopLevel) {
                    Decision::Allow if matches!(parsed.scheme(), "http" | "https") => Ok(()),
                    Decision::Internal(InternalPage::NewTab) => Ok(()),
                    _ => Err("must be an http or https address".into()),
                }
            }
            Rule::SearchTemplate => {
                let s = value.as_str().ok_or("must be text")?;
                if s.trim().is_empty() {
                    return Ok(());
                }
                SearchTemplate::parse(s)
                    .map(|_| ())
                    .map_err(|e| format!("invalid search template: {}", e.as_str()))
            }
        }
    }

    /// Validates and stores a change. Returns the event to send to every window, or `None`
    /// when the value did not change. On error nothing is stored.
    pub fn set(
        &mut self,
        key: &str,
        value: Value,
        confirmed: bool,
    ) -> Result<Option<SettingsChanged>, ErrorBody> {
        let d = def(key)
            .ok_or_else(|| ErrorBody::with_field(ErrorCode::NotFound, "unknown setting", key))?;
        if !self.available(d) {
            return Err(ErrorBody::with_field(
                ErrorCode::Validation,
                "not available on this platform",
                key,
            ));
        }
        self.validate(d, &value)
            .map_err(|m| ErrorBody::with_field(ErrorCode::Validation, m, key))?;
        let current = self.get(key);
        if current.as_ref() == Some(&value) && self.stored.contains_key(key) {
            return Ok(None);
        }
        // Cross-setting rules for the search engine.
        if key == "search.defaultEngine" && value == "custom" {
            let template = self.get_str("search.customTemplate");
            if SearchTemplate::parse(&template).is_err() {
                return Err(ErrorBody::with_field(
                    ErrorCode::Validation,
                    "set a valid search.customTemplate before selecting custom",
                    key,
                ));
            }
        }
        if key == "search.customTemplate"
            && self.get_str("search.defaultEngine") == "custom"
            && value.as_str().is_some_and(|s| s.trim().is_empty())
        {
            return Err(ErrorBody::with_field(
                ErrorCode::Validation,
                "the custom template is in use by search.defaultEngine",
                key,
            ));
        }
        if let Some(less_safe) = d.less_safe
            && value == json!(less_safe)
            && current != Some(json!(less_safe))
            && !confirmed
        {
            return Err(ErrorBody::with_field(
                ErrorCode::Conflict,
                "confirmation required for a less safe value",
                key,
            ));
        }
        self.backend.set(key, &value).map_err(storage_error)?;
        self.stored.insert(key.to_owned(), value.clone());
        Ok((current.as_ref() != Some(&value)).then(|| SettingsChanged {
            key: key.to_owned(),
            value,
        }))
    }

    /// Returns every setting of `section` to its default. Returns the change events.
    pub fn reset_section(&mut self, section: &str) -> Result<Vec<SettingsChanged>, ErrorBody> {
        let defs: Vec<&SettingDef> = SCHEMA.iter().filter(|d| d.section == section).collect();
        if defs.is_empty() {
            return Err(ErrorBody::with_field(
                ErrorCode::NotFound,
                "unknown section",
                "section",
            ));
        }
        let mut changes = Vec::new();
        for d in defs {
            if !self.available(d) || !self.stored.contains_key(d.key) {
                continue;
            }
            let before = self.get(d.key);
            self.backend.remove(d.key).map_err(storage_error)?;
            self.stored.remove(d.key);
            let after = self.get(d.key);
            if before != after
                && let Some(value) = after
            {
                changes.push(SettingsChanged {
                    key: d.key.to_owned(),
                    value,
                });
            }
        }
        Ok(changes)
    }

    /// The search template in effect: the selected built-in engine, or the custom template.
    pub fn search_template(&self) -> SearchTemplate {
        let id = self.get_str("search.defaultEngine");
        if id == "custom"
            && let Ok(t) = SearchTemplate::parse(&self.get_str("search.customTemplate"))
        {
            return t;
        }
        BuiltinEngine::by_id(&id)
            .unwrap_or(BUILTIN_ENGINES[0])
            .search_template()
    }

    /// The UI language in effect.
    pub fn language(&self) -> Lang {
        Lang::from_tag(&self.get_str("general.language")).unwrap_or(self.initial_language)
    }

    /// The `Accept-Language` order: the UI language first unless the user chose an order.
    pub fn content_languages(&self) -> Vec<Lang> {
        match self.get_str("general.contentLanguages").as_str() {
            "vi,en" => vec![Lang::Vi, Lang::En],
            "en,vi" => vec![Lang::En, Lang::Vi],
            _ => {
                let ui = self.language();
                let mut v = vec![ui];
                v.extend(Lang::ALL.iter().copied().filter(|l| *l != ui));
                v
            }
        }
    }

    /// The backend (for flushing and shutdown by the owner).
    pub fn backend(&self) -> &B {
        &self.backend
    }
}
