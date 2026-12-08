//! Preferences store (`prefs.sqlite`, design D8): JSON values by key. The key schema (type,
//! default, validator) is the core's; this store keeps whatever it is given, including keys the
//! current build does not know.

use crate::actor::{Client, Reply, Request};
use crate::error::{Result, StorageError};
use rusqlite::{Connection, OptionalExtension, params};
use serde_json::Value;
use std::collections::BTreeMap;

/// The preferences database.
#[derive(Debug)]
pub(crate) struct PrefsDb {
    conn: Connection,
}

/// Parses a stored value. A value that is not valid JSON (edited by hand, for example) reads as
/// absent, so the setting's default applies; the row is left as is until overwritten.
fn parse(raw: &str) -> Option<Value> {
    serde_json::from_str(raw).ok()
}

impl PrefsDb {
    /// Wraps a connection opened and migrated by [`crate::open::open_store`].
    pub(crate) fn new(conn: Connection) -> Self {
        PrefsDb { conn }
    }

    fn get(&self, key: &str) -> Result<Option<Value>> {
        let raw: Option<String> = self
            .conn
            .query_row("SELECT value_json FROM prefs WHERE key = ?1", [key], |r| {
                r.get(0)
            })
            .optional()?;
        Ok(raw.as_deref().and_then(parse))
    }

    fn set(&mut self, key: &str, value: &Value, now_ms: i64) -> Result<()> {
        if key.is_empty() {
            return Err(StorageError::InvalidInput("empty preference key".into()));
        }
        self.conn.execute(
            "INSERT INTO prefs (key, value_json, updated_ms) VALUES (?1, ?2, ?3) \
             ON CONFLICT (key) DO UPDATE \
             SET value_json = excluded.value_json, updated_ms = excluded.updated_ms",
            params![key, value.to_string(), now_ms],
        )?;
        Ok(())
    }

    fn all(&self) -> Result<BTreeMap<String, Value>> {
        let mut stmt = self.conn.prepare("SELECT key, value_json FROM prefs")?;
        let mut rows = stmt.query([])?;
        let mut out = BTreeMap::new();
        while let Some(row) = rows.next()? {
            let raw: String = row.get(1)?;
            if let Some(value) = parse(&raw) {
                out.insert(row.get(0)?, value);
            }
        }
        Ok(out)
    }

    fn remove(&mut self, key: &str) -> Result<bool> {
        Ok(self
            .conn
            .execute("DELETE FROM prefs WHERE key = ?1", [key])?
            > 0)
    }

    /// Closes the connection, reporting any error.
    pub(crate) fn close(self) -> Result<()> {
        self.conn.close().map_err(|(_, e)| e.into())
    }
}

/// A request to the preferences database, answered on its reply channel.
#[derive(Debug)]
pub(crate) enum PrefsRequest {
    Get {
        key: String,
        reply: Reply<Option<Value>>,
    },
    Set {
        key: String,
        value: Value,
        now_ms: i64,
        reply: Reply<()>,
    },
    All {
        reply: Reply<BTreeMap<String, Value>>,
    },
    Remove {
        key: String,
        reply: Reply<bool>,
    },
}

/// Serves one request on the actor thread. A requester that stopped waiting is ignored.
pub(crate) fn dispatch(db: &mut PrefsDb, request: PrefsRequest) {
    match request {
        PrefsRequest::Get { key, reply } => drop(reply.send(db.get(&key))),
        PrefsRequest::Set {
            key,
            value,
            now_ms,
            reply,
        } => drop(reply.send(db.set(&key, &value, now_ms))),
        PrefsRequest::All { reply } => drop(reply.send(db.all())),
        PrefsRequest::Remove { key, reply } => drop(reply.send(db.remove(&key))),
    }
}

/// Access to stored preferences, served by the IO actor thread. Cheap to clone; every method
/// blocks until the actor has answered.
#[derive(Debug, Clone)]
pub struct PrefsHandle {
    client: Client,
}

impl PrefsHandle {
    pub(crate) fn new(client: Client) -> Self {
        PrefsHandle { client }
    }

    /// The stored value of `key`, or `None` when unset (or not valid JSON).
    pub fn get(&self, key: &str) -> Result<Option<Value>> {
        self.client.call(|reply| {
            Request::Prefs(PrefsRequest::Get {
                key: key.to_owned(),
                reply,
            })
        })
    }

    /// Stores `value` under `key` (written immediately), recording `now_ms` as its update time.
    pub fn set(&self, key: &str, value: Value, now_ms: i64) -> Result<()> {
        self.client.call(|reply| {
            Request::Prefs(PrefsRequest::Set {
                key: key.to_owned(),
                value,
                now_ms,
                reply,
            })
        })
    }

    /// Every stored key and value, unknown keys included.
    pub fn all(&self) -> Result<BTreeMap<String, Value>> {
        self.client
            .call(|reply| Request::Prefs(PrefsRequest::All { reply }))
    }

    /// Removes `key` (back to its default). Returns whether it was stored.
    pub fn remove(&self, key: &str) -> Result<bool> {
        self.client.call(|reply| {
            Request::Prefs(PrefsRequest::Remove {
                key: key.to_owned(),
                reply,
            })
        })
    }

    /// Returns once every request sent before it has been applied.
    pub fn flush(&self) -> Result<()> {
        self.client.flush()
    }

    /// Stops the IO actor (preferences and history); see [`crate::HistoryHandle::shutdown`].
    pub fn shutdown(&self) -> Result<()> {
        self.client.shutdown()
    }
}
