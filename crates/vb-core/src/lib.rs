//! Browser state, reducers and the command router (design D6).
#![forbid(unsafe_code)]

pub mod browser;
pub mod clock;
pub mod diagnostics;
mod model;
pub mod recovery;
pub mod router;
pub mod security;
pub mod settings;
pub mod suggest;
pub mod visits;

pub use browser::{Browser, Output, ShellRequest, StartupNotices};
pub use clock::{Clock, ManualClock, SystemClock};
