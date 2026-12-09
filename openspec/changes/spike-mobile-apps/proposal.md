# Proposal: Spike - VietBrowser on Android and iOS

## Why

VietBrowser releases only on Windows, and the capability map and roadmap have no mobile row. The owner wants Android and iOS apps, as a track after M6 (GA), and asked for a feasibility spike before committing to them. Three questions decide whether that is possible and what it costs:
- **Engine:** in Vietnam, an iOS browser must use Apple's WebKit, not Chromium.
- **Shell:** Tauri's mobile support for several web views in one window is unproven.
- **Reuse:** the share of the Rust core and Svelte chrome that carries over is unmeasured.

This spike answers those questions with evidence before any product change is proposed.

## What Changes

- **Mobile validation gates**, using the foundation's gate model (design D15): each gate has an ID, a pass criterion, a criticality and a fallback, and is recorded as `PENDING`, `PASSED`, `FAILED` or `DEFERRED`, with evidence.
  - Android gates (MA1-MA12) run on the Linux development host.
  - iOS gates (MI1-MI9) are `DEFERRED` until a macOS machine with Xcode and an iPhone are available. A deferred gate is never reported as passed.
- **Throwaway prototypes** in `spikes/mobile-android/` and `spikes/mobile-ios/`:
  - a Tauri 2 mobile shell with the existing chrome UI;
  - native per-tab content views (Android System WebView; WKWebView);
  - probe pages reused from the Linux gates.
- **Portability check of the core**: the engine-independent crates are cross-compiled for Android and iOS targets, and their tests run on an emulator or device. The only product-code edits allowed are build-portability fixes that keep desktop behavior identical and pass `cargo xtask check`.
- **A feature carry-over matrix**: for every foundation capability and every planned M2-M6 change, whether it carries over unchanged, needs a mobile UI, is limited by the mobile engine, or does not apply.
- **A decision record** (`docs/architecture/mobile-feasibility-report.md`) with:
  - a go/no-go per platform;
  - the chosen shell approach (Tauri mobile plus native views, or native UI plus the Rust core);
  - the product decisions needed (iOS phishing protection, Google sign-in in an embedded engine, store policy);
  - the follow-up changes to propose (`add-android-app`, `add-ios-app`), with effort ranges.
- **Product documents**: the capability map gains a mobile row, and the roadmap gains this spike (row 30, after M6, P3), marked as research.

Not in this change: shipping or publishing any app; mobile requirements in `openspec/specs/`; sync between phone and desktop (`add-sync`, M5); extensions and PWA on mobile; changing the Windows release engine or the desktop plan; a Chromium or Gecko fork for Android, which is compared on paper only.

## Capabilities

### New Capabilities

None. A spike produces evidence and a decision, not system behavior. Mobile requirements will be written in the follow-up changes the decision record names. This change sets `skip_specs: true`.

### Modified Capabilities

None.

## Impact

- **Code:** new throwaway prototypes under `spikes/`, excluded from release builds. Possible portability fixes in engine-independent crates (`vb-core`, `vb-protocol`, `vb-omnibox`, `vb-storage`, `vb-security`, `vb-i18n`, `vb-engine`), limited to `cfg` gating and build configuration, with no behavior change on desktop.
- **Toolchains (new, user-local, no sudo):**
  - Android SDK, NDK and emulator image;
  - Rust targets `aarch64-linux-android` and `x86_64-linux-android`;
  - the Tauri mobile CLI prerequisites (JDK 17 or later).
  - The iOS toolchain (Xcode, Rust `aarch64-apple-ios` targets) needs a macOS host.
- **Owner actions:**
  - Allow the development user to use `/dev/kvm` (group membership needs sudo), or provide a physical Android device with USB debugging.
  - Provide a macOS host and an iPhone for the iOS gates.
  - Review the decision record.
- **Plan and schedule:** no effect on M1-M6 work. The spike is scheduled after M6 and starts earlier only if the owner decides so.
- **Documents:** `docs/product/capability-map.md`, `docs/product/roadmap.md`, `docs/architecture/mobile-feasibility-report.md` (new).
