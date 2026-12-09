//! Test-only command channel (the "e2e harness" of design D15 L11): a Unix socket on the native
//! side. Content pages cannot reach it; each request is executed on the GTK main thread.
//!
//! Protocol: one JSON object per line, `{"id": n, "cmd": "...", ...}`; one JSON reply per line,
//! `{"id": n, "ok": bool, "result"|"error": ...}`.

use serde_json::{json, Value};
use std::io::{BufRead, BufReader, Write};
use std::os::unix::net::{UnixListener, UnixStream};
use std::sync::mpsc;
use std::time::Duration;

pub type Reply = Box<dyn FnOnce(Result<Value, String>) + 'static>;

pub fn start(path: String) {
    let _ = std::fs::remove_file(&path);
    let listener = match UnixListener::bind(&path) {
        Ok(l) => l,
        Err(e) => {
            crate::log::ev("control", json!({"error": format!("bind {path}: {e}")}));
            return;
        }
    };
    crate::log::ev("control", json!({"listening": path}));
    std::thread::spawn(move || {
        for stream in listener.incoming().flatten() {
            std::thread::spawn(move || handle(stream));
        }
    });
}

fn handle(stream: UnixStream) {
    let mut writer = match stream.try_clone() {
        Ok(w) => w,
        Err(_) => return,
    };
    let reader = BufReader::new(stream);
    for line in reader.lines() {
        let Ok(line) = line else { break };
        if line.trim().is_empty() {
            continue;
        }
        let req: Value = match serde_json::from_str(&line) {
            Ok(v) => v,
            Err(e) => {
                let _ = writeln!(writer, "{}", json!({"ok": false, "error": format!("bad json: {e}")}));
                continue;
            }
        };
        let id = req.get("id").cloned().unwrap_or(Value::Null);
        let timeout = req.get("timeout_ms").and_then(Value::as_u64).unwrap_or(60_000);
        let (tx, rx) = mpsc::channel::<Result<Value, String>>();
        glib::MainContext::default().invoke(move || {
            let tx2 = tx.clone();
            let reply: Reply = Box::new(move |r| {
                let _ = tx2.send(r);
            });
            crate::host::dispatch(req, reply);
        });
        let resp = match rx.recv_timeout(Duration::from_millis(timeout)) {
            Ok(Ok(v)) => json!({"id": id, "ok": true, "result": v}),
            Ok(Err(e)) => json!({"id": id, "ok": false, "error": e}),
            Err(_) => json!({"id": id, "ok": false, "error": "timeout"}),
        };
        if writeln!(writer, "{resp}").is_err() {
            break;
        }
    }
}
