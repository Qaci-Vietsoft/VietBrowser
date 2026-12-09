//! Serde helpers shared by the protocol types.

use serde::{Deserialize, Deserializer};

/// Deserializes an optional, nullable field so that a missing field is `None`, an explicit
/// `null` is `Some(None)`, and a value is `Some(Some(v))`. Used for partial updates where `null`
/// clears a value (for example `tab.updated { faviconUrl: null }`).
pub fn double_option<'de, T, D>(de: D) -> Result<Option<Option<T>>, D::Error>
where
    T: Deserialize<'de>,
    D: Deserializer<'de>,
{
    Deserialize::deserialize(de).map(Some)
}

/// Deserializes a present field as `Some`, including an explicit `null` (`Some(Value::Null)`);
/// a missing field stays `None` through `#[serde(default)]`.
pub fn present<'de, T, D>(de: D) -> Result<Option<T>, D::Error>
where
    T: Deserialize<'de>,
    D: Deserializer<'de>,
{
    T::deserialize(de).map(Some)
}
