# Design: Spike - VietBrowser on Android and iOS

Labels as in the foundation design: **[V]** verified against current documentation or on the development host (2026-12-09); **[K]** documented or widely reported, to be confirmed by a gate; **[A]** assumption; **[P]** proposed target.

## Context

- Motivation and scope: proposal.md. This change has no specs (`skip_specs: true`). Its outputs are gate results, prototypes and a decision record.
- The foundation architecture (foundation design D1, D2, D4) is:
  - an engine-independent Rust core behind the `EngineHost` trait;
  - a Tauri 2 shell whose single chrome webview talks to the core over the versioned protocol (D7);
  - web content in raw engine views that the platform adapter creates and stacks above the chrome webview. It is deliberately not built on Tauri multiwebview (foundation C1).
- Platform-independent crates: `vb-core`, `vb-protocol`, `vb-engine`, `vb-engine-sim`, `vb-omnibox`, `vb-storage` (SQLite through `rusqlite` with `bundled`), `vb-security`, `vb-i18n`. Only `vb-core::settings::Platform` knows the operating system, through `cfg!` [V].

### Mobile constraints

| # | Constraint | Status | Consequence |
|---|---|---|---|
| MC1 | Tauri 2 builds Android and iOS apps; wry renders with Android System WebView on Android and WKWebView on iOS | [K] | Gate MA2 / MI2 |
| MC2 | Tauri mobile multi-window (separate full-screen windows, each with its own webview) was merged on 2026-03-23, using scenes on iOS and Activity embedding on Android, and needs iOS 13+ and Android 12L ([tauri#14484](https://github.com/tauri-apps/tauri/pull/14484), [docs](https://v2.tauri.app/learn/mobile-multiwindow/)) | [V] | Windows on mobile are full-screen; tabs cannot be separate windows on a phone |
| MC3 | Several webviews in one window need Tauri's `unstable` feature; in Tauri 2.4.0 the webview plugin refused the API on mobile; the multi-window PR notes there is no supported way to embed native UI components alongside the webview | [K] (current status), [V] (PR note) | Hosting native content views beside the chrome webview is the main architecture risk: MA3 / MI3 |
| MC4 | Outside the EU and Japan, iOS browsers must use WebKit. The EU (iOS 17.4 / iPadOS 18) and Japan (iOS 26.2) allow other engines only with Apple entitlements and conditions such as engine process separation ([EU](https://developer.apple.com/support/alternative-browser-engines), [Japan](https://developer.apple.com/support/alternative-browser-engines-jp)). Mozilla has reported that no non-WebKit iOS browser had shipped under these conditions ([blog](https://blog.mozilla.org/en/mozilla/internet-policy/apple-ios-browser-en/)) | [V] | In Vietnam the iOS app uses WKWebView; Chromium on iOS is not an option |
| MC5 | Android System WebView is Chromium-based and updated through Google Play | [K] | Closest mobile engine to WebView2 |
| MC6 | Android WebView has Safe Browsing on by default; `setSafeBrowsingEnabled` needs API 26+; it shows its own interstitial, with an `onSafeBrowsingHit` callback; it checks in real time since M126; it needs Google Play Services ([Chromium](https://chromium.googlesource.com/chromium/src/+/ef290da170d481d1ef1c9ca4e11d156cfaf09afe/android_webview/browser/safe_browsing/README.md), [Android](https://developer.android.com/guide/webapps/managing-webview)) | [V] | Android may meet the safe-browsing spec without an integration of our own; gate MA8 |
| MC7 | Whether WKWebView in a third-party app shows phishing warnings is unknown | [A] | Gate MI6; if not, iOS behaves like Linux ("not protected", foundation D18) |
| MC8 | Google blocks OAuth in embedded webviews (foundation C6); Android WebView marks itself with `wv` in its user agent | [K] | Product risk: gates MA11 / MI8 |
| MC9 | Android WebView hooks: `shouldOverrideUrlLoading`, `onPageStarted` and `onPageFinished`, `onReceivedError`, `onReceivedSslError` (`SslCertificate`), `onRenderProcessGone` (API 26), `onCreateWindow` (`isUserGesture`), JavaScript alert, confirm, prompt and before-unload, `onPermissionRequest`, `onShowCustomView` (fullscreen), `DownloadListener`; cookies are app-global (`CookieManager`); per-process data folders through `setDataDirectorySuffix` (API 28) | [K] | Most `EngineEvent`s appear to have a source; isolation of chrome and content storage is gate MA4 |
| MC10 | WKWebView hooks: navigation and UI delegates (policy decisions, server-trust challenge, `webViewWebContentProcessDidTerminate`, `createWebViewWith` returning a related view, JavaScript panels, media-capture permission on iOS 15+), `WKDownload` (iOS 14.5+), identifier-based `WKWebsiteDataStore` (iOS 17+); no before-unload hook is known | [K] / [A] | Gate MI5; a missing before-unload hook would be a spec gap |
| MC11 | Development host: Linux x86_64; `/dev/kvm` exists but the development user has no access to it (ACL grants root, `gdm` and group `kvm`; the user is not in `kvm`); no Android SDK; Java present | [V] (local) | Android emulator needs owner action or a physical device; iOS needs a macOS host with Xcode [K] |

## Goals / Non-Goals

**Goals:**
- A go/no-go decision per platform, backed by gate evidence, not by documentation alone.
- A measured answer on reuse: which crates compile and pass their tests on mobile targets, and which foundation capabilities carry over.
- A chosen shell approach for the follow-up changes, with a fallback that the spike has itself tried.

**Non-Goals:**
- Product-quality code, a mobile UI design, app-store submission, signing with release keys.
- Mobile requirements. They belong to the follow-up changes.
- Re-opening the desktop architecture or the Windows release engine.

## Decisions

### SD1. The spike delivers evidence and a decision, not behavior

The deliverables are:
- gate results with evidence in `docs/architecture/mobile-feasibility-report.md`;
- prototypes under `spikes/`;
- the carry-over matrix;
- the decision record.

Nothing in `openspec/specs/` changes.

- **Why:** this is the same pattern as the foundation's Linux gates, where throwaway prototypes in `spikes/linux-webkitgtk-host/` informed the real adapter.
- **Alternative:** a mobile product change written straight away. Rejected by the owner in favor of a spike first; it would also commit to an engine and shell before MC3 is known.

### SD2. Architecture options

| Option | Engine | Chrome UI | Reuse | Main risk | Cost (one developer) | Verdict |
|---|---|---|---|---|---|---|
| **A. Tauri 2 mobile + native content views** | Android System WebView; WKWebView | existing Svelte chrome, phone layout | core, protocol, chrome UI, i18n, storage | MC3: native views beside Tauri's webview | lowest if MA3/MI3 pass | **Primary hypothesis**, tested by MA2-MA7 / MI2-MI5 |
| B. Native UI shell + Rust core as a library (UniFFI) | same as A | rewritten in Kotlin (Jetpack Compose) and Swift (SwiftUI) | core, protocol logic, storage, i18n catalogs | two native UIs to build and keep in step with the desktop chrome | high (two UI codebases) | **Fallback**: prototyped only far enough to show that content hosting and the core bridge work, if A fails MA3/MI3 |
| C. GeckoView (Android only) | Gecko | either | as A or B | we ship and patch the engine; differs from the desktop engine | high | Compared on paper |
| D. Chromium fork (Android only) | Chromium | native | core only | engine build and security patching | very high | Compared on paper |
| E. Flutter or React Native with webview plugins | same as A | rewritten in a third UI stack | core through FFI | a third UI technology; same engine limits as A | high | Rejected |

- **Why A first:** it keeps the foundation's contracts (protocol, trust zones, `EngineHost`) and the existing chrome UI, and it mirrors desktop D2: raw engine views hosted by platform glue, not Tauri multiwebview. That means MC3's `unstable` child-webview API is not needed; only the ability to place a native view next to Tauri's webview is.
- **Why B as fallback:** native shells are the established way to build mobile browsers on system webviews, and B reuses everything below the UI.

### SD3. Phone chrome layout is measured, not designed

Phone browsers differ from desktop in several ways:
- the toolbar and omnibox at the bottom, or switchable;
- a tab switcher shown as a grid of tab cards instead of a tab strip;
- touch targets of at least 48 dp (Android) and 44 pt (iOS);
- the soft keyboard, the system back gesture and edge-to-edge insets.

The spike builds one phone layout of the existing Svelte chrome (omnibox, navigation buttons, card tab switcher) in prototype A. It records the effort and the gaps, for example IME behavior, safe-area insets and performance on a mid-range device. It is not a UI design deliverable.

### SD4. Gates

Same model as foundation D15: ID, question, pass criterion, criticality, fallback; statuses `PENDING`, `PASSED`, `FAILED`, `DEFERRED`; only `PASSED` counts.

**Android (run on the development host; emulator or device):**

| ID | Question | Pass criterion | Criticality | If it fails |
|---|---|---|---|---|
| MA1 | Core portability | Engine-independent crates build for `aarch64-linux-android` and `x86_64-linux-android`; their L1/L2 tests pass on an emulator or device | architecture | Record the blocking crates; estimate the fix |
| MA2 | Tauri 2 Android shell | The app builds, installs and starts; the chrome UI loads bundled assets under the CSP; the `vb_dispatch` IPC round trip works | architecture | Option B |
| MA3 | Content hosting | A raw `android.webkit.WebView` per tab, created by plugin code, sized to the content rectangle reported by `layout.setContentInsets`. All of the following work:<ul><li>only the active tab is visible</li><li>rotation and soft-keyboard resizing</li><li>system-bar and cutout insets</li><li>focus moves between the chrome and the content</li></ul> | architecture | Option B prototype |
| MA4 | Content isolation | The foundation probe pages find no JavaScript interface or Tauri IPC in content; `ipc:`, `tauri:` and `vietbrowser:` targets are unreachable; chrome and content storage are separated, or the shared parts are recorded | security | Block A; redesign the isolation |
| MA5 | Engine event coverage | Every `EngineEvent` has an Android source, or is recorded as a gap with its spec impact; the shared `vb-engine` conformance cases run against the prototype adapter, with results recorded per case | spec-affecting | Gap list for the follow-up change |
| MA6 | Permission denial | Every permission kind is denied in the standard way; no engine prompt appears | security | Block A until solved |
| MA7 | Renderer failure recovery | `onRenderProcessGone` is reported for a crash and for a system kill; the tab shows the failure page and reloads; the recovery time is recorded | architecture | Adapter redesign |
| MA8 | Safe Browsing | The WebView Safe Browsing interstitial appears for Google's test URLs; its language and back-to-safety behavior are recorded; the behavior without Google Play Services is recorded | spec-affecting | Browser-owned interstitial through `onSafeBrowsingHit`, or a gap |
| MA9 | Vietnamese input | Telex and VNI through Gboard and Laban Key compose correctly in the omnibox and in page fields | spec-affecting | Gap list |
| MA10 | Performance baseline | Cold start, new tab and memory with 10 tabs on the reference device, compared with Chrome for Android | informational | Inform targets |
| MA11 | Google sign-in | The outcome of signing in at `accounts.google.com` in content, with the default WebView user agent, without spoofing | informational | **Escalate product risk** |
| MA12 | Store and default-browser policy | Google Play policy for WebView-based browsers and the default-browser role (`ROLE_BROWSER`) reviewed against prototype A | informational | Record constraints |

**iOS (`DEFERRED` until a macOS host with Xcode and an iPhone are available):**

| ID | Question | Pass criterion | Criticality | If it fails |
|---|---|---|---|---|
| MI1 | Core portability | The same crates build for `aarch64-apple-ios` and `aarch64-apple-ios-sim`; their tests pass in the simulator | architecture | Record the blocking crates |
| MI2 | Tauri 2 iOS shell | As MA2 | architecture | Option B |
| MI3 | Content hosting | WKWebView per tab, with a content data store separate from the chrome's; otherwise as MA3, plus safe areas | architecture | Option B prototype |
| MI4 | Content isolation | As MA4: no script message handlers in content; custom schemes unreachable | security | Block A |
| MI5 | Engine event coverage | As MA5, including whether before-unload can be handled at all | spec-affecting | Gap list |
| MI6 | Phishing protection | Whether WKWebView shows any reputation warning in a third-party app; if not, the "not protected" behavior of foundation D18 applies | spec-affecting | Product decision on a reputation provider |
| MI7 | Vietnamese input | The built-in Vietnamese Telex and VNI keyboards in the omnibox and page fields | spec-affecting | Gap list |
| MI8 | Google sign-in and App Store rules | Sign-in outcome as MA11; App Store guideline 2.5.6 and the default-browser entitlement reviewed | informational | **Escalate product risk** |
| MI9 | Performance baseline | As MA10, compared with Safari | informational | Inform targets |

### SD5. Evidence rules

- Emulator and simulator results are labelled as such. MA9, MA10, MI7 and MI9 need a physical device to pass.
- Mocked or simulated results never count.
- Foundation probe pages and conformance cases are reused unchanged, so mobile and desktop results can be compared.

### SD6. Prototype boundaries

- Prototypes live in `spikes/mobile-android/` and `spikes/mobile-ios/`. They are not workspace default members, not built by `cargo xtask check`, and not part of any release.
- Only debug signing is used. No keys, keystores or provisioning profiles are committed. Nothing is uploaded to a store.
- Product crates change only for build portability (`cfg` gating, build configuration). Desktop behavior stays identical, verified by `cargo xtask check` and the L2 suite before and after.

### SD7. Decision record and go rule

`docs/architecture/mobile-feasibility-report.md` records:
- the gate table with evidence;
- the carry-over matrix;
- the chosen option per platform;
- the product decisions needed (MA11/MI8 sign-in, MI6 phishing protection, store constraints);
- the follow-up changes with effort ranges, labelled [A] estimates.

Go rules:
- **Android go:** MA1, MA2, MA3, MA4, MA6 and MA7 pass, or MA2/MA3 fail and option B passes the equivalent content-hosting and isolation checks.
- **iOS go:** the same rule with MI1-MI5.
- **Partial decision:** while the iOS gates are deferred, the iOS decision is "deferred", never "go".

### SD8. Timebox

- **Android gates:** 15 working days [P].
- **iOS gates:** 10 working days from the day the macOS host and iPhone are available [P].

Exceeding either timebox needs an owner decision recorded in the report.

## Risks / Trade-offs

- [Tauri cannot host native views beside its mobile webview (MC3)] → option B is prototyped within the timebox, so the spike still ends with a usable answer.
- [No KVM access and no device, so Android gates cannot run] → the owner either adds the development user to `kvm` or provides a USB device. Running the emulator in the dev container with `/dev/kvm` passed through is possible, but only with owner approval, because it relies on the Docker group's privileges.
- [No macOS host, so the iOS decision stays deferred] → recorded as deferred, never as go. The Android decision is not blocked by it.
- [Google refuses sign-in in embedded engines (MC8)] → recorded as a product risk for the owner. No user-agent spoofing, as in foundation L13.
- [Emulator results differ from devices] → labelled per SD5; device-only gates need a device to pass.
- [Prototype code leaks into the product] → SD6 boundaries; follow-up changes rewrite rather than promote prototypes, unless their design says otherwise.
- [Apple's engine rules change] → MC4 is re-checked at the start of the iOS gates.

## Migration Plan

- **Product:** no product migration.
- **After the decision:** the prototypes stay in `spikes/` for reference, or are deleted by the follow-up change. The capability map and roadmap rows are updated to the decision, for example replacing the spike row with `add-android-app` and `add-ios-app`, or recording a no-go with its reason.

## Open Questions

- Reference devices: the Android and iPhone models used for MA10 and MI9. The owner chooses them; the choice affects only the baseline numbers.
