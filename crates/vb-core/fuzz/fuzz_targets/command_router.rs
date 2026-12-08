//! Fuzz target for the command router (task 2.5, AC4): `cargo xtask fuzz` runs it for at least
//! 1,000,000 iterations.
//!
//! Properties checked for every input, from every kind of caller:
//! - the router never panics and always answers with a well-formed v1 response;
//! - a rejected command (VALIDATION, UNAUTHORIZED, UNSUPPORTED_VERSION) never reaches the handler,
//!   so it changes no state;
//! - nothing from web content or an unregistered view ever reaches the handler;
//! - an accepted command re-serializes and parses back to the same command.
#![no_main]

use libfuzzer_sys::fuzz_target;
use serde_json::Value;
use vb_core::router::{route, CommandHandler, Input};
use vb_protocol::validate::parse_command;
use vb_protocol::{Command, CommandEnvelope, ErrorBody, ErrorCode, InternalPage, TabId, WindowId};
use vb_security::events::MemorySink;
use vb_security::views::{ViewKey, ViewRegistry, ViewRole};
use vb_security::CallerContext;

#[derive(Default)]
struct Recorder {
    handled: Vec<Command>,
}

impl CommandHandler for Recorder {
    fn handle(&mut self, _ctx: &CallerContext, command: Command) -> Result<Value, ErrorBody> {
        self.handled.push(command);
        Ok(Value::Null)
    }
}

fn registry() -> ViewRegistry {
    let w = WindowId(1);
    let mut reg = ViewRegistry::new();
    reg.register(ViewKey::Webview("chrome-1".into()), ViewRole::Chrome { window: w });
    reg.register(ViewKey::EngineView(1), ViewRole::Overlay { window: w });
    for (id, page) in [(2, InternalPage::Settings), (3, InternalPage::History), (4, InternalPage::NewTab)] {
        reg.register(ViewKey::EngineView(id), ViewRole::Internal { window: w, tab: TabId(id as u32), page: Some(page) });
    }
    reg.register(ViewKey::EngineView(5), ViewRole::Internal { window: w, tab: TabId(5), page: None });
    reg.register(ViewKey::EngineView(6), ViewRole::Content { window: w, tab: TabId(6), origin: "https://fuzz.example".into() });
    reg
}

const SOURCES: [(fn() -> ViewKey, bool); 8] = [
    (|| ViewKey::Webview("chrome-1".into()), true),
    (|| ViewKey::EngineView(1), true),
    (|| ViewKey::EngineView(2), true),
    (|| ViewKey::EngineView(3), true),
    (|| ViewKey::EngineView(4), true),
    (|| ViewKey::EngineView(5), false), // internal view with no page: no grants
    (|| ViewKey::EngineView(6), false), // web content: never
    (|| ViewKey::Webview("unregistered".into()), false),
];

fuzz_target!(|data: &[u8]| {
    let Ok(text) = std::str::from_utf8(data) else { return };
    let reg = registry();
    let parsed: Option<Value> = serde_json::from_str(text).ok();

    for (source, may_dispatch) in SOURCES {
        let sink = MemorySink::new();
        let mut core = Recorder::default();
        let key = source();
        let mut inputs = vec![Input::Text(text)];
        if let Some(v) = &parsed {
            inputs.push(Input::Value(v));
        }
        for input in inputs {
            let before = core.handled.len();
            let r = route(&reg, &sink, &mut core, &key, input);
            assert_eq!(r.v, 1);
            assert_ne!(r.ok, r.error.is_some(), "ok and error are exclusive");
            let dispatched = core.handled.len() - before;
            if let Some(e) = &r.error {
                if matches!(e.code, ErrorCode::Validation | ErrorCode::Unauthorized | ErrorCode::UnsupportedVersion) {
                    assert_eq!(dispatched, 0, "rejected command reached the handler");
                }
            }
            if !may_dispatch {
                assert_eq!(dispatched, 0, "command from a caller without grants reached the handler");
                assert!(!r.ok);
            }
            if r.ok {
                assert_eq!(dispatched, 1);
                let cmd = core.handled.last().unwrap().clone();
                let again = serde_json::to_string(&CommandEnvelope::new(r.id.clone(), cmd.clone())).unwrap();
                assert_eq!(parse_command(&again).unwrap().1, cmd, "round trip");
            }
        }
    }
});
