-- History schema v1 (design D8). Runs inside the migration transaction; the runner sets
-- user_version. The connection PRAGMAs (journal_mode=WAL, secure_delete=ON, foreign_keys=ON)
-- are applied by the opener on every connection, because journal_mode cannot change inside a
-- transaction and the other two are per-connection settings.

CREATE TABLE urls (
  id INTEGER PRIMARY KEY,
  url TEXT NOT NULL UNIQUE,
  title TEXT NOT NULL DEFAULT '',
  visit_count INTEGER NOT NULL DEFAULT 0,
  typed_count INTEGER NOT NULL DEFAULT 0,
  last_visit_ms INTEGER NOT NULL
);

-- transition: 0 typed, 1 link, 2 reload, 3 form, 4 redirect, 5 other (see Transition::code).
CREATE TABLE visits (
  id INTEGER PRIMARY KEY,
  url_id INTEGER NOT NULL REFERENCES urls(id) ON DELETE CASCADE,
  visit_ms INTEGER NOT NULL,
  transition INTEGER NOT NULL
);

CREATE INDEX visits_time ON visits(visit_ms);

-- Index on the foreign key: deleting a URL, the cascade, and recounting a URL's visits would
-- otherwise scan every visit.
CREATE INDEX visits_url ON visits(url_id);

-- Folded (vb_i18n::fold) title and URL; rowid = urls.id, written in the same transaction as urls.
CREATE VIRTUAL TABLE urls_fts USING fts5(title_f, url_f, tokenize='unicode61 remove_diacritics 0');

-- Remove deleted rows' entries from the full-text index immediately instead of leaving them in
-- older index segments until the next merge (FTS5 'secure-delete', SQLite 3.44+).
INSERT INTO urls_fts(urls_fts, rank) VALUES ('secure-delete', 1);
