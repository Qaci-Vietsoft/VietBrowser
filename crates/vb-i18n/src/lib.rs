//! Fluent localization catalogs shared by Rust and the UI (design D10).
//!
//! The catalogs live in `locales/<lang>/*.ftl` at the workspace root, one directory per
//! [`Lang`], grouped by area (`browser.ftl` for the chrome, `pages.ftl` for internal pages,
//! `errors.ftl` for error and warning pages, prompts, permission names and notices). Message
//! ids are kebab-case; attributes name what they fill (`.aria-label`, `.placeholder`,
//! `.description`).
//!
//! - Rust formats messages with [`Catalog`]; the catalogs are compiled into the crate.
//! - The UI bundles the same files (`ui/src/lib/i18n`, Vite `?raw` imports) and formats them
//!   with `@fluent/bundle`.
//! - Neither runtime inserts bidi isolation marks (both languages are left-to-right); text
//!   from web content that may be right-to-left is wrapped explicitly with [`isolate`].
//!
//! The localization check of `cargo xtask check` has two halves:
//!
//! - **Catalog parity**: the `i18n-check` binary of this crate ([`check`]): syntax, the same
//!   files, messages, attributes and variables in every language, and resolvable references.
//! - **Raw literals**: user-visible text in UI sources must come from the catalogs. This is
//!   the `vb/no-raw-literals` ESLint rule (`ui/eslint/`), which runs in the UI lint step,
//!   because it needs the Svelte parser.
//!
//! The first-run language decision is [`initial_language`], fed by the platform's preferred
//! language list (on Linux, [`linux_preferred_languages`]).
#![forbid(unsafe_code)]

mod catalog;
pub mod check;
mod fold;
mod lang;
mod os_language;

pub use catalog::{Catalog, CatalogError, isolate};
pub use fluent_bundle::{FluentArgs, FluentValue};
pub use fold::{fold, nfc};
pub use lang::Lang;
pub use os_language::{initial_language, linux_preferred_languages};
