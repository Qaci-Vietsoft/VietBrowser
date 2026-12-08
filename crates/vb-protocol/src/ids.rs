//! Session-scoped identifiers. All are positive; `0` is never a valid id.

use serde::{Deserialize, Serialize};
use std::fmt;
use ts_rs::TS;

macro_rules! id_type {
    ($(#[$m:meta])* $name:ident($inner:ty)) => {
        $(#[$m])*
        #[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize, TS)]
        #[serde(transparent)]
        pub struct $name(pub $inner);

        impl $name {
            /// The raw value.
            pub fn get(self) -> $inner {
                self.0
            }
            /// Whether the id is in the valid range (positive).
            pub fn is_valid(self) -> bool {
                self.0 > 0
            }
        }

        impl fmt::Display for $name {
            fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
                write!(f, "{}", self.0)
            }
        }
    };
}

id_type!(
    /// A browser window, unique for the session.
    WindowId(u32)
);
id_type!(
    /// A tab, unique for the session across all windows.
    TabId(u32)
);
id_type!(
    /// A pending browser-owned script dialog (alert, confirm, prompt, before-unload).
    DialogId(u32)
);
id_type!(
    /// A pending interstitial (certificate error, HTTPS-first warning).
    InterstitialId(u32)
);
id_type!(
    /// A pending external-application prompt.
    PromptId(u32)
);
id_type!(
    /// A history visit (SQLite row id).
    VisitId(i64)
);
id_type!(
    /// An omnibox query issued by the UI; responses for older queries are ignored by the UI.
    QueryId(u32)
);
