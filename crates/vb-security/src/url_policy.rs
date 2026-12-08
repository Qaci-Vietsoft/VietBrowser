//! URL and scheme policy (task 2.4; navigation, trust-boundaries, omnibox).
//!
//! Decides, for a navigation of a web content tab, whether the URL may load in the content
//! environment, opens an internal page in the privileged environment, is handed to an external
//! application (after the browser-owned prompt), or is blocked.
//!
//! Top-level web content may load only `http`, `https`, `data` URLs whose media type is an image
//! (except SVG, which can carry script) or plain text, `about:blank`, and local files opened
//! explicitly by the user (navigation/navigate-to-url). The internal scheme is reachable only from
//! browser-owned UI (trust-boundaries/internal-pages-are-scoped). Script URLs, the application's
//! own IPC and asset origins, and schemes on [`EXTERNAL_BLOCKLIST`] are never loaded or launched.

use url::Url;
use vb_protocol::InternalPage;

/// The application's internal scheme.
pub const INTERNAL_SCHEME: &str = "vietbrowser";

/// Who started a navigation.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Initiator {
    /// The user, through browser-owned UI: the omnibox, the history page, a launch argument.
    User,
    /// A web page (link, script, redirect, form).
    WebContent,
}

/// Which frame is navigating.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Frame {
    /// The tab's main frame, or a new window (popup).
    TopLevel,
    /// An iframe.
    Subframe,
}

/// Why a URL was blocked.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum BlockReason {
    /// Not a valid absolute URL.
    Malformed,
    /// `javascript:` or `vbscript:`.
    ScriptUrl,
    /// A top-level `data:` URL whose media type is not an image or plain text.
    DataUrlNotAllowed,
    /// An `about:` URL other than `about:blank` (and `about:srcdoc` in subframes).
    AboutNotAllowed,
    /// The internal scheme requested by web content, or an unknown internal page.
    InternalFromContent,
    /// An unknown internal page.
    UnknownInternalPage,
    /// A `file:` URL requested by web content.
    FileFromWeb,
    /// The application's own IPC or asset scheme or origin.
    AppInternal,
    /// A scheme on the external blocklist.
    BlockedScheme,
}

impl BlockReason {
    /// Fixed reason string for security logs.
    pub fn as_str(self) -> &'static str {
        match self {
            BlockReason::Malformed => "malformed",
            BlockReason::ScriptUrl => "script_url",
            BlockReason::DataUrlNotAllowed => "data_url",
            BlockReason::AboutNotAllowed => "about_url",
            BlockReason::InternalFromContent => "internal_from_content",
            BlockReason::UnknownInternalPage => "unknown_internal_page",
            BlockReason::FileFromWeb => "file_from_web",
            BlockReason::AppInternal => "app_internal",
            BlockReason::BlockedScheme => "blocked_scheme",
        }
    }
}

/// The policy's decision.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Decision {
    /// Load in the content environment.
    Allow,
    /// Open this internal page in the privileged environment.
    Internal(InternalPage),
    /// Offer to open an external application for this scheme (only with a user gesture, after the
    /// browser-owned prompt; navigation/external-protocol-handling).
    External {
        /// The lower-case scheme, for example `mailto`.
        scheme: String,
    },
    /// Do not load, launch or prompt.
    Block(BlockReason),
}

/// Schemes never launched or loaded, from any initiator. Includes Windows protocol handlers with a
/// history of abuse (`ms-msdt`, `search-ms`, Office URI schemes), legacy script-capable schemes,
/// browser-internal schemes of other engines, and this application's own schemes.
pub const EXTERNAL_BLOCKLIST: &[&str] = &[
    // Script and legacy content schemes
    "javascript",
    "vbscript",
    "livescript",
    "jar",
    "mk",
    "res",
    "its",
    "ms-its",
    "mhtml",
    "hcp",
    "view-source",
    "filesystem",
    "blob",
    "data",
    "about",
    "file",
    "ws",
    "wss",
    // Windows protocol handlers abused for code execution or spoofing
    "ms-msdt",
    "search-ms",
    "search",
    "ms-officecmd",
    "ms-word",
    "ms-excel",
    "ms-powerpoint",
    "ms-visio",
    "ms-access",
    "ms-project",
    "ms-publisher",
    "ms-spd",
    "ms-infopath",
    "ms-cxh",
    "ms-cxh-full",
    "ms-appinstaller",
    "ms-settings",
    "ms-search",
    "ms-windows-store",
    "shell",
    "shell-tutorial",
    "ms-gamingoverlay",
    "microsoft-edge",
    "microsoft-edge-holographic",
    // Other browsers' internal schemes
    "chrome",
    "chrome-extension",
    "chrome-untrusted",
    "edge",
    "devtools",
    "moz-extension",
    "resource",
    "intent",
    "android-app",
    // This application's own schemes
    INTERNAL_SCHEME,
    "ipc",
    "tauri",
    "asset",
];

/// Hosts of the application's own IPC and asset origins (Tauri on Windows serves them over
/// `http(s)://<name>.localhost`); never loaded in a content view.
pub const APP_INTERNAL_HOSTS: &[&str] = &["ipc.localhost", "tauri.localhost", "asset.localhost"];

fn is_valid_scheme(s: &str) -> bool {
    let mut chars = s.chars();
    matches!(chars.next(), Some(c) if c.is_ascii_alphabetic())
        && chars.all(|c| c.is_ascii_alphanumeric() || matches!(c, '+' | '-' | '.'))
}

/// The media type of a `data:` URL, lower-cased, without parameters ("text/plain" by default).
fn data_media_type(url: &Url) -> String {
    let path = url.path();
    let header = path.split_once(',').map_or(path, |(h, _)| h);
    let mime = header
        .split(';')
        .next()
        .unwrap_or("")
        .trim()
        .to_ascii_lowercase();
    if mime.is_empty() {
        "text/plain".into()
    } else {
        mime
    }
}

fn data_allowed_top_level(url: &Url) -> bool {
    let mime = data_media_type(url);
    mime == "text/plain" || (mime.starts_with("image/") && mime != "image/svg+xml")
}

/// The internal page a `vietbrowser:` URL names.
pub fn internal_page(url: &Url) -> Option<InternalPage> {
    if url.scheme() != INTERNAL_SCHEME {
        return None;
    }
    let host = url
        .host_str()
        .unwrap_or_else(|| url.path().trim_matches('/'));
    InternalPage::ALL
        .into_iter()
        .find(|p| p.host().eq_ignore_ascii_case(host))
}

/// The internal-scheme URL of a page, for example `vietbrowser://settings/`.
pub fn internal_url(page: InternalPage) -> String {
    format!("{INTERNAL_SCHEME}://{}/", page.host())
}

/// Decides a navigation to `input` (an absolute URL string).
pub fn decide(input: &str, initiator: Initiator, frame: Frame) -> Decision {
    let Ok(url) = Url::parse(input.trim()) else {
        return Decision::Block(BlockReason::Malformed);
    };
    decide_url(&url, initiator, frame)
}

/// Decides a navigation to an already-parsed URL.
pub fn decide_url(url: &Url, initiator: Initiator, frame: Frame) -> Decision {
    let scheme = url.scheme(); // `url` lower-cases schemes
    match scheme {
        "javascript" | "vbscript" | "livescript" => Decision::Block(BlockReason::ScriptUrl),
        "http" | "https" => {
            let host = url
                .host_str()
                .unwrap_or("")
                .trim_end_matches('.')
                .to_ascii_lowercase();
            if APP_INTERNAL_HOSTS.contains(&host.as_str()) {
                Decision::Block(BlockReason::AppInternal)
            } else {
                Decision::Allow
            }
        }
        "data" => match frame {
            Frame::Subframe => Decision::Allow,
            Frame::TopLevel if data_allowed_top_level(url) => Decision::Allow,
            Frame::TopLevel => Decision::Block(BlockReason::DataUrlNotAllowed),
        },
        "about" => {
            let what = url.path().to_ascii_lowercase();
            match (what.as_str(), frame) {
                ("blank", _) => Decision::Allow,
                ("srcdoc", Frame::Subframe) => Decision::Allow,
                _ => Decision::Block(BlockReason::AboutNotAllowed),
            }
        }
        "blob" => match frame {
            // Same-origin blob documents in iframes are part of the web platform; top-level
            // navigation is limited to the schemes the navigation spec lists.
            Frame::Subframe => Decision::Allow,
            Frame::TopLevel => Decision::Block(BlockReason::BlockedScheme),
        },
        "file" => match initiator {
            Initiator::User => Decision::Allow,
            Initiator::WebContent => Decision::Block(BlockReason::FileFromWeb),
        },
        INTERNAL_SCHEME => match initiator {
            Initiator::WebContent => Decision::Block(BlockReason::InternalFromContent),
            Initiator::User => match (frame, internal_page(url)) {
                (Frame::TopLevel, Some(p)) => Decision::Internal(p),
                (Frame::TopLevel, None) => Decision::Block(BlockReason::UnknownInternalPage),
                (Frame::Subframe, _) => Decision::Block(BlockReason::InternalFromContent),
            },
        },
        "ipc" | "tauri" | "asset" => Decision::Block(BlockReason::AppInternal),
        s if EXTERNAL_BLOCKLIST.contains(&s) => Decision::Block(BlockReason::BlockedScheme),
        s if is_valid_scheme(s) => Decision::External {
            scheme: s.to_owned(),
        },
        _ => Decision::Block(BlockReason::Malformed),
    }
}

/// Redacts a URL for logs: scheme and host only (`https://example.com`), `scheme:` for URLs
/// without a host, and `invalid` for unparsable input (browser-shell/diagnostics-without-personal-data).
pub fn redact(input: &str) -> String {
    match Url::parse(input.trim()) {
        Ok(u) => match u.host_str() {
            Some(h) => format!("{}://{}", u.scheme(), h),
            None => format!("{}:", u.scheme()),
        },
        Err(_) => "invalid".into(),
    }
}
