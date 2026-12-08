//! The command router (design D5, D6): every command from the chrome, an overlay or an internal
//! page passes through [`route`].
//!
//! Order of checks, each of which can reject the command before any state changes:
//!
//! 1. **Caller context** from the delivering view ([`ViewRegistry::context_for`]); unregistered
//!    views and web content are refused outright. Nothing in the message affects the context.
//! 2. **Envelope** (version, id, type) via [`parse_envelope`].
//! 3. **Type authorization** against the grant matrix ([`grants::authorize_type`]).
//! 4. **Payload** schema and range checks ([`vb_protocol::validate::RawCommand::into_command`]).
//! 5. **Command authorization** (own window only, settings subsets) ([`grants::authorize_command`]).
//! 6. Dispatch to the [`CommandHandler`].
//!
//! Every rejection in steps 1-5 is recorded as a [`SecurityEvent::CommandRejected`] with the
//! caller's zone and origin and the error code, never the payload.

use serde_json::Value;
use vb_protocol::validate::{RawCommand, Rejected, parse_envelope, parse_envelope_value};
use vb_protocol::{Command, ErrorBody, ErrorCode, Response};
use vb_security::events::{SecurityEvent, SecuritySink};
use vb_security::grants;
use vb_security::views::{ViewKey, ViewRegistry};
use vb_security::{CallerContext, Zone};

/// Carries out authorized, validated commands.
pub trait CommandHandler {
    /// Handles one command; returns the response result (`Value::Null` for none).
    fn handle(&mut self, ctx: &CallerContext, command: Command) -> Result<Value, ErrorBody>;
}

/// Where the command came from and how it arrived.
#[derive(Debug, Clone, Copy)]
pub enum Input<'a> {
    /// Serialized JSON (per-view engine channel).
    Text(&'a str),
    /// Already-parsed JSON (Tauri IPC).
    Value(&'a Value),
}

fn code_name(code: ErrorCode) -> &'static str {
    match code {
        ErrorCode::Validation => "VALIDATION",
        ErrorCode::Unauthorized => "UNAUTHORIZED",
        ErrorCode::UnsupportedVersion => "UNSUPPORTED_VERSION",
        ErrorCode::NotFound => "NOT_FOUND",
        ErrorCode::Engine => "ENGINE",
        ErrorCode::Storage => "STORAGE",
        ErrorCode::Conflict => "CONFLICT",
    }
}

/// Routes one command and returns the response to send back to the delivering view.
pub fn route(
    registry: &ViewRegistry,
    sink: &dyn SecuritySink,
    handler: &mut dyn CommandHandler,
    source: &ViewKey,
    input: Input<'_>,
) -> Response {
    let envelope = || match input {
        Input::Text(t) => parse_envelope(t),
        Input::Value(v) => parse_envelope_value(v.clone()),
    };
    let reject = |zone: &'static str, origin: &str, command: Option<&'static str>, r: Rejected| {
        sink.record(SecurityEvent::CommandRejected {
            zone,
            origin: origin.to_owned(),
            command,
            code: code_name(r.error.code),
        });
        Response::err(r.id.unwrap_or_default(), r.error)
    };
    let unauthorized = |id: Option<String>, message: &str| Rejected {
        id,
        error: ErrorBody::new(ErrorCode::Unauthorized, message),
    };

    // 1. Caller context, from the delivering view only.
    let Some(ctx) = registry.context_for(source) else {
        let parsed = envelope().ok();
        let (id, command) = parsed.map_or((None, None), |p| {
            (Some(p.id), Some(p.command_type.as_str()))
        });
        return reject(
            "unknown",
            "unknown",
            command,
            unauthorized(id, "unregistered view"),
        );
    };
    if matches!(ctx.zone, Zone::Content | Zone::Core) {
        // Web content has no command channel; anything arriving from it is refused. The envelope
        // is parsed (purely) only to name the command in the log.
        let parsed = envelope().ok();
        let (id, command) = parsed.map_or((None, None), |p| {
            (Some(p.id), Some(p.command_type.as_str()))
        });
        return reject(
            ctx.zone.as_str(),
            &ctx.origin,
            command,
            unauthorized(id, grants::Denial::NoGrants.message()),
        );
    }

    // 2. Envelope.
    let raw: RawCommand = match envelope() {
        Ok(r) => r,
        Err(r) => return reject(ctx.zone.as_str(), &ctx.origin, None, r),
    };
    let type_name = raw.command_type.as_str();

    // 3. Type authorization, before the payload is examined.
    if let Err(d) = grants::authorize_type(&ctx, raw.command_type) {
        return reject(
            ctx.zone.as_str(),
            &ctx.origin,
            Some(type_name),
            unauthorized(Some(raw.id), d.message()),
        );
    }

    // 4. Payload.
    let (id, command) = match raw.into_command() {
        Ok(c) => c,
        Err(r) => return reject(ctx.zone.as_str(), &ctx.origin, Some(type_name), r),
    };

    // 5. Payload-dependent authorization.
    if let Err(d) = grants::authorize_command(&ctx, &command) {
        return reject(
            ctx.zone.as_str(),
            &ctx.origin,
            Some(type_name),
            unauthorized(Some(id), d.message()),
        );
    }

    // 6. Dispatch.
    match handler.handle(&ctx, command) {
        Ok(result) => Response::ok(id, result),
        Err(error) => Response::err(id, error),
    }
}
