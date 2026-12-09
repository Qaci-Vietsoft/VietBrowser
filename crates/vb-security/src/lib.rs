//! Trust zones, caller context, grant matrix, URL/scheme policy and forbidden engine configuration
//! (design D5).
//!
//! - [`zone`]: the trust zones and the [`CallerContext`] the core derives for every message.
//! - [`views`]: the registry that maps the view that delivered a message to its caller context.
//!   The context is derived from the delivering view, never from payload fields.
//! - [`grants`]: the grant matrix: which zone or internal page may call which command.
//! - [`events`]: security events for the local security log; they carry no payload by design.
//! - [`forbidden`]: per-engine forbidden configuration, the build-time scan and the startup scrub list.
//! - [`url_policy`]: which URLs web content may load, open internally, hand to other apps, or never touch.
#![forbid(unsafe_code)]

pub mod events;
pub mod forbidden;
pub mod grants;
pub mod url_policy;
pub mod views;
pub mod zone;

pub use zone::{CallerContext, Grantee, Zone};
