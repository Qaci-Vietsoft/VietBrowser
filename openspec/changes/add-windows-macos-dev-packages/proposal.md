# Proposal

## Why

Windows and macOS are both required for the MVP, but every VietBrowser build so far is a Linux development build. In the change `establish-chromium-fork`, the Windows and macOS builds (tasks 7.1 and 7.2) are deferred until there are build machines (owner decision 0.4(a)), and signing (7.3) waits for signing identities (0.4(b)). Until then, nobody can try VietBrowser on the platforms its users have. Several risks can only be seen there:
- Vietnamese input with Unikey and EVKey;
- the first-run language on Windows and macOS;
- default-browser registration;
- the macOS app bundle's language list.

Getting unsigned development packages to a few testers early finds these problems months before a signed release. It also turns decision 0.4(a) into a concrete, costed choice.

## What Changes

- A packaging step that turns a verified Windows or macOS build into a package testers can install:
  - Windows: an installer (`mini_installer`), plus a zip of the application folder for machines where installing is not allowed;
  - macOS: a disk image holding the app, ad-hoc signed so that it runs on Apple Silicon.
- A development identity for these packages, separate from the release identity of `browser-identity/separate-application-identity`:
  - its own application name suffix, bundle identifier, AppUserModelID, install folder and user-data directory;
  - so a tester's development profile never mixes with a later release install.
- A manifest and SHA-256 checksums for each package: version, Chromium version, commit, build arguments, and the verification results of the build it came from.
- Packages are made only from builds whose checks passed: smoke test, string audit, key check, catalog check and version currency. Any check that could not run is listed in the manifest.
- Install instructions for testers, in Vietnamese and English, for unsigned software on each system: Windows SmartScreen, macOS Gatekeeper and quarantine. Plus a short feedback template.
- Distribution to a named group of testers only, never public, with old packages removed after a retention period.
- A costed comparison of build-machine options for decision 0.4(a), with a recommendation:
  - Windows: cross-compiling from the Linux host with a toolchain package made once on Windows, or a Windows machine;
  - macOS: a Mac mini, or a cloud Mac.

Not in this change:
- the Windows and macOS builds themselves, and their smoke tests and identity checks (tasks 7.1, 7.2);
- signing and notarization (7.3);
- the traffic test, the input procedures and the old-OS check on these systems (7.4);
- release acceptance (8.2);
- installers and updates for releases (`add-installer-and-updates`).

## Capabilities

### New Capabilities
- `development-packages`: unsigned, installable packages of VietBrowser for Windows and macOS testers before release:
  - what a package contains, and how it identifies itself;
  - which builds may be packaged;
  - how packages are checked, distributed and retired;
  - what testers are told.

### Modified Capabilities
None. `platform-support` (release platforms, signing, and "unsigned builds say so on their about page") and `browser-identity` stay as `establish-chromium-fork` defines them. This change relies on them, and does not restate them.

## Impact

- **New code:**
  - `fork/scripts/package.py` (packaging, manifest, checksums), with tests;
  - development-identity values in `fork/branding/`, selected by a build argument;
  - packaging targets in `fork/config/` for `win-x64`, `win-arm64`, `mac-arm64` and `mac-x64`.
- **Chromium code used:** `mini_installer` (Windows) and `chrome/installer/mac` (`pkg-dmg`), with no new patches expected [A].
- **Depends on:**
  - owner decision 0.4(a), build machines;
  - tasks 7.1 and 7.2 of `establish-chromium-fork` for the first builds on each platform;
  - the verification tools of that change (`verify.py`, `smoke_test.py`).
- **Owner decisions added:**
  - who the testers are;
  - where packages are stored;
  - how long they are kept.
- **Docs:** tester instructions in Vietnamese and English (`docs/testing/`); the build-machine comparison feeds `docs/architecture/fork-decisions.md` item (a).
