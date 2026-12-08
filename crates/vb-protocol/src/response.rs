//! Responses to commands.

use crate::PROTOCOL_VERSION;
use serde::{Deserialize, Serialize};
use ts_rs::TS;

/// Error codes (design D7).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize, Deserialize, TS)]
#[serde(rename_all = "SCREAMING_SNAKE_CASE")]
pub enum ErrorCode {
    /// Malformed command: bad JSON, unknown type, missing or unknown field, out-of-range value.
    Validation,
    /// The caller's zone or page is not granted this command.
    Unauthorized,
    /// The command's protocol version is not supported.
    UnsupportedVersion,
    /// The window, tab, dialog or other target does not exist.
    NotFound,
    /// The engine failed to carry out the command.
    Engine,
    /// Storage failed.
    Storage,
    /// The command conflicts with the current state.
    Conflict,
}

/// The error part of a failed response.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize, TS)]
#[serde(rename_all = "camelCase")]
pub struct ErrorBody {
    /// The code; the UI chooses its localized text from it.
    pub code: ErrorCode,
    /// A developer-facing description (never shown to users, never containing payload values).
    pub message: String,
    /// The offending field, for validation errors.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub field: Option<String>,
}

impl ErrorBody {
    /// An error without a field.
    pub fn new(code: ErrorCode, message: impl Into<String>) -> Self {
        Self {
            code,
            message: message.into(),
            field: None,
        }
    }

    /// An error naming a field.
    pub fn with_field(
        code: ErrorCode,
        message: impl Into<String>,
        field: impl Into<String>,
    ) -> Self {
        Self {
            code,
            message: message.into(),
            field: Some(field.into()),
        }
    }
}

/// A response: `{ v, id, ok: true, result }` or `{ v, id, ok: false, error }`.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, TS)]
pub struct Response {
    /// Protocol version (1).
    pub v: u32,
    /// The command's id (empty when the command had no readable id).
    pub id: String,
    /// Whether the command succeeded.
    pub ok: bool,
    /// The result of a successful command (`null` when it returns nothing).
    #[ts(optional)]
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        deserialize_with = "crate::serde_util::present"
    )]
    pub result: Option<serde_json::Value>,
    /// The error of a failed command.
    #[ts(optional)]
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub error: Option<ErrorBody>,
}

impl Response {
    /// A successful response.
    pub fn ok(id: impl Into<String>, result: serde_json::Value) -> Self {
        Self {
            v: PROTOCOL_VERSION,
            id: id.into(),
            ok: true,
            result: Some(result),
            error: None,
        }
    }

    /// A failed response.
    pub fn err(id: impl Into<String>, error: ErrorBody) -> Self {
        Self {
            v: PROTOCOL_VERSION,
            id: id.into(),
            ok: false,
            result: None,
            error: Some(error),
        }
    }
}
