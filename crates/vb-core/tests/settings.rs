//! Settings schema, validation, persistence, resilience and foundation settings (tasks 2.15,
//! 2.16). L2: the real preferences store (SQLite) in a temporary profile, no engine.

use serde_json::{Value, json};
use std::path::Path;
use vb_core::settings::{
    LoadReport, NEW_TAB_URL, Platform, PrefsBackend, SCHEMA, SEARCH_ENGINE_OPTIONS, Settings,
    sections,
};
use vb_i18n::Lang;
use vb_omnibox::BUILTIN_ENGINES;
use vb_protocol::{ErrorCode, SettingKind};
use vb_storage::{PrefsHandle, Storage, StoragePaths};

struct Profile {
    dir: tempfile::TempDir,
}

impl Profile {
    fn new() -> Self {
        Self {
            dir: tempfile::tempdir().unwrap(),
        }
    }

    fn path(&self) -> &Path {
        self.dir.path()
    }

    /// Opens storage and settings as the browser does at start-up.
    fn start(
        &self,
        platform: Platform,
        lang: Lang,
    ) -> (Storage, Settings<PrefsHandle>, LoadReport) {
        let storage = Storage::open(&StoragePaths::in_profile_dir(self.path())).unwrap();
        let reset = storage.report.prefs_reset.is_some();
        let (settings, report) =
            Settings::load(storage.prefs.clone(), platform, lang, reset, self.path()).unwrap();
        (storage, settings, report)
    }

    fn start_linux(&self) -> (Storage, Settings<PrefsHandle>, LoadReport) {
        self.start(Platform::Linux, Lang::Vi)
    }
}

fn code_and_field(r: Result<impl std::fmt::Debug, vb_protocol::ErrorBody>) -> (ErrorCode, String) {
    let e = r.expect_err("expected an error");
    (e.code, e.field.unwrap_or_default())
}

// covers: browser-settings/typed-settings-with-defaults#default-on-first-run
#[test]
fn unset_settings_read_their_declared_defaults() {
    let p = Profile::new();
    let (storage, s, report) = p.start_linux();
    assert_eq!(report, LoadReport::default());
    assert_eq!(s.get("search.defaultEngine"), Some(json!("google")));
    let e = s.entry("search.defaultEngine").unwrap();
    assert!(e.is_default && e.available);
    assert_eq!(s.get("general.homePage"), Some(json!(NEW_TAB_URL)));
    assert_eq!(s.get("startup.behavior"), Some(json!("newTab")));
    assert_eq!(s.get("newTab.content"), Some(json!("topSites")));
    assert_eq!(s.get("search.customTemplate"), Some(json!("")));
    // Every declared setting has an entry, and its default passes its own validation.
    let entries = s.entries(&[]).unwrap();
    assert_eq!(entries.len(), SCHEMA.len());
    assert_eq!(sections(), ["search", "startup", "languages", "privacy"]);
    // Nothing but the first-run language was written.
    let stored = PrefsBackend::all(&storage.prefs).unwrap();
    assert_eq!(stored.keys().collect::<Vec<_>>(), ["general.language"]);
    storage.shutdown().unwrap();
}

#[test]
fn every_default_passes_validation() {
    let p = Profile::new();
    let (storage, mut s, _) = p.start(Platform::Windows, Lang::En);
    for d in SCHEMA {
        let v = s.get(d.key).unwrap();
        // Writing the default back is accepted (and is not a change).
        assert_eq!(
            s.set(d.key, v, true).map(|c| c.is_none()),
            Ok(true),
            "{}",
            d.key
        );
    }
    storage.shutdown().unwrap();
}

// covers: browser-settings/validation-on-write#invalid-home-page
#[test]
fn invalid_home_page_is_rejected_and_the_previous_value_remains() {
    let p = Profile::new();
    let (storage, mut s, _) = p.start_linux();
    let good = json!("https://vnexpress.net/");
    assert!(
        s.set("general.homePage", good.clone(), false)
            .unwrap()
            .is_some()
    );
    for bad in [
        json!("javascript:alert(1)"),
        json!("JavaScript:alert(1)"),
        json!("data:text/html,<script>alert(1)</script>"),
        json!("file:///etc/passwd"),
        json!("vietbrowser://settings/"),
        json!("ftp://example.com/"),
        json!("not a url"),
        json!(42),
        json!(format!("https://example.com/{}", "a".repeat(20_000))),
    ] {
        let (code, field) = code_and_field(s.set("general.homePage", bad.clone(), true));
        assert_eq!(
            (code, field.as_str()),
            (ErrorCode::Validation, "general.homePage"),
            "{bad}"
        );
        assert_eq!(s.get("general.homePage"), Some(good.clone()));
    }
    // The error message never echoes the rejected value.
    let e = s
        .set(
            "general.homePage",
            json!("javascript:alert('secret')"),
            false,
        )
        .unwrap_err();
    assert!(!e.message.contains("secret"), "{}", e.message);
    // The new tab page and plain http are valid home pages.
    s.set("general.homePage", json!(NEW_TAB_URL), false)
        .unwrap();
    s.set("general.homePage", json!("http://192.168.1.1/"), false)
        .unwrap();
    storage.shutdown().unwrap();
    // The stored value is the last accepted one.
    let (storage, s, _) = p.start_linux();
    assert_eq!(
        s.get("general.homePage"),
        Some(json!("http://192.168.1.1/"))
    );
    storage.shutdown().unwrap();
}

// covers: browser-settings/validation-on-write#invalid-search-template
#[test]
fn invalid_search_template_is_rejected_with_an_explanation() {
    let p = Profile::new();
    let (storage, mut s, _) = p.start_linux();
    for (template, reason) in [
        ("https://example.com/search?q=", "missing_placeholder"),
        ("http://example.com/search?q=%s", "not_https"),
        ("https://%s.example.com/", "placeholder_in_authority"),
        ("https://user:pw@example.com/?q=%s", "credentials"),
    ] {
        let e = s
            .set("search.customTemplate", json!(template), false)
            .unwrap_err();
        assert_eq!(e.code, ErrorCode::Validation);
        assert_eq!(e.field.as_deref(), Some("search.customTemplate"));
        assert!(e.message.contains(reason), "{template}: {}", e.message);
        assert_eq!(s.get("search.customTemplate"), Some(json!("")));
    }
    // Custom cannot be selected without a valid template.
    let (code, field) = code_and_field(s.set("search.defaultEngine", json!("custom"), false));
    assert_eq!(
        (code, field.as_str()),
        (ErrorCode::Validation, "search.defaultEngine")
    );
    assert_eq!(s.get("search.defaultEngine"), Some(json!("google")));

    // `%s` (as the settings page asks) and `{searchTerms}` both work.
    s.set(
        "search.customTemplate",
        json!("https://search.example/?q=%s"),
        false,
    )
    .unwrap();
    s.set("search.defaultEngine", json!("custom"), false)
        .unwrap();
    assert_eq!(
        s.search_template().url_for("phở bò").as_str(),
        "https://search.example/?q=ph%E1%BB%9F%20b%C3%B2"
    );
    // The template in use cannot be cleared.
    let (code, _) = code_and_field(s.set("search.customTemplate", json!(""), false));
    assert_eq!(code, ErrorCode::Validation);
    storage.shutdown().unwrap();
}

#[test]
fn search_template_follows_the_selected_engine() {
    let p = Profile::new();
    let (storage, mut s, _) = p.start_linux();
    assert!(
        s.search_template()
            .url_for("x")
            .as_str()
            .starts_with("https://www.google.")
    );
    s.set("search.defaultEngine", json!("coccoc"), false)
        .unwrap();
    assert!(
        s.search_template()
            .url_for("x")
            .host_str()
            .unwrap()
            .contains("coccoc")
    );
    storage.shutdown().unwrap();
}

// covers: browser-settings/persistence-and-change-notification#survives-restart
#[test]
fn accepted_changes_are_persisted_and_survive_restart() {
    let p = Profile::new();
    let (storage, mut s, _) = p.start_linux();
    let change = s
        .set("general.homePage", json!("https://dantri.com.vn/"), false)
        .unwrap()
        .expect("a change event");
    assert_eq!(change.key, "general.homePage");
    assert_eq!(change.value, json!("https://dantri.com.vn/"));
    // Persisted when set() returns: visible through another handle at once.
    assert_eq!(
        storage.prefs.get("general.homePage").unwrap(),
        Some(json!("https://dantri.com.vn/"))
    );
    storage.shutdown().unwrap();

    let (storage, s, report) = p.start_linux();
    assert!(!report.show_reset_notice);
    assert_eq!(
        s.get("general.homePage"),
        Some(json!("https://dantri.com.vn/"))
    );
    assert!(!s.entry("general.homePage").unwrap().is_default);
    storage.shutdown().unwrap();
}

#[test]
fn changes_produce_events_and_unchanged_writes_do_not() {
    let p = Profile::new();
    let (storage, mut s, _) = p.start(Platform::Linux, Lang::En);
    let ev = s
        .set("general.language", json!("vi"), false)
        .unwrap()
        .unwrap();
    assert_eq!(
        (ev.key.as_str(), ev.value),
        ("general.language", json!("vi"))
    );
    assert_eq!(s.language(), Lang::Vi);
    assert_eq!(s.set("general.language", json!("vi"), false), Ok(None));
    assert_eq!(s.content_languages(), [Lang::Vi, Lang::En]);
    s.set("general.contentLanguages", json!("en,vi"), false)
        .unwrap();
    assert_eq!(s.content_languages(), [Lang::En, Lang::Vi]);
    let (code, field) = code_and_field(s.set("general.language", json!("fr"), false));
    assert_eq!(
        (code, field.as_str()),
        (ErrorCode::Validation, "general.language")
    );
    let (code, _) = code_and_field(s.set("no.such.key", json!(1), false));
    assert_eq!(code, ErrorCode::NotFound);
    storage.shutdown().unwrap();
}

#[test]
fn first_run_language_is_kept_on_later_runs() {
    let p = Profile::new();
    let (storage, s, _) = p.start(Platform::Linux, Lang::En);
    assert_eq!(s.language(), Lang::En);
    storage.shutdown().unwrap();
    // The operating-system language changed later; the first-run decision stays.
    let (storage, s, _) = p.start(Platform::Linux, Lang::Vi);
    assert_eq!(s.language(), Lang::En);
    storage.shutdown().unwrap();
}

// covers: browser-settings/settings-file-resilience#corrupted-settings
#[test]
fn corrupted_settings_storage_starts_with_defaults_and_a_notice() {
    let p = Profile::new();
    {
        let (storage, mut s, _) = p.start_linux();
        s.set("general.homePage", json!("https://example.com/"), false)
            .unwrap();
        storage.shutdown().unwrap();
    }
    let prefs_file = StoragePaths::in_profile_dir(p.path()).prefs;
    std::fs::write(
        &prefs_file,
        b"this is not a database at all, just garbage bytes",
    )
    .unwrap();

    let (storage, s, report) = p.start_linux();
    assert!(report.show_reset_notice);
    assert!(
        storage.report.prefs_reset.is_some(),
        "backup kept by the store"
    );
    assert_eq!(s.get("general.homePage"), Some(json!(NEW_TAB_URL)));
    assert_eq!(s.get("search.defaultEngine"), Some(json!("google")));
    storage.shutdown().unwrap();
}

#[test]
fn invalid_stored_values_fall_back_to_defaults_with_a_backup() {
    let p = Profile::new();
    {
        let storage = Storage::open(&StoragePaths::in_profile_dir(p.path())).unwrap();
        storage
            .prefs
            .set("search.defaultEngine", json!("altavista"), 0)
            .unwrap();
        storage
            .prefs
            .set("general.homePage", json!("javascript:alert(1)"), 0)
            .unwrap();
        storage
            .prefs
            .set("startup.behavior", json!("homePage"), 0)
            .unwrap();
        storage.shutdown().unwrap();
    }
    let (storage, s, report) = p.start_linux();
    assert!(report.show_reset_notice);
    assert_eq!(
        report.invalid_keys,
        ["general.homePage", "search.defaultEngine"]
    );
    assert_eq!(s.get("search.defaultEngine"), Some(json!("google")));
    assert_eq!(s.get("general.homePage"), Some(json!(NEW_TAB_URL)));
    // A valid value is kept.
    assert_eq!(s.get("startup.behavior"), Some(json!("homePage")));
    // The unreadable values are kept in the backup file.
    let backup: Value =
        serde_json::from_str(&std::fs::read_to_string(report.backup.unwrap()).unwrap()).unwrap();
    assert_eq!(backup["search.defaultEngine"], json!("altavista"));
    assert_eq!(backup["general.homePage"], json!("javascript:alert(1)"));
    storage.shutdown().unwrap();
    // The notice is shown once.
    let (storage, _, report) = p.start_linux();
    assert!(!report.show_reset_notice);
    storage.shutdown().unwrap();
}

// covers: browser-settings/settings-file-resilience#settings-from-newer-version
#[test]
fn unknown_keys_from_a_newer_version_are_preserved_and_ignored() {
    let p = Profile::new();
    {
        let storage = Storage::open(&StoragePaths::in_profile_dir(p.path())).unwrap();
        storage
            .prefs
            .set(
                "tabs.verticalStrip",
                json!({ "enabled": true, "width": 240 }),
                0,
            )
            .unwrap();
        storage.shutdown().unwrap();
    }
    let (storage, mut s, report) = p.start_linux();
    assert_eq!(report.unknown_keys, ["tabs.verticalStrip"]);
    assert!(!report.show_reset_notice);
    assert!(
        s.entries(&[])
            .unwrap()
            .iter()
            .all(|e| e.key != "tabs.verticalStrip")
    );
    assert_eq!(s.get("tabs.verticalStrip"), None);
    let (code, _) = code_and_field(s.set("tabs.verticalStrip", json!(false), false));
    assert_eq!(code, ErrorCode::NotFound);
    s.set("general.homePage", json!("https://example.com/"), false)
        .unwrap();
    s.reset_section("startup").unwrap();
    storage.shutdown().unwrap();
    // Still stored, unchanged, after writes, a section reset and a restart.
    let (storage, _, _) = p.start_linux();
    assert_eq!(
        storage.prefs.get("tabs.verticalStrip").unwrap(),
        Some(json!({ "enabled": true, "width": 240 }))
    );
    storage.shutdown().unwrap();
}

// covers: browser-settings/foundation-settings#built-in-search-engines
#[test]
fn search_engine_setting_offers_google_bing_coc_coc_and_custom() {
    let p = Profile::new();
    let (storage, s, _) = p.start_linux();
    let e = s.entry("search.defaultEngine").unwrap();
    assert_eq!(e.section, "search");
    let SettingKind::Choice { options } = e.kind else {
        panic!("choice expected");
    };
    assert_eq!(options, SEARCH_ENGINE_OPTIONS);
    assert_eq!(options, ["google", "bing", "coccoc", "custom"]);
    let names: Vec<&str> = BUILTIN_ENGINES.iter().map(|b| b.name).collect();
    assert_eq!(names, ["Google", "Bing", "Cốc Cốc"]);
    for b in BUILTIN_ENGINES {
        assert!(options.iter().any(|o| o == b.id));
        assert_eq!(b.search_template().url_for("x").scheme(), "https");
    }
    // The other foundation settings exist.
    for key in [
        "search.customTemplate",
        "general.homePage",
        "newTab.content",
        "general.language",
        "startup.behavior",
        "privacy.reputationChecking",
    ] {
        assert!(s.entry(key).is_some(), "{key}");
    }
    storage.shutdown().unwrap();
}

#[test]
fn reputation_setting_is_unavailable_without_a_reputation_service() {
    // Linux: WebKitGTK has no reputation service (design C15, D18).
    let p = Profile::new();
    let (storage, mut s, _) = p.start(Platform::Linux, Lang::Vi);
    let e = s.entry("privacy.reputationChecking").unwrap();
    assert!(!e.available);
    assert_eq!(e.value, json!(false), "never shown as enabled");
    assert!(e.sensitive);
    for v in [json!(true), json!(false)] {
        let (code, field) = code_and_field(s.set("privacy.reputationChecking", v, true));
        assert_eq!(
            (code, field.as_str()),
            (ErrorCode::Validation, "privacy.reputationChecking")
        );
    }
    assert!(s.reset_section("privacy").unwrap().is_empty());
    storage.shutdown().unwrap();
}

#[test]
fn reputation_setting_on_a_platform_with_a_service_needs_confirmation_to_disable() {
    let p = Profile::new();
    let (storage, mut s, _) = p.start(Platform::Windows, Lang::Vi);
    let e = s.entry("privacy.reputationChecking").unwrap();
    assert!(e.available && e.is_default);
    assert_eq!(e.value, json!(true), "on by default");
    let (code, field) = code_and_field(s.set("privacy.reputationChecking", json!(false), false));
    assert_eq!(
        (code, field.as_str()),
        (ErrorCode::Conflict, "privacy.reputationChecking")
    );
    assert_eq!(s.get("privacy.reputationChecking"), Some(json!(true)));
    let ev = s
        .set("privacy.reputationChecking", json!(false), true)
        .unwrap()
        .unwrap();
    assert_eq!(ev.value, json!(false));
    // Turning it back on needs no confirmation.
    s.set("privacy.reputationChecking", json!(true), false)
        .unwrap();
    storage.shutdown().unwrap();
}

#[test]
fn reset_section_returns_its_settings_to_defaults() {
    let p = Profile::new();
    let (storage, mut s, _) = p.start_linux();
    s.set(
        "search.customTemplate",
        json!("https://s.example/?q=%s"),
        false,
    )
    .unwrap();
    s.set("search.defaultEngine", json!("custom"), false)
        .unwrap();
    s.set("general.homePage", json!("https://example.com/"), false)
        .unwrap();
    let changes = s.reset_section("search").unwrap();
    let keys: Vec<&str> = changes.iter().map(|c| c.key.as_str()).collect();
    assert_eq!(keys, ["search.defaultEngine", "search.customTemplate"]);
    assert_eq!(s.get("search.defaultEngine"), Some(json!("google")));
    assert_eq!(s.get("search.customTemplate"), Some(json!("")));
    // Other sections are untouched.
    assert_eq!(
        s.get("general.homePage"),
        Some(json!("https://example.com/"))
    );
    let (code, _) = code_and_field(s.reset_section("nope"));
    assert_eq!(code, ErrorCode::NotFound);
    storage.shutdown().unwrap();
}
