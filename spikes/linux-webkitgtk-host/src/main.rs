//! VietBrowser Linux feasibility prototype (throwaway; design D15 gates L1-L14).
//!
//! A Tauri 2 window whose chrome page is bundled, plus raw WebKitGTK content views in a separate
//! `WebKitWebContext` placed in the content rectangle, and a chrome-context overlay view above them.

mod cmd;
mod control;
mod ffi;
mod host;
mod log;
mod scrub;

use serde_json::json;

fn main() {
    // Negative control for gate L5 only: show what the engine does when the scrub is skipped.
    let no_scrub = std::env::args().any(|a| a == "--unsafe-no-env-scrub");
    let scrubbed = if no_scrub { vec![] } else { scrub::scrub_engine_env() };
    log::init();
    log::ev(
        "start",
        json!({
            "pid": std::process::id(),
            "e2e": cfg!(feature = "e2e"),
            "env_scrub": !no_scrub,
            "webkit_runtime": ffi::webkit_version(),
        }),
    );
    for name in scrubbed {
        log::ev("security", json!({"kind": "engine-env-var-ignored", "var": name}));
    }
    if no_scrub {
        log::ev("security", json!({"kind": "env-scrub-disabled-negative-control"}));
    }
    tauri::Builder::default()
        .invoke_handler(tauri::generate_handler![
            cmd::ping,
            cmd::ack,
            cmd::report,
            cmd::get_config,
            cmd::set_content_insets,
            cmd::overlay_show,
            cmd::overlay_hide,
            cmd::overlay_select,
            cmd::navigate,
            cmd::new_tab,
            cmd::activate_tab,
            cmd::go_back,
            cmd::reload,
        ])
        .setup(|app| host::setup(app))
        .run(tauri::generate_context!())
        .expect("error while running tauri application");
}
