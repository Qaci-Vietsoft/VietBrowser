//! Linux engine adapter on WebKitGTK (webkit2gtk-4.1) (design D1-D4).
//!
//! The crate has two parts:
//!
//! - An engine-independent part, always compiled: the minimum-version rule and the start-up
//!   pre-flight ([`preflight`]), the data layout of the two engine environments ([`layout`],
//!   design D8), the engine configuration ([`config`]), the engine environment-variable guard
//!   ([`environment`]), the per-view channel's constants ([`channel`]) and pure mapping helpers
//!   ([`policy`]). It has L1 tests and builds on machines without the WebKitGTK development
//!   packages.
//! - The adapter itself, [`WebKitEngine`], behind the `real-engine` feature. It implements
//!   [`vb_engine::EngineHost`] on WebKitGTK and runs on the GTK main thread.
//!
//! # Shell integration (feature `real-engine`)
//!
//! How the Linux shell's seam (`vb-app` `shell::engine`: `EngineProvider`, `ShellEngine`) maps
//! onto this crate:
//!
//! 1. Before GTK or any other thread starts, the shell scrubs the engine environment (its own
//!    scrub, or [`environment::scrub_engine_environment`]) and sets `WEBKIT_FORCE_SANDBOX=1`.
//! 2. `EngineProvider::preflight(&DataDirs)`: [`preflight::preflight`] with a [`DataLayout`]
//!    built from the shell's directories (plain paths) and [`installed_version`]. It checks the
//!    environment guard, the WebKitGTK version, the sandbox prerequisites (unprivileged user
//!    namespaces, `bwrap`, `xdg-dbus-proxy`, the runtime-directory path length) and the data
//!    directories, makes no GTK call, and returns a [`StartupError`] for the native message.
//! 3. `EngineProvider::create`: after `gtk::init`, [`WebKitEngine::new`] repeats those checks and
//!    creates the content environment (sandboxed, automation off, TLS errors fail). It never
//!    falls back to an unsandboxed content context and creates nothing on failure.
//! 4. `ShellEngine::set_waker`: [`WebKitEngine::set_waker`]. The adapter calls the waker after it
//!    queues engine events or channel messages; the shell's idle pump then drains
//!    [`vb_engine::EngineHost::take_events`] and [`WebKitEngine::take_view_messages`]. No
//!    callback re-enters the core.
//! 5. `ShellEngine::attach_window(host, &WindowSurface)`: [`WebKitEngine::attach_window`] with
//!    the surface's overlay and chrome web view. The adapter adds a `gtk::Stack` overlay child
//!    holding the window's web views, positioned by its own `get-child-position` handler at the
//!    content rectangle of [`vb_engine::EngineHost::set_bounds`] (the whole overlay while a page
//!    is fullscreen); the handler declines every child it does not own. The chrome view's
//!    context becomes the chrome environment. Views (and bounds) the core gave for the window
//!    before it was attached are placed now; chrome-environment views requested before any
//!    chrome context existed are created now.
//! 6. The per-view channel ([`channel`]): [`WebKitEngine::take_view_messages`],
//!    [`WebKitEngine::post_to_view`] and [`WebKitEngine::deliver_event`]. The handler exists on
//!    chrome-environment views only, never on content views.
//! 7. `ShellEngine::detach_window`: [`WebKitEngine::detach_window`].
#![cfg(target_os = "linux")]

pub mod channel;
pub mod config;
pub mod environment;
pub mod layout;
pub mod policy;
pub mod preflight;

#[cfg(feature = "e2e")]
mod e2e;

#[cfg(feature = "real-engine")]
mod real;

#[cfg(feature = "real-engine")]
pub use real::{
    ChromeEnvironment, EngineOptions, WebKitEngine, default_downloads_dir, installed_version,
};

pub use channel::ViewMessage;
pub use layout::DataLayout;
pub use preflight::{MINIMUM_VERSION, MINIMUM_VERSION_API, RuntimeVersion, StartupError};
