//! Versioned UI-to-core command and event protocol (design D7).
//!
//! Every message between the browser chrome (or an internal page or overlay) and the native core
//! is one of three JSON shapes:
//!
//! - a **command** ([`CommandEnvelope`]): `{ "v": 1, "id": "c-184", "type": "tab.close", "payload": {...} }`
//! - a **response** ([`Response`]): `{ "v": 1, "id": "c-184", "ok": true, "result": null }`
//! - an **event** ([`EventEnvelope`]): `{ "v": 1, "type": "tab.updated", "windowId": 1, "seq": 9, "payload": {...} }`
//!
//! Incoming commands are parsed in two stages by [`validate`]: the envelope first (version, id,
//! type), so that the router can authorize the command type for the caller's zone before the
//! payload is looked at, then the payload (schema and range checks). Nothing in this crate changes
//! any state, so a rejected command can never be partially applied.
//!
//! TypeScript types for the UI are generated from these definitions with `ts-rs` and committed in
//! `ui/src/protocol/`; `cargo xtask check` fails when they are stale (see `export.rs`).
#![forbid(unsafe_code)]

mod command;
mod event;
#[cfg(test)]
mod export;
mod ids;
mod response;
mod serde_util;
mod types;
pub mod validate;

pub use command::*;
pub use event::*;
pub use ids::*;
pub use response::*;
pub use types::*;

/// The only protocol version this core accepts and emits.
pub const PROTOCOL_VERSION: u32 = 1;

/// Upper bounds used by the range checks. They are generous for real use and small enough that a
/// misbehaving caller cannot make the core allocate or work without bound.
pub mod limits {
    /// Maximum size of one serialized command, in bytes.
    pub const MAX_COMMAND_BYTES: usize = 64 * 1024;
    /// Maximum length of a command id, in bytes (ASCII letters, digits, `.`, `_`, `:` and `-`).
    pub const MAX_ID_LEN: usize = 64;
    /// Maximum length of a URL carried in a command, in bytes.
    pub const MAX_URL_LEN: usize = 16 * 1024;
    /// Maximum length of omnibox or search text, in bytes.
    pub const MAX_TEXT_LEN: usize = 16 * 1024;
    /// Maximum length of a host name, in bytes.
    pub const MAX_HOST_LEN: usize = 253;
    /// Maximum length of a settings key or section name, in bytes.
    pub const MAX_KEY_LEN: usize = 128;
    /// Maximum number of keys in one `settings.get`.
    pub const MAX_SETTINGS_KEYS: usize = 64;
    /// Maximum `limit` of `history.query`.
    pub const MAX_HISTORY_PAGE: u32 = 500;
    /// Maximum `limit` of `history.top`.
    pub const MAX_TOP_SITES: u32 = 50;
    /// Maximum number of ids in one `history.delete`.
    pub const MAX_DELETE_IDS: usize = 1000;
    /// Maximum target index of `tab.move` (the core also checks it against the tab count).
    pub const MAX_TAB_INDEX: u32 = 10_000;
    /// Maximum content inset on any edge, in CSS pixels.
    pub const MAX_INSET: f64 = 8192.0;
    /// Accepted device scale factor range.
    pub const SCALE_RANGE: (f64, f64) = (0.25, 8.0);
    /// Maximum length of a script dialog's text response, in bytes.
    pub const MAX_DIALOG_TEXT_LEN: usize = 16 * 1024;
}
