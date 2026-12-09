//! Tauri 2 application shell and platform glue (design D1-D2).
//!
//! The modules without a feature build on any machine; [`shell`] (feature `shell`) needs the
//! WebKitGTK and GTK system packages of design D13, and `e2e` (feature `e2e`) is the test-only
//! control channel of the level L4 harness.

#[cfg(feature = "e2e")]
pub mod e2e;
pub mod paths;
pub mod policy;
#[cfg(feature = "shell")]
pub mod shell;
pub mod startup;
