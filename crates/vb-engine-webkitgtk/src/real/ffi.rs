//! Raw WebKitGTK calls the bindings (webkit2gtk-rs 3.1, feature `v2_40`) do not offer.
//!
//! The 2.42 feature-flag functions are resolved with `dlsym` at run time, after the version
//! check, so that an older library reaches [`crate::preflight::check_version`] instead of failing
//! to load.

use crate::preflight::RuntimeVersion;
use glib::translate::ToGlibPtr;
use std::ffi::{CStr, c_char, c_int, c_void};

/// The WebKitGTK version loaded at run time.
pub(crate) fn installed_version() -> RuntimeVersion {
    // SAFETY: plain getters without arguments or preconditions.
    unsafe {
        RuntimeVersion::new(
            webkit2gtk::ffi::webkit_get_major_version(),
            webkit2gtk::ffi::webkit_get_minor_version(),
            webkit2gtk::ffi::webkit_get_micro_version(),
        )
    }
}

/// Resolves a function of the loaded libraries by name.
///
/// # Safety
///
/// `T` must be the `unsafe extern "C" fn` type matching the C prototype of `name`.
unsafe fn symbol<T: Copy>(name: &CStr) -> Option<T> {
    assert_eq!(size_of::<T>(), size_of::<*mut c_void>());
    // SAFETY: dlsym with RTLD_DEFAULT and a NUL-terminated name has no other precondition.
    let p = unsafe { libc::dlsym(libc::RTLD_DEFAULT, name.as_ptr()) };
    if p.is_null() {
        None
    } else {
        // SAFETY: `p` is the address of the function `name`; the caller guarantees that `T` is
        // its function pointer type, which has the size of a data pointer on Linux.
        Some(unsafe { std::mem::transmute_copy::<*mut c_void, T>(&p) })
    }
}

type GetAllFeatures = unsafe extern "C" fn() -> *mut c_void;
type FeatureListLength = unsafe extern "C" fn(*mut c_void) -> usize;
type FeatureListGet = unsafe extern "C" fn(*mut c_void, usize) -> *mut c_void;
type FeatureListUnref = unsafe extern "C" fn(*mut c_void);
type FeatureIdentifier = unsafe extern "C" fn(*mut c_void) -> *const c_char;
type SetFeatureEnabled =
    unsafe extern "C" fn(*mut webkit2gtk::ffi::WebKitSettings, *mut c_void, c_int);
type GetFeatureEnabled =
    unsafe extern "C" fn(*mut webkit2gtk::ffi::WebKitSettings, *mut c_void) -> c_int;

/// The 2.42 feature-flag API.
struct FeatureApi {
    all: GetAllFeatures,
    len: FeatureListLength,
    get: FeatureListGet,
    unref: FeatureListUnref,
    id: FeatureIdentifier,
    set: SetFeatureEnabled,
    enabled: GetFeatureEnabled,
}

impl FeatureApi {
    fn resolve() -> Result<Self, String> {
        /// # Safety
        /// As for [`symbol`].
        unsafe fn need<T: Copy>(name: &CStr) -> Result<T, String> {
            // SAFETY: forwarded from the caller.
            unsafe { symbol(name) }.ok_or_else(|| format!("WebKitGTK function {name:?} not found"))
        }
        // SAFETY: each type alias matches the WebKitGTK 2.42 prototype of the named function
        // (WebKitFeature.h, WebKitSettings.h).
        unsafe {
            Ok(FeatureApi {
                all: need(c"webkit_settings_get_all_features")?,
                len: need(c"webkit_feature_list_get_length")?,
                get: need(c"webkit_feature_list_get")?,
                unref: need(c"webkit_feature_list_unref")?,
                id: need(c"webkit_feature_get_identifier")?,
                set: need(c"webkit_settings_set_feature_enabled")?,
                enabled: need(c"webkit_settings_get_feature_enabled")?,
            })
        }
    }
}

/// Sets the WebKit feature `identifier` on `settings` and reads it back. Returns `Ok(None)` when
/// this WebKitGTK has no such feature (then there is nothing to switch).
pub(crate) fn set_feature(
    settings: &webkit2gtk::Settings,
    identifier: &str,
    enabled: bool,
) -> Result<Option<bool>, String> {
    let api = FeatureApi::resolve()?;
    let sp: *mut webkit2gtk::ffi::WebKitSettings = settings.to_glib_none().0;
    // SAFETY: the list is owned here and released with webkit_feature_list_unref; features are
    // borrowed from the list while it is alive; identifiers are NUL-terminated strings owned by
    // their feature; `sp` is a valid settings object for the duration of the calls.
    unsafe {
        let list = (api.all)();
        if list.is_null() {
            return Err("webkit_settings_get_all_features returned NULL".into());
        }
        let mut result = None;
        for i in 0..(api.len)(list) {
            let f = (api.get)(list, i);
            let id = (api.id)(f);
            if !id.is_null() && CStr::from_ptr(id).to_bytes() == identifier.as_bytes() {
                (api.set)(sp, f, c_int::from(enabled));
                result = Some((api.enabled)(sp, f) != 0);
                break;
            }
        }
        (api.unref)(list);
        Ok(result)
    }
}

/// Answers a `query-permission-state` signal (2.40) with "denied": the foundation grants no
/// permission, so `navigator.permissions.query` must agree with the denial (finding S7).
/// `query` is the signal's boxed `WebKitPermissionStateQuery` argument.
pub(crate) fn deny_permission_query(query: &glib::Value) -> bool {
    let gvalue: *const glib::gobject_ffi::GValue = query.to_glib_none().0;
    // SAFETY: `gvalue` points to the signal argument, a GValue holding a boxed
    // WebKitPermissionStateQuery that stays alive for the duration of the signal emission.
    let ptr = unsafe { glib::gobject_ffi::g_value_get_boxed(gvalue) }
        as *mut webkit2gtk::ffi::WebKitPermissionStateQuery;
    if ptr.is_null() {
        return false;
    }
    // SAFETY: `ptr` is the live query of the current emission; finishing it once is the
    // documented way to answer the signal.
    unsafe {
        webkit2gtk::ffi::webkit_permission_state_query_finish(
            ptr,
            webkit2gtk::ffi::WEBKIT_PERMISSION_STATE_DENIED,
        );
    }
    true
}
