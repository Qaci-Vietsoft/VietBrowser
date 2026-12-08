//! Raw calls for WebKitGTK APIs newer than the `v2_40` feature of webkit2gtk-rs 3.1, or not bound.
//! Diagnostics only (L5 renderer-isolation flags, L6 request details, L14 feature list).

use glib::translate::ToGlibPtr;
use serde_json::{json, Value};
use std::ffi::{c_char, c_int, c_void, CStr};

#[link(name = "webkit2gtk-4.1")]
extern "C" {
    // 2.34
    fn webkit_user_media_permission_is_for_display_device(req: *mut c_void) -> c_int;
    // 2.32
    fn webkit_media_key_system_permission_get_name(req: *mut c_void) -> *const c_char;
    // 2.42
    fn webkit_settings_get_all_features() -> *mut c_void;
    fn webkit_feature_list_get_length(list: *mut c_void) -> usize;
    fn webkit_feature_list_get(list: *mut c_void, index: usize) -> *mut c_void;
    fn webkit_feature_list_unref(list: *mut c_void);
    fn webkit_feature_get_identifier(f: *mut c_void) -> *const c_char;
    fn webkit_feature_get_category(f: *mut c_void) -> *const c_char;
    fn webkit_feature_get_status(f: *mut c_void) -> c_int;
    fn webkit_feature_get_default_value(f: *mut c_void) -> c_int;
    fn webkit_settings_get_feature_enabled(settings: *mut c_void, f: *mut c_void) -> c_int;
}

/// Version of the WebKitGTK library loaded at run time.
pub fn webkit_version() -> [u32; 3] {
    // SAFETY: plain getters without arguments.
    unsafe {
        [
            webkit2gtk::ffi::webkit_get_major_version(),
            webkit2gtk::ffi::webkit_get_minor_version(),
            webkit2gtk::ffi::webkit_get_micro_version(),
        ]
    }
}

fn cstr(p: *const c_char) -> Option<String> {
    if p.is_null() {
        None
    } else {
        // SAFETY: WebKit returns NUL-terminated strings owned by the object.
        Some(unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned())
    }
}

pub fn user_media_is_for_display(req: &webkit2gtk::UserMediaPermissionRequest) -> bool {
    let p: *mut webkit2gtk::ffi::WebKitUserMediaPermissionRequest = req.to_glib_none().0;
    // SAFETY: valid object pointer for the duration of the call.
    unsafe { webkit_user_media_permission_is_for_display_device(p as *mut c_void) != 0 }
}

pub fn media_key_system_name(req: &webkit2gtk::MediaKeySystemPermissionRequest) -> Option<String> {
    let p: *mut webkit2gtk::ffi::WebKitMediaKeySystemPermissionRequest = req.to_glib_none().0;
    // SAFETY: valid object pointer for the duration of the call.
    cstr(unsafe { webkit_media_key_system_permission_get_name(p as *mut c_void) })
}

/// Every WebKit feature flag with its status, default and value in `settings` (2.42+).
pub fn features(settings: &webkit2gtk::Settings) -> Value {
    let sp: *mut webkit2gtk::ffi::WebKitSettings = settings.to_glib_none().0;
    let statuses = ["embedder", "unstable", "internal", "developer", "testable", "preview", "stable", "mature"];
    let mut out = vec![];
    // SAFETY: the list is owned here and released with webkit_feature_list_unref.
    unsafe {
        let list = webkit_settings_get_all_features();
        let n = webkit_feature_list_get_length(list);
        for i in 0..n {
            let f = webkit_feature_list_get(list, i);
            let st = webkit_feature_get_status(f);
            out.push(json!({
                "id": cstr(webkit_feature_get_identifier(f)),
                "category": cstr(webkit_feature_get_category(f)),
                "status": statuses.get(st as usize).copied().unwrap_or("?"),
                "default": webkit_feature_get_default_value(f) != 0,
                "enabled": webkit_settings_get_feature_enabled(sp as *mut c_void, f) != 0,
            }));
        }
        webkit_feature_list_unref(list);
    }
    json!(out)
}
