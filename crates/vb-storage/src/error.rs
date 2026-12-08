//! The storage error type.

use crate::open::ResetReason;
use std::fmt;

/// An error from a storage operation.
#[derive(Debug)]
#[non_exhaustive]
pub enum StorageError {
    /// SQLite reported an error.
    Sqlite(rusqlite::Error),
    /// A file operation (creating the profile directory, moving a damaged file aside) failed.
    Io(std::io::Error),
    /// The request was rejected before reaching the database (for example a malformed host).
    InvalidInput(String),
    /// A database was unusable and so was the new empty one created in its place.
    Unusable(ResetReason),
    /// The IO actor has shut down (or stopped unexpectedly); no further requests are served.
    Closed,
}

impl fmt::Display for StorageError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            StorageError::Sqlite(e) => write!(f, "database error: {e}"),
            StorageError::Io(e) => write!(f, "file error: {e}"),
            StorageError::InvalidInput(m) => write!(f, "invalid input: {m}"),
            StorageError::Unusable(r) => write!(f, "new database is unusable: {r}"),
            StorageError::Closed => f.write_str("storage is closed"),
        }
    }
}

impl std::error::Error for StorageError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            StorageError::Sqlite(e) => Some(e),
            StorageError::Io(e) => Some(e),
            StorageError::InvalidInput(_) | StorageError::Unusable(_) | StorageError::Closed => {
                None
            }
        }
    }
}

impl From<rusqlite::Error> for StorageError {
    fn from(e: rusqlite::Error) -> Self {
        StorageError::Sqlite(e)
    }
}

impl From<std::io::Error> for StorageError {
    fn from(e: std::io::Error) -> Self {
        StorageError::Io(e)
    }
}

/// Result alias for storage operations.
pub type Result<T, E = StorageError> = std::result::Result<T, E>;
