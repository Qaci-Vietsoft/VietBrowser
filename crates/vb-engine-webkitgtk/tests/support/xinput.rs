//! Real X input for the L3 tests, through the XTest extension (as the feasibility harness did
//! through AT-SPI): the X server generates the events, so GTK and WebKit see exactly what a user's
//! mouse and keyboard produce, including the user activation pages need.
//!
//! `libXtst` is loaded at run time with `dlopen`; the X display is GDK's own connection.

use gtk::gdk;
use gtk::prelude::*;
use std::ffi::{CStr, c_char, c_int, c_uint, c_ulong, c_void};
use std::sync::OnceLock;

type FakeMotion = unsafe extern "C" fn(*mut c_void, c_int, c_int, c_int, c_ulong) -> c_int;
type FakeButton = unsafe extern "C" fn(*mut c_void, c_uint, c_int, c_ulong) -> c_int;
type FakeKey = unsafe extern "C" fn(*mut c_void, c_uint, c_int, c_ulong) -> c_int;
type Flush = unsafe extern "C" fn(*mut c_void) -> c_int;
type KeysymToKeycode = unsafe extern "C" fn(*mut c_void, c_ulong) -> u8;
type GetXDisplay = unsafe extern "C" fn(*mut c_void) -> *mut c_void;

struct Api {
    motion: FakeMotion,
    button: FakeButton,
    key: FakeKey,
    flush: Flush,
    keycode: KeysymToKeycode,
    xdisplay: GetXDisplay,
}

/// Looks up `name` in `handle` (or the whole process for a null handle).
///
/// # Safety
///
/// `T` must be the function pointer type of the C symbol `name`.
unsafe fn sym<T: Copy>(handle: *mut c_void, name: &CStr) -> Option<T> {
    // SAFETY: dlsym with a valid handle (or RTLD_DEFAULT) and a NUL-terminated name.
    let p = unsafe {
        libc::dlsym(
            if handle.is_null() {
                libc::RTLD_DEFAULT
            } else {
                handle
            },
            name.as_ptr(),
        )
    };
    if p.is_null() {
        return None;
    }
    // SAFETY: the caller names the symbol's real type; function pointers and data pointers have
    // the same size on Linux.
    Some(unsafe { std::mem::transmute_copy::<*mut c_void, T>(&p) })
}

fn api() -> Result<&'static Api, String> {
    static API: OnceLock<Result<Api, String>> = OnceLock::new();
    API.get_or_init(|| {
        let lib = c"libXtst.so.6";
        // SAFETY: dlopen of a system library by name.
        let h = unsafe { libc::dlopen(lib.as_ptr() as *const c_char, libc::RTLD_NOW) };
        if h.is_null() {
            return Err("libXtst.so.6 not found".into());
        }
        // SAFETY: each symbol is looked up with its documented C prototype.
        unsafe {
            Ok(Api {
                motion: sym(h, c"XTestFakeMotionEvent").ok_or("XTestFakeMotionEvent")?,
                button: sym(h, c"XTestFakeButtonEvent").ok_or("XTestFakeButtonEvent")?,
                key: sym(h, c"XTestFakeKeyEvent").ok_or("XTestFakeKeyEvent")?,
                flush: sym(std::ptr::null_mut(), c"XFlush").ok_or("XFlush")?,
                keycode: sym(std::ptr::null_mut(), c"XKeysymToKeycode")
                    .ok_or("XKeysymToKeycode")?,
                xdisplay: sym(std::ptr::null_mut(), c"gdk_x11_display_get_xdisplay")
                    .ok_or("gdk_x11_display_get_xdisplay")?,
            })
        }
    })
    .as_ref()
    .map_err(|e| e.clone())
}

fn display() -> Result<(*mut c_void, &'static Api), String> {
    use glib::translate::ToGlibPtr;
    let api = api()?;
    let d = gdk::Display::default().ok_or("no GDK display")?;
    let p: *mut gdk::ffi::GdkDisplay = d.to_glib_none().0;
    // SAFETY: GDK FFI on GDK's default display, which is an X11 display (GDK_BACKEND=x11).
    let x = unsafe { (api.xdisplay)(p as *mut c_void) };
    if x.is_null() {
        return Err("not an X11 display".into());
    }
    Ok((x, api))
}

/// The screen coordinates of the middle of `widget`.
pub fn center_of(widget: &gtk::Widget) -> Result<(i32, i32), String> {
    let top = widget.toplevel().ok_or("no toplevel")?;
    let a = widget.allocation();
    let (x, y) = widget
        .translate_coordinates(&top, a.width() / 2, a.height() / 2)
        .ok_or("widget not in its toplevel")?;
    let win = top.window().ok_or("toplevel not realized")?;
    let (_, ox, oy) = win.origin();
    Ok((ox + x, oy + y))
}

/// Moves the pointer to screen coordinates (`x`, `y`).
pub fn move_to(x: i32, y: i32) -> Result<(), String> {
    let (d, api) = display()?;
    // SAFETY: XTest FFI on GDK's open X display; screen -1 is the current screen.
    unsafe {
        (api.motion)(d, -1, x, y, 0);
        (api.flush)(d);
    }
    Ok(())
}

/// Presses (`down`) or releases button 1.
pub fn button(down: bool) -> Result<(), String> {
    let (d, api) = display()?;
    // SAFETY: XTest FFI on GDK's open X display.
    unsafe {
        (api.button)(d, 1, c_int::from(down), 0);
        (api.flush)(d);
    }
    Ok(())
}

/// Presses (`down`) or releases the key that produces `keysym`.
pub fn key(keysym: u32, down: bool) -> Result<(), String> {
    let (d, api) = display()?;
    // SAFETY: XTest and Xlib FFI on GDK's open X display.
    unsafe {
        let code = (api.keycode)(d, c_ulong::from(keysym));
        if code == 0 {
            return Err(format!("no keycode for keysym {keysym:#x}"));
        }
        (api.key)(d, c_uint::from(code), c_int::from(down), 0);
        (api.flush)(d);
    }
    Ok(())
}

/// Keysyms of the modifiers.
pub const CONTROL_L: u32 = 0xffe3;
/// Left Shift.
pub const SHIFT_L: u32 = 0xffe1;
/// Left Alt.
pub const ALT_L: u32 = 0xffe9;
