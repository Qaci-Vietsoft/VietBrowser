//! Fluent localization catalogs shared by Rust and the UI (design D10).
#![forbid(unsafe_code)]

mod fold;

pub use fold::{fold, nfc};
