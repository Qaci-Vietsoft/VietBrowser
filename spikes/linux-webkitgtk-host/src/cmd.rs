//! Tauri IPC commands for the chrome page (zone Z1). The caller is identified by the delivering
//! webview's label, never by payload fields.

use crate::host::{self, Rect};
use crate::log::ev;
use serde::Deserialize;
use serde_json::{json, Value};

fn caller(w: &tauri::Webview) -> Result<(), String> {
    if w.label() == "main" {
        Ok(())
    } else {
        ev("security", json!({"kind": "ipc-rejected", "label": w.label()}));
        Err("unauthorized caller".into())
    }
}

#[tauri::command]
pub fn ping(webview: tauri::Webview, seq: u64, payload: String) -> Result<Value, String> {
    caller(&webview)?;
    Ok(json!({"seq": seq, "echo": payload, "core_t_ms": crate::log::t_ms(), "main_thread": gtk::is_initialized_main_thread()}))
}

#[tauri::command]
pub fn ack(webview: tauri::Webview, seq: u64) -> Result<(), String> {
    caller(&webview)?;
    ev("chrome.ack", json!({"seq": seq}));
    Ok(())
}

#[tauri::command]
pub fn report(webview: tauri::Webview, kind: String, data: Value) -> Result<(), String> {
    caller(&webview)?;
    ev("chrome.report", json!({"kind": kind, "data": data, "caller": webview.label()}));
    Ok(())
}

#[tauri::command]
pub fn get_config(webview: tauri::Webview) -> Result<Value, String> {
    caller(&webview)?;
    Ok(host::config())
}

#[derive(Deserialize)]
pub struct InsetsArg {
    top: f64,
    left: f64,
    right: f64,
    bottom: f64,
}

#[tauri::command]
pub fn set_content_insets(webview: tauri::Webview, insets: InsetsArg) -> Result<Value, String> {
    caller(&webview)?;
    host::set_insets(insets.top, insets.left, insets.right, insets.bottom)
}

#[derive(Deserialize)]
pub struct RectArg {
    x: f64,
    y: f64,
    width: f64,
    height: f64,
}

#[tauri::command]
pub fn overlay_show(webview: tauri::Webview, rect: RectArg, items: Value) -> Result<(), String> {
    caller(&webview)?;
    let ok = [rect.x, rect.y, rect.width, rect.height].iter().all(|v| v.is_finite() && *v >= 0.0 && *v < 20000.0);
    if !ok || !items.is_array() {
        return Err("invalid overlay request".into());
    }
    host::overlay_show(
        Rect { x: rect.x as i32, y: rect.y as i32, w: rect.width as i32, h: rect.height as i32 },
        items,
    );
    Ok(())
}

#[tauri::command]
pub fn overlay_hide(webview: tauri::Webview, reason: String) -> Result<(), String> {
    caller(&webview)?;
    host::overlay_hide(&reason);
    Ok(())
}

#[tauri::command]
pub fn overlay_select(webview: tauri::Webview, index: i64) -> Result<(), String> {
    caller(&webview)?;
    host::overlay_select(index);
    Ok(())
}

#[tauri::command]
pub fn navigate(webview: tauri::Webview, url: String) -> Result<(), String> {
    caller(&webview)?;
    host::chrome_navigate(&url)
}

#[tauri::command]
pub fn new_tab(webview: tauri::Webview, url: Option<String>) -> Result<u32, String> {
    caller(&webview)?;
    Ok(host::chrome_new_tab(url))
}

#[tauri::command]
pub fn activate_tab(webview: tauri::Webview, id: u32) -> Result<(), String> {
    caller(&webview)?;
    host::chrome_activate(id);
    Ok(())
}

#[tauri::command]
pub fn go_back(webview: tauri::Webview) -> Result<(), String> {
    caller(&webview)?;
    host::chrome_go_back();
    Ok(())
}

#[tauri::command]
pub fn reload(webview: tauri::Webview) -> Result<(), String> {
    caller(&webview)?;
    host::chrome_reload();
    Ok(())
}
