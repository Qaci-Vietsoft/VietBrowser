//! Two-stage command parsing (task 2.2, `trust-boundaries/validated-command-protocol`).
//!
//! 1. [`parse_envelope`] checks size, JSON syntax, the envelope fields (`v`, `id`, `type`,
//!    `payload`, nothing else), the protocol version, and that `type` exists in the schema. The
//!    result names the [`CommandType`] so that the router can authorize it for the caller's zone
//!    before the payload is examined.
//! 2. [`RawCommand::into_command`] deserializes the payload against the command's schema (unknown
//!    fields rejected) and applies the range checks.
//!
//! Both stages are pure: they never touch browser state, so a rejected command is never partially
//! applied. Error messages never echo payload values.

use crate::PROTOCOL_VERSION;
use crate::command::{Command, CommandType, Validate};
use crate::limits::{MAX_COMMAND_BYTES, MAX_ID_LEN};
use crate::response::{ErrorBody, ErrorCode};
use serde_json::Value;

/// A command whose envelope is valid and whose type exists; the payload is not yet checked.
#[derive(Debug, Clone, PartialEq)]
pub struct RawCommand {
    /// The command id.
    pub id: String,
    /// The command type.
    pub command_type: CommandType,
    payload: Value,
}

/// A rejected command: the id to answer (when one could be read) and the error.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Rejected {
    /// The command id, if it was readable.
    pub id: Option<String>,
    /// The error to return.
    pub error: ErrorBody,
}

impl Rejected {
    fn new(id: Option<&str>, error: ErrorBody) -> Self {
        Self {
            id: id.map(str::to_owned),
            error,
        }
    }
}

fn validation(id: Option<&str>, message: &str, field: Option<&str>) -> Rejected {
    let error = match field {
        Some(f) => ErrorBody::with_field(ErrorCode::Validation, message, f),
        None => ErrorBody::new(ErrorCode::Validation, message),
    };
    Rejected::new(id, error)
}

fn valid_id(id: &str) -> bool {
    !id.is_empty()
        && id.len() <= MAX_ID_LEN
        && id
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || matches!(b, b'.' | b'_' | b':' | b'-'))
}

/// Stage 1: parses and checks the envelope of a serialized command.
pub fn parse_envelope(input: &str) -> Result<RawCommand, Rejected> {
    if input.len() > MAX_COMMAND_BYTES {
        return Err(validation(None, "command too large", None));
    }
    let value: Value =
        serde_json::from_str(input).map_err(|_| validation(None, "malformed JSON", None))?;
    parse_envelope_value(value)
}

/// Stage 1 for an already-parsed JSON value (Tauri IPC delivers parsed values).
pub fn parse_envelope_value(value: Value) -> Result<RawCommand, Rejected> {
    let Value::Object(mut obj) = value else {
        return Err(validation(None, "command must be a JSON object", None));
    };

    // The id first, so that every later error can be answered.
    let id = match obj.remove("id") {
        Some(Value::String(s)) if valid_id(&s) => s,
        Some(_) => return Err(validation(None, "invalid id", Some("id"))),
        None => return Err(validation(None, "required", Some("id"))),
    };
    let rid = Some(id.as_str());

    match obj.remove("v") {
        Some(Value::Number(n)) if n.is_u64() => match n.as_u64() {
            Some(v) if v == u64::from(PROTOCOL_VERSION) => {}
            _ => {
                return Err(Rejected::new(
                    rid,
                    ErrorBody::with_field(
                        ErrorCode::UnsupportedVersion,
                        format!("unsupported protocol version; supported: {PROTOCOL_VERSION}"),
                        "v",
                    ),
                ));
            }
        },
        Some(_) => return Err(validation(rid, "must be a non-negative integer", Some("v"))),
        None => return Err(validation(rid, "required", Some("v"))),
    }

    let command_type = match obj.remove("type") {
        Some(Value::String(t)) => CommandType::from_wire(&t)
            .ok_or_else(|| validation(rid, "unknown command type", Some("type")))?,
        Some(_) => return Err(validation(rid, "must be a string", Some("type"))),
        None => return Err(validation(rid, "required", Some("type"))),
    };

    let payload = match obj.remove("payload") {
        Some(p @ Value::Object(_)) => p,
        Some(_) => return Err(validation(rid, "must be an object", Some("payload"))),
        None => return Err(validation(rid, "required", Some("payload"))),
    };

    if let Some(extra) = obj.keys().next() {
        let field = extra.clone();
        return Err(validation(rid, "unknown envelope field", Some(&field)));
    }

    Ok(RawCommand {
        id,
        command_type,
        payload,
    })
}

impl RawCommand {
    /// Stage 2: deserializes the payload against the schema of `command_type` and applies the
    /// range checks.
    pub fn into_command(self) -> Result<(String, Command), Rejected> {
        let RawCommand {
            id,
            command_type,
            payload,
        } = self;
        let command = match Command::from_payload(command_type, payload) {
            Ok(c) => c,
            Err(e) => {
                let path = e.path().to_string();
                let (message, field) = describe_serde_error(&e.into_inner().to_string(), &path);
                return Err(validation(Some(&id), message, field.as_deref()));
            }
        };
        if let Err(fe) = command.validate() {
            return Err(validation(Some(&id), &fe.message, Some(&fe.field)));
        }
        Ok((id, command))
    }
}

/// Parses and fully validates a serialized command (both stages).
pub fn parse_command(input: &str) -> Result<(String, Command), Rejected> {
    parse_envelope(input)?.into_command()
}

/// Turns a serde error into a message that does not echo values, plus the field it concerns.
fn describe_serde_error(msg: &str, path: &str) -> (&'static str, Option<String>) {
    // serde reports a missing field at the containing path, naming it in backticks
    // ("missing field `tabId`"); for an unknown field the path already ends with its name.
    let named = || msg.split('`').nth(1).map(str::to_owned);
    let base = if path == "." { "" } else { path };
    let join = |f: String| {
        if base.is_empty() {
            f
        } else {
            format!("{base}.{f}")
        }
    };
    if msg.starts_with("missing field") {
        ("required", named().map(join))
    } else if msg.starts_with("unknown field") {
        (
            "unknown field",
            if base.is_empty() {
                named()
            } else {
                Some(base.to_owned())
            },
        )
    } else if msg.starts_with("unknown variant") {
        (
            "unknown value",
            Some(base.to_owned()).filter(|b| !b.is_empty()),
        )
    } else {
        (
            "invalid value",
            Some(base.to_owned()).filter(|b| !b.is_empty()),
        )
    }
}
