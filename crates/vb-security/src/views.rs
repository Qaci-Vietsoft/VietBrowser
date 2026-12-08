//! The view registry: derives a [`CallerContext`] from the view that delivered a message.
//!
//! The core registers every view it creates (the chrome webview by its Tauri label, overlays and
//! internal pages by their engine view id) and keeps internal pages' current page and content
//! views' committed origin up to date. A message's caller context comes only from this registry;
//! anything a message says about itself is ignored (`trust-boundaries/trust-zones`).

use crate::zone::{CallerContext, Zone};
use std::collections::HashMap;
use vb_protocol::{InternalPage, TabId, WindowId};

/// Identifies the view that delivered a message, as reported by the platform layer.
#[derive(Debug, Clone, PartialEq, Eq, Hash)]
pub enum ViewKey {
    /// A Tauri webview, by label (the chrome UI).
    Webview(String),
    /// An engine view created by the engine host (overlay, internal page, or content).
    EngineView(u64),
}

/// What a registered view is.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ViewRole {
    /// The chrome webview of a window.
    Chrome {
        /// The window.
        window: WindowId,
    },
    /// An overlay view of a window.
    Overlay {
        /// The window.
        window: WindowId,
    },
    /// A tab's view in the privileged environment, showing an internal page (or nothing yet).
    Internal {
        /// The window.
        window: WindowId,
        /// The tab.
        tab: TabId,
        /// The page currently committed, if any.
        page: Option<InternalPage>,
    },
    /// A tab's view in the content environment.
    Content {
        /// The window.
        window: WindowId,
        /// The tab.
        tab: TabId,
        /// Redacted origin (scheme and host) of the committed page, for logs.
        origin: String,
    },
}

/// Registry of live views.
#[derive(Debug, Default)]
pub struct ViewRegistry {
    views: HashMap<ViewKey, ViewRole>,
}

impl ViewRegistry {
    /// An empty registry.
    pub fn new() -> Self {
        Self::default()
    }

    /// Registers (or replaces) a view.
    pub fn register(&mut self, key: ViewKey, role: ViewRole) {
        self.views.insert(key, role);
    }

    /// Removes a view; later messages from it are rejected.
    pub fn unregister(&mut self, key: &ViewKey) -> Option<ViewRole> {
        self.views.remove(key)
    }

    /// The registered role of a view.
    pub fn role(&self, key: &ViewKey) -> Option<&ViewRole> {
        self.views.get(key)
    }

    /// Records the internal page committed in an internal view.
    pub fn set_internal_page(&mut self, key: &ViewKey, new_page: Option<InternalPage>) {
        if let Some(ViewRole::Internal { page, .. }) = self.views.get_mut(key) {
            *page = new_page;
        }
    }

    /// Records the redacted origin committed in a content view.
    pub fn set_content_origin(&mut self, key: &ViewKey, new_origin: impl Into<String>) {
        if let Some(ViewRole::Content { origin, .. }) = self.views.get_mut(key) {
            *origin = new_origin.into();
        }
    }

    /// The caller context for a message delivered by `key`; `None` for an unregistered view.
    pub fn context_for(&self, key: &ViewKey) -> Option<CallerContext> {
        Some(match self.views.get(key)? {
            ViewRole::Chrome { window } => CallerContext {
                zone: Zone::Chrome,
                window_id: Some(*window),
                tab_id: None,
                page: None,
                origin: "chrome".into(),
            },
            ViewRole::Overlay { window } => CallerContext {
                zone: Zone::Overlay,
                window_id: Some(*window),
                tab_id: None,
                page: None,
                origin: "overlay".into(),
            },
            ViewRole::Internal { window, tab, page } => CallerContext {
                zone: Zone::Internal,
                window_id: Some(*window),
                tab_id: Some(*tab),
                page: *page,
                origin: match page {
                    Some(p) => format!("vietbrowser://{}", p.host()),
                    None => "vietbrowser://".into(),
                },
            },
            ViewRole::Content {
                window,
                tab,
                origin,
            } => CallerContext {
                zone: Zone::Content,
                window_id: Some(*window),
                tab_id: Some(*tab),
                page: None,
                origin: origin.clone(),
            },
        })
    }
}
