//! Forbidden engine configuration: lists, configuration checks, source scan, scrub logic (2.6).

use std::process::Command;
use vb_security::forbidden::*;

const WEBKIT_OK: &str = include_str!("../../vb-engine-webkitgtk/engine-config.toml");
const WEBVIEW2_OK: &str = include_str!("../../vb-engine-webview2/engine-config.toml");

#[test]
fn shipped_adapter_configurations_pass() {
    assert_eq!(check_webkitgtk(WEBKIT_OK, "webkitgtk"), Ok(()));
    assert_eq!(check_webview2(WEBVIEW2_OK, "webview2"), Ok(()));
}

// covers: trust-boundaries/forbidden-engine-configuration#forbidden-switch-in-release-configuration
#[test]
fn remote_debugging_switch_fails_and_is_named() {
    let cfg = WEBVIEW2_OK.replace(
        "additional-browser-arguments = []",
        r#"additional-browser-arguments = ["--lang=vi", "--remote-debugging-port=9222"]"#,
    );
    let err = check_webview2(&cfg, "engine-config.toml").unwrap_err();
    assert_eq!(err.len(), 1);
    assert_eq!(err[0].item, "--remote-debugging-port");
    assert!(err[0].to_string().contains("--remote-debugging-port"));

    for switch in [
        "--no-sandbox",
        "--disable-web-security",
        "--ignore-certificate-errors",
        "--remote-debugging-pipe",
    ] {
        let cfg = WEBVIEW2_OK.replace(
            "additional-browser-arguments = []",
            &format!("additional-browser-arguments = [\"{switch}\"]"),
        );
        assert_eq!(check_webview2(&cfg, "x").unwrap_err()[0].item, switch);
    }
    let cfg = WEBVIEW2_OK.replace(
        "are-browser-extensions-enabled = false",
        "are-browser-extensions-enabled = true",
    );
    assert_eq!(
        check_webview2(&cfg, "x").unwrap_err()[0].item,
        "AreBrowserExtensionsEnabled=true"
    );
}

#[test]
fn webkitgtk_developer_extras_on_content_views_fail() {
    let cfg = WEBKIT_OK.replacen(
        "enable-developer-extras = false",
        "enable-developer-extras = true",
        1,
    );
    let err = check_webkitgtk(&cfg, "x").unwrap_err();
    assert_eq!(err.len(), 1);
    assert!(
        err[0].item.starts_with("content.enable-developer-extras"),
        "{err:?}"
    );

    for (from, to, item) in [
        ("sandbox = true", "sandbox = false", "sandbox = false"),
        (
            "tls-errors-policy = \"fail\"",
            "tls-errors-policy = \"ignore\"",
            "tls-errors-policy = ignore",
        ),
        (
            "automation-allowed = false",
            "automation-allowed = true",
            "automation-allowed = true",
        ),
    ] {
        let err = check_webkitgtk(&WEBKIT_OK.replace(from, to), "x").unwrap_err();
        assert_eq!(err[0].item, item);
    }
    // Omitting a forbidden setting is a violation too: engine defaults may change.
    let cfg = WEBKIT_OK.replacen("allow-universal-access-from-file-urls = false\n", "", 1);
    assert!(
        check_webkitgtk(&cfg, "x").unwrap_err()[0]
            .item
            .contains("not set to false")
    );
    // Unknown keys are rejected, so a typo cannot hide a setting.
    assert!(
        check_webkitgtk(
            &WEBKIT_OK.replace("[context]\n", "[context]\nsandbx = false\n"),
            "x"
        )
        .is_err()
    );
}

#[test]
fn source_scan_finds_direct_forbidden_calls() {
    let src = r#"
        settings.set_enable_developer_extras(true);
        // settings.set_enable_developer_extras(true);  (comment: ignored)
        ctx.set_tls_errors_policy(webkit2gtk::TLSErrorsPolicy::Ignore);
        let args = "--lang=vi --no-sandbox";
        std::env::set_var("WEBKIT_INSPECTOR_SERVER", "127.0.0.1:9222");
        settings.set_enable_developer_extras(false);
    "#;
    let items: Vec<_> = scan_source(src, "f.rs")
        .into_iter()
        .map(|v| v.item)
        .collect();
    assert_eq!(
        items,
        [
            "enable-developer-extras",
            "tls-errors-policy ignore",
            "--no-sandbox",
            "WEBKIT_INSPECTOR_SERVER"
        ]
    );
}

// covers: trust-boundaries/forbidden-engine-configuration#engine-debugging-enabled-through-the-environment
#[test]
fn startup_scrub_selects_engine_variables_only() {
    let env = [
        "PATH",
        "HOME",
        "WEBKIT_INSPECTOR_SERVER",
        "WEBKIT_INSPECTOR_HTTP_SERVER",
        "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS",
        "webkit_inspector_server",
        "JSC_useJIT",
        "WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
        "WEBKIT_FORCE_SANDBOX",
        "TAURI_WEBVIEW_AUTOMATION",
        "LANG",
        "GDK_BACKEND",
    ];
    assert_eq!(
        env_vars_to_scrub(env),
        [
            "JSC_useJIT",
            "TAURI_WEBVIEW_AUTOMATION",
            "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS",
            "WEBKIT_INSPECTOR_HTTP_SERVER",
            "WEBKIT_INSPECTOR_SERVER",
            "WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
            "webkit_inspector_server",
        ]
    );
}

#[test]
fn config_scan_binary_fails_on_a_seeded_workspace() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    for (rel, text) in [
        (
            "crates/vb-engine-webkitgtk/engine-config.toml",
            WEBKIT_OK.to_owned(),
        ),
        (
            "crates/vb-engine-webview2/engine-config.toml",
            WEBVIEW2_OK.replace(
                "additional-browser-arguments = []",
                r#"additional-browser-arguments = ["--remote-debugging-port=9222"]"#,
            ),
        ),
        ("crates/vb-app/src/lib.rs", "fn f() {}\n".to_owned()),
        (
            "crates/vb-app/src/e2e.rs",
            "fn g(s: &Settings) { s.set_enable_developer_extras(true); }\n".to_owned(),
        ),
        (
            "crates/vb-app/tests/env.rs",
            "const V: &str = \"WEBKIT_INSPECTOR_SERVER\";\n".to_owned(),
        ),
        ("crates/vb-app/build.rs", "fn main() {}\n".to_owned()),
    ] {
        let p = root.join(rel);
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, text).unwrap();
    }
    let out = Command::new(env!("CARGO_BIN_EXE_config-scan"))
        .arg(root)
        .output()
        .unwrap();
    let stderr = String::from_utf8_lossy(&out.stderr);
    assert!(!out.status.success());
    assert!(stderr.contains("--remote-debugging-port"), "{stderr}");
    assert!(
        !stderr.contains("e2e.rs"),
        "e2e-only code is skipped: {stderr}"
    );
    assert!(
        !stderr.contains("tests/env.rs"),
        "integration tests are not shipped: {stderr}"
    );

    // A forbidden call in build.rs is found.
    std::fs::write(
        root.join("crates/vb-app/build.rs"),
        "fn main() { println!(\"WEBKIT_INSPECTOR_SERVER\"); }\n",
    )
    .unwrap();
    let out = Command::new(env!("CARGO_BIN_EXE_config-scan"))
        .arg(root)
        .output()
        .unwrap();
    assert!(
        String::from_utf8_lossy(&out.stderr).contains("crates/vb-app/build.rs"),
        "build.rs is scanned"
    );
    std::fs::write(root.join("crates/vb-app/build.rs"), "fn main() {}\n").unwrap();

    // Fixing the configuration makes the scan pass (the e2e-only file is still skipped).
    std::fs::write(
        root.join("crates/vb-engine-webview2/engine-config.toml"),
        WEBVIEW2_OK,
    )
    .unwrap();
    let out = Command::new(env!("CARGO_BIN_EXE_config-scan"))
        .arg(root)
        .output()
        .unwrap();
    assert!(
        out.status.success(),
        "{}",
        String::from_utf8_lossy(&out.stderr)
    );
}
