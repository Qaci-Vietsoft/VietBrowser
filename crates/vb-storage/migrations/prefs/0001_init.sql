-- Preferences schema v1 (design D8). Values are JSON text; the key schema (type, default,
-- validator) is declared in Rust by the core, and keys it does not know are kept as stored.
CREATE TABLE prefs (
  key TEXT PRIMARY KEY,
  value_json TEXT NOT NULL,
  updated_ms INTEGER
);
