# Tasks

**Gate results.** Each gate task records `PASSED`, `FAILED` or `DEFERRED` with evidence in `docs/architecture/mobile-feasibility-report.md`: commands, logs, screenshots, device or emulator, and OS, engine and tool versions (design SD4, SD5).
- A gate task is checked only when its gate is `PASSED`, or when it is `FAILED` and the failure and its fallback are recorded.
- A `DEFERRED` gate stays unchecked.
- Emulator results are labelled. Device-only gates (MA9, MA10, MI7, MI9) need a physical device to pass.

**Timebox.** Android gates: 15 working days. iOS gates: 10 working days from the day a macOS host and an iPhone are available (design SD8).

## 0. Prerequisites and documents

- [ ] 0.1 Obtain one of the following and record which in the report: the development user's access to `/dev/kvm` (owner action: `kvm` group membership needs sudo), an owner-approved dev-container emulator with `/dev/kvm` passed through, or a physical Android device with USB debugging. Verify with `adb devices` listing the emulator or device.
- [ ] 0.2 Install, user-locally and without sudo, the Android SDK command-line tools, the platform tools, an NDK, an Android 12L-or-newer system image, JDK 17 or later, the Rust targets `aarch64-linux-android` and `x86_64-linux-android`, and the Tauri mobile CLI prerequisites. Verify by recording every version in the report and confirming that `cargo xtask check` still passes for desktop.
- [ ] 0.3 Create `docs/architecture/mobile-feasibility-report.md` with the gate tables from design SD4 (all `PENDING`), the constraint table MC1-MC11 with sources, and empty sections for the carry-over matrix and the decision. Verify that the file lists every MA and MI gate.
- [ ] 0.4 Add a mobile row to `docs/product/capability-map.md`, section G: new, P3, `spike-mobile-apps`, with MC4 noted. Add this spike to `docs/product/roadmap.md` as row 30 (after M6, P3, research, depends on 0). Verify that both documents name `spike-mobile-apps` and that the roadmap states the spike does not change M1-M6.

## 1. Android gates

- [ ] 1.1 MA1 core portability. Build the engine-independent crates for both Android targets and run their L1/L2 tests on the emulator or device. Apply only build-portability fixes (design SD6). Verify by recording the test results per crate, and by `cargo xtask check` plus `cargo xtask test --level l2` passing on desktop before and after any fix.
- [ ] 1.2 MA2 Tauri 2 Android shell in `spikes/mobile-android/`. The app builds, installs and starts; the chrome UI loads bundled assets under the CSP; the `vb_dispatch` round trip works. Verify with a screenshot and an IPC log recorded in the report.
- [ ] 1.3 MA3 content hosting. Plugin code creates a raw `android.webkit.WebView` per tab, sized from `layout.setContentInsets`. Check that only the active tab is visible, rotation, the soft keyboard, system-bar and cutout insets, and focus moving between the chrome and the content. Verify each check with a recorded result. If MA3 fails, record it and continue with task 1.13 (option B).
- [ ] 1.4 MA4 content isolation. Load the foundation probe pages in a content view and check for a JavaScript interface or Tauri IPC, `ipc:`, `tauri:` and `vietbrowser:` reachability, and storage shared between the chrome and the content. Verify by recording the probe outputs; any shared storage is listed by kind.
- [ ] 1.5 MA5 engine event coverage. Map every `EngineEvent` to its Android source in a prototype adapter, and run the shared `vb-engine` conformance cases against it. Verify by recording the per-case results and a gap list with each gap's spec impact.
- [ ] 1.6 MA6 permission denial. Request camera, microphone, geolocation, notifications and every other kind the WebView reports from a probe page, and check that each is denied in the standard way with no engine prompt. Verify by recording the result per kind.
- [ ] 1.7 MA7 renderer failure recovery. Trigger a renderer crash and a system kill, and check that `onRenderProcessGone` is reported, the failure page appears and the tab reloads. Verify by recording the recovery time per case.
- [ ] 1.8 MA8 Safe Browsing. Load Google's Safe Browsing test URLs, and record the interstitial, its language and back-to-safety, and the behavior with Google Play Services disabled. Verify with screenshots and the result recorded against the foundation safe-browsing spec.
- [ ] 1.9 MA9 Vietnamese input, on a device. Type Telex and VNI with Gboard and Laban Key in the omnibox and in a page field. Verify by recording the composed text and any defects.
- [ ] 1.10 MA10 performance baseline, on the reference device. Measure cold start, new tab and memory with 10 tabs, and the same for Chrome for Android. Verify by recording the numbers with the device model and OS version.
- [ ] 1.11 MA11 Google sign-in. Attempt sign-in at `accounts.google.com` with the default WebView user agent, without spoofing. Verify by recording the outcome and screenshots; a refusal is escalated to the owner in the report.
- [ ] 1.12 MA12 policy review. Review Google Play policy for WebView-based browsers and the default-browser role against prototype A. Verify by recording the constraints, with source links and dates, in the report.
- [ ] 1.13 Option B prototype, only if MA2 or MA3 failed: a minimal Kotlin shell that hosts a content WebView and calls the Rust core through UniFFI, re-running the MA3 and MA4 checks. Verify by recording the results; if MA2 and MA3 passed, record "not needed" and check this task.

## 2. iOS gates (DEFERRED until a macOS host with Xcode and an iPhone are available)

- [ ] 2.1 MI1 core portability: the same crates build for `aarch64-apple-ios` and `aarch64-apple-ios-sim`, and their tests run in the simulator. Verify by recording the results per crate.
- [ ] 2.2 MI2 Tauri 2 iOS shell in `spikes/mobile-ios/`, with the same checks as task 1.2. Verify with a screenshot and an IPC log.
- [ ] 2.3 MI3 content hosting: a WKWebView per tab with a content data store separate from the chrome's, plus safe areas, with the same checks as task 1.3. Verify by recording each check.
- [ ] 2.4 MI4 content isolation: the probe pages as in task 1.4, with no script message handlers in content. Verify by recording the probe outputs.
- [ ] 2.5 MI5 engine event coverage and conformance cases, including whether before-unload can be handled. Verify by recording the per-case results and the gap list.
- [ ] 2.6 MI6 phishing protection: whether WKWebView shows any reputation warning in a third-party app. Verify by recording the result and its effect on the safe-browsing spec.
- [ ] 2.7 MI7 Vietnamese input, on a device: the built-in Telex and VNI keyboards in the omnibox and a page field. Verify by recording the composed text.
- [ ] 2.8 MI8 Google sign-in, as in task 1.11, plus a review of App Store guideline 2.5.6 and the default-browser entitlement, with MC4 re-checked. Verify by recording the outcome and constraints with sources.
- [ ] 2.9 MI9 performance baseline against Safari on the reference iPhone. Verify by recording the numbers.

## 3. Carry-over and decision

- [ ] 3.1 Build the phone layout of the Svelte chrome in prototype A (omnibox, navigation and a card tab switcher), as in design SD3. Verify by recording screenshots and a list of the gaps found, with effort notes.
- [ ] 3.2 Fill in the carry-over matrix in the report. For every foundation capability and every M2-M6 roadmap change, mark it as unchanged, needs mobile UI, engine-limited or not applicable, and reference the gate evidence. Verify that every capability and roadmap row appears.
- [ ] 3.3 Write the decision record (design SD7): go, no-go or deferred per platform under the go rule, the chosen option, the product decisions needed, and the follow-up changes with effort ranges labelled [A]. Verify that no deferred gate is counted as passed.
- [ ] 3.4 Update the capability map and roadmap to the decision: the follow-up change rows, or a no-go with its reason. Verify by checking that the documents match the decision record.
- [ ] 3.5 Owner review of the decision record. Verify by recording the owner's decision and its date in the report.

## Workflow follow-up

- Propose the follow-up changes named in the decision record (for example `add-android-app`, `add-ios-app`) as separate OpenSpec changes.
