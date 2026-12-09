//! Local diagnostics log, security event log and timing markers (tasks 2.7, 2.19;
//! browser-shell/diagnostics-without-personal-data, browser-shell/performance-instrumentation,
//! trust-boundaries/security-event-logging).
//!
//! - The log is a set of local files `diagnostics-0.log` (current) to `diagnostics-4.log`
//!   (oldest), rotated when the current file would exceed 5 MB, so at most 5 x 5 MB is kept.
//! - Entries are built from [`Field`] values, which can hold only static text, numbers, redacted
//!   URLs (scheme and host) or identifiers. There is no way to put a full URL, page text, form data
//!   or credentials into an entry.
//! - [`SecurityEvent`]s are written through the same log ([`SecuritySink`]); they carry no payload.
//! - Timing markers use a monotonic clock and go to this log and to an in-memory list that
//!   automated tests read. This module has no network code: markers are never transmitted.

use std::fs::{File, OpenOptions};
use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::{Instant, SystemTime, UNIX_EPOCH};
use vb_security::events::{SecurityEvent, SecuritySink};

/// Default maximum size of one log file.
pub const MAX_FILE_BYTES: u64 = 5 * 1024 * 1024;
/// Default number of files kept (current + rotated).
pub const MAX_FILES: usize = 5;

/// A URL reduced to scheme and host. The only way to log a URL.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RedactedUrl(String);

impl RedactedUrl {
    /// Redacts `url` to `scheme://host` (or `scheme:` / `invalid`).
    pub fn new(url: &str) -> Self {
        Self(vb_security::url_policy::redact(url))
    }

    /// The redacted text.
    pub fn as_str(&self) -> &str {
        &self.0
    }
}

/// A value in a log entry.
#[derive(Debug, Clone, PartialEq)]
pub enum Field {
    /// Fixed text chosen by the code (never data from pages or users).
    Static(&'static str),
    /// An integer.
    Int(i64),
    /// A number.
    Float(f64),
    /// A redacted URL.
    Url(RedactedUrl),
}

impl std::fmt::Display for Field {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Field::Static(s) => write!(f, "{s}"),
            Field::Int(i) => write!(f, "{i}"),
            Field::Float(x) => write!(f, "{x:.3}"),
            Field::Url(u) => write!(f, "{:?}", u.as_str()),
        }
    }
}

struct Writer {
    dir: PathBuf,
    max_bytes: u64,
    max_files: usize,
    file: Option<File>,
    size: u64,
}

impl Writer {
    fn path(&self, i: usize) -> PathBuf {
        self.dir.join(format!("diagnostics-{i}.log"))
    }

    fn open_current(&mut self) -> std::io::Result<()> {
        let path = self.path(0);
        let file = OpenOptions::new().create(true).append(true).open(&path)?;
        self.size = file.metadata()?.len();
        self.file = Some(file);
        Ok(())
    }

    fn rotate(&mut self) -> std::io::Result<()> {
        self.file = None;
        let _ = std::fs::remove_file(self.path(self.max_files - 1));
        for i in (0..self.max_files - 1).rev() {
            let from = self.path(i);
            if from.exists() {
                std::fs::rename(&from, self.path(i + 1))?;
            }
        }
        self.open_current()
    }

    fn write_line(&mut self, line: &str) -> std::io::Result<()> {
        let len = line.len() as u64 + 1;
        if self.file.is_none() {
            self.open_current()?;
        }
        if self.size > 0 && self.size + len > self.max_bytes {
            self.rotate()?;
        }
        if let Some(f) = self.file.as_mut() {
            f.write_all(line.as_bytes())?;
            f.write_all(b"\n")?;
            self.size += len;
        }
        Ok(())
    }
}

/// The diagnostics log.
pub struct DiagnosticsLog {
    writer: Mutex<Writer>,
}

impl std::fmt::Debug for DiagnosticsLog {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("DiagnosticsLog").finish_non_exhaustive()
    }
}

fn unix_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

impl DiagnosticsLog {
    /// Opens (creating) the log in `dir` with the default 5 x 5 MB rotation.
    pub fn open(dir: &Path) -> std::io::Result<Self> {
        Self::with_limits(dir, MAX_FILE_BYTES, MAX_FILES)
    }

    /// Opens the log with explicit limits (tests).
    pub fn with_limits(dir: &Path, max_bytes: u64, max_files: usize) -> std::io::Result<Self> {
        std::fs::create_dir_all(dir)?;
        let mut w = Writer {
            dir: dir.to_owned(),
            max_bytes,
            max_files: max_files.max(1),
            file: None,
            size: 0,
        };
        w.open_current()?;
        Ok(Self {
            writer: Mutex::new(w),
        })
    }

    /// Writes one entry: `ts=<unix ms> <category> <key>=<value> ...`.
    pub fn log(&self, category: &'static str, fields: &[(&'static str, Field)]) {
        let mut line = format!("ts={} {category}", unix_ms());
        for (k, v) in fields {
            line.push_str(&format!(" {k}={v}"));
        }
        self.write_raw(&line);
    }

    fn write_raw(&self, line: &str) {
        if let Ok(mut w) = self.writer.lock() {
            // A failing diagnostics write must never take the browser down.
            let _ = w.write_line(line);
        }
    }

    /// Paths of the existing log files, current first.
    pub fn files(&self) -> Vec<PathBuf> {
        let Ok(w) = self.writer.lock() else {
            return Vec::new();
        };
        (0..w.max_files)
            .map(|i| w.path(i))
            .filter(|p| p.exists())
            .collect()
    }
}

impl SecuritySink for DiagnosticsLog {
    fn record(&self, event: SecurityEvent) {
        self.write_raw(&format!("ts={} {}", unix_ms(), event.to_log_line()));
    }
}

/// Start-up and per-navigation timing markers (browser-shell/performance-instrumentation).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Marker {
    /// The process started.
    ProcessStart,
    /// The first browser window was shown.
    WindowShown,
    /// The omnibox accepts input.
    OmniboxReady,
    /// A tab was created.
    TabCreated,
    /// The first content paint of a navigation.
    FirstContentPaint,
}

impl Marker {
    /// Name used in the log.
    pub fn name(self) -> &'static str {
        match self {
            Marker::ProcessStart => "process_start",
            Marker::WindowShown => "window_shown",
            Marker::OmniboxReady => "omnibox_ready",
            Marker::TabCreated => "tab_created",
            Marker::FirstContentPaint => "first_content_paint",
        }
    }
}

/// A recorded marker: milliseconds since process start on a monotonic clock.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct MarkerRecord {
    /// The marker.
    pub marker: Marker,
    /// Monotonic milliseconds since [`Markers::new`] (process start).
    pub t_ms: f64,
    /// The tab, for per-tab markers.
    pub tab: Option<u32>,
}

/// The marker recorder. Create it as early as possible in `main`.
#[derive(Debug)]
pub struct Markers {
    origin: Instant,
    records: Mutex<Vec<MarkerRecord>>,
}

impl Default for Markers {
    fn default() -> Self {
        Self::new()
    }
}

impl Markers {
    /// Starts the monotonic clock and records [`Marker::ProcessStart`] at 0.
    pub fn new() -> Self {
        let m = Self {
            origin: Instant::now(),
            records: Mutex::new(Vec::new()),
        };
        m.push(MarkerRecord {
            marker: Marker::ProcessStart,
            t_ms: 0.0,
            tab: None,
        });
        m
    }

    fn push(&self, r: MarkerRecord) {
        if let Ok(mut v) = self.records.lock() {
            v.push(r);
        }
    }

    /// Records a marker now, and writes it to `log` when given.
    pub fn mark(
        &self,
        marker: Marker,
        tab: Option<u32>,
        log: Option<&DiagnosticsLog>,
    ) -> MarkerRecord {
        let r = MarkerRecord {
            marker,
            t_ms: self.origin.elapsed().as_secs_f64() * 1000.0,
            tab,
        };
        self.push(r);
        if let Some(log) = log {
            let mut fields = vec![
                ("name", Field::Static(marker.name())),
                ("t_ms", Field::Float(r.t_ms)),
            ];
            if let Some(t) = tab {
                fields.push(("tab", Field::Int(i64::from(t))));
            }
            log.log("marker", &fields);
        }
        r
    }

    /// Every marker recorded so far, in order (for automated tests).
    pub fn records(&self) -> Vec<MarkerRecord> {
        self.records.lock().map(|v| v.clone()).unwrap_or_default()
    }
}
