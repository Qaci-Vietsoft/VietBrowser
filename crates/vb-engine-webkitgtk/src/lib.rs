//! Linux engine adapter on WebKitGTK (webkit2gtk-4.1) (design D1-D4).
//!
//! The crate has two parts:
//!
//! - An engine-independent part, always compiled: the minimum-version rule ([`preflight`]), the
//!   start-up pre-flight of the web process sandbox, the data layout of the two engine
//!   environments ([`layout`], design D8), the engine configuration ([`config`]), the engine
//!   environment-variable guard ([`environment`]) and pure mapping helpers ([`policy`]). It has
//!   L1 tests and builds on machines without the WebKitGTK development packages.
//! - The adapter itself, [`WebKitEngine`], behind the `real-engine` feature. It implements
//!   [`vb_engine::EngineHost`] on WebKitGTK and runs on the GTK main thread.
//!
//! # Shell integration (feature `real-engine`)
//!
//! 1. Before GTK or any other thread starts, the shell scrubs the engine environment
//!    ([`environment::scrub_engine_environment`]).
//! 2. After `gtk::init`, it builds the engine with [`WebKitEngine::new`]. That runs the
//!    pre-flight: the WebKitGTK version, the sandbox (unprivileged user namespaces, `bwrap`,
//!    `xdg-dbus-proxy`, the runtime-directory path length), the environment guard, the engine
//!    configuration and the data directories. On failure it returns a [`StartupError`] for the
//!    shell's native error message and creates nothing; it never falls back to an unsandboxed
//!    content context.
//! 3. For each browser window the shell calls [`WebKitEngine::attach_host`] with a
//!    `gtk::Overlay` whose main child is the chrome web view. The adapter adds a `gtk::Stack`
//!    overlay child holding the window's web views and places it at the content rectangle given
//!    by [`vb_engine::EngineHost::set_bounds`] (the whole overlay while a page is fullscreen).
//! 4. Engine events are queued on the GTK main thread. The adapter calls the wake-up callback
//!    of [`EngineOptions`] whenever it queues one; the shell then schedules the core's pump
//!    (for example with `glib::idle_add_local_once`), which drains them with
//!    [`vb_engine::EngineHost::take_events`]. No callback re-enters the core.
#![cfg(target_os = "linux")]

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
pub use real::{ChromeEnvironment, EngineOptions, WebKitEngine};

pub use layout::DataLayout;
pub use preflight::{MINIMUM_VERSION, MINIMUM_VERSION_API, RuntimeVersion, StartupError};
