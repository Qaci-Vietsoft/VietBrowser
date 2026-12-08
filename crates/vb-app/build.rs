//! Build script: with the `shell` feature, Tauri's build step (configuration, the access-control
//! list from `capabilities/`, asset embedding inputs). Without it there is nothing to do.

fn main() {
    #[cfg(feature = "shell")]
    shell();
}

#[cfg(feature = "shell")]
fn shell() {
    // The chrome may call exactly one application command, `vb_dispatch`, the browser's command
    // entry (design D5, D7). Declaring it here makes Tauri require an explicit permission for it,
    // granted only to chrome windows (`capabilities/chrome.json`); no other Tauri plugin or API
    // command is granted except listening for the core's `vb://event` events.
    let attributes = tauri_build::Attributes::new()
        .app_manifest(tauri_build::AppManifest::new().commands(&["vb_dispatch"]));
    if let Err(e) = tauri_build::try_build(attributes) {
        panic!("tauri build step failed: {e:#}");
    }
}
