//! JSON-lines event log with a ring buffer the control channel can query.
//!
//! Spike only: it logs test URLs freely. The product's diagnostics log is redacted (design D14).

use serde_json::{json, Value};
use std::collections::VecDeque;
use std::fs::File;
use std::io::Write;
use std::sync::{Mutex, OnceLock};
use std::time::{Instant, SystemTime, UNIX_EPOCH};

struct Sink {
    file: Option<File>,
    ring: VecDeque<Value>,
    seq: u64,
}

static START: OnceLock<Instant> = OnceLock::new();
static SINK: OnceLock<Mutex<Sink>> = OnceLock::new();

pub fn init() {
    START.get_or_init(Instant::now);
    let file = std::env::var("SPIKE_LOG").ok().and_then(|p| File::create(p).ok());
    let _ = SINK.set(Mutex::new(Sink { file, ring: VecDeque::new(), seq: 0 }));
}

/// Milliseconds since process start (monotonic).
pub fn t_ms() -> f64 {
    START.get_or_init(Instant::now).elapsed().as_secs_f64() * 1000.0
}

pub fn epoch_ms() -> f64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs_f64() * 1000.0).unwrap_or(0.0)
}

/// Record one event.
pub fn ev(kind: &str, data: Value) {
    let Some(sink) = SINK.get() else { return };
    let mut s = sink.lock().unwrap();
    s.seq += 1;
    let mut obj = json!({ "seq": s.seq, "t_ms": (t_ms() * 1000.0).round() / 1000.0, "epoch_ms": epoch_ms(), "ev": kind });
    if let (Value::Object(o), Value::Object(d)) = (&mut obj, data) {
        for (k, v) in d {
            o.insert(k, v);
        }
    }
    let line = obj.to_string();
    match s.file.as_mut() {
        Some(f) => {
            let _ = writeln!(f, "{line}");
            let _ = f.flush();
        }
        None => eprintln!("{line}"),
    }
    s.ring.push_back(obj);
    if s.ring.len() > 20000 {
        s.ring.pop_front();
    }
}

/// Events with `seq > since`.
pub fn since(since: u64) -> Vec<Value> {
    let Some(sink) = SINK.get() else { return vec![] };
    let s = sink.lock().unwrap();
    s.ring.iter().filter(|e| e["seq"].as_u64().unwrap_or(0) > since).cloned().collect()
}

pub fn last_seq() -> u64 {
    SINK.get().map(|s| s.lock().unwrap().seq).unwrap_or(0)
}
