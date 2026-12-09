# Linux feasibility report (gates L1-L14)

- **Change:** `establish-vietbrowser-foundation`, Group 1 (tasks 1.1-1.8 carried out; 1.9 is this report)
- **Status:** awaiting owner review. Nobody has reviewed this report yet. The gate statuses below are proposed by the investigation; the owner confirms them (AC1-L).
- **Date of the final runs:** 2026-12-08
- **Prototype:** `spikes/linux-webkitgtk-host/` (throwaway, outside the Cargo workspace: own `[workspace]`, `Cargo.lock` and `target/`)
- **Evidence:** `docs/architecture/feasibility/<gate>/` (one `result.json` per gate with every check, raw numbers, notes and versions; screenshots; build log)

## 1. Summary

| | |
|---|---|
| Passed | L1, L2, L3, L4, L5, L6, L7, L8, L10, L11, L14 (L14 confirms that no reputation service is available) |
| Not passed | L9: fullscreen could not be verified in this environment (the UI process aborts on `requestFullscreen`, and so do MiniBrowser and GNOME Web in the same container); the other L9 items passed |
| Informational | L12 recorded (raw numbers against GNOME Web); L13 page load recorded (renders, no blocked-browser message), full sign-in not run (needs the owner's account) |
| Deferred | W1-W12, M1, C1 |

All gates required by AC1-L (L1, L2, L4, L5, L6, L11) passed. Several gates passed with findings that need an owner decision or an update-change before the components they cover are built. The main ones:

1. The chrome (Tauri/wry) WebKit context runs **without** the WebKit sandbox (section 5, S1).
2. Permission requests carry no requesting origin, so the embedded-origin indicator cannot be built as specified (P1).
3. `insecure-content-detected` is deprecated and not emitted; mixed content must be detected through `resource-load-started` (P2).
4. Fullscreen is not verified (A1).

The Linux sandbox is also weaker than Chromium's: shared IPC and cgroup namespaces, the whole cache directory mounted read-write, an unsandboxed network process, and no site isolation (S2, S3).

**Recommendation:** keep A+L on Linux: a Tauri 2 shell, with raw WebKitGTK content views in a separate, sandboxed `WebKitWebContext` hosted in a `GtkOverlay`. Require WebKitGTK 2.40 at runtime, or 2.42 if the feature-flag API is adopted. No re-evaluation trigger fired: L2, L4 and L5 passed, so B-L and C-L are not needed. Section 8 lists the conditions.

## 2. Environment and deviations from the design

All gates ran in the project's dev container, never on the bare host. The host lacks the system packages, and installing them needs root, which was not available.

- **Command:** `cargo xtask devenv run ...`
- **Image:** `ubuntu:22.04`, built by `scripts/setup-ubuntu.sh`
- **Container settings:** runs as the developer uid with the worktree mounted at `/work`. The container's seccomp, apparmor and systempaths are relaxed so that bubblewrap can create namespaces. This relaxes the container, not the browser sandbox.

| Item | Value |
|---|---|
| Host | Ubuntu 22.04.5 LTS, kernel 6.8.0-149-generic, AMD Ryzen 9 5900X (12 cores, 24 threads), 62 GiB RAM, no GPU used; `kernel.unprivileged_userns_clone=1`, `apparmor_restrict_unprivileged_userns=0` |
| Container | ubuntu:22.04 (Ubuntu 22.04.5 LTS), Docker 29.6.1, `--security-opt seccomp=unconfined,apparmor=unconfined,systempaths=unconfined`, `--shm-size=1g` |
| Display | Xvfb 21.1.4 (`:9x`), 24-bit; no window manager, no compositor, no GPU (software rendering) |
| Session services | private `dbus-daemon` session bus per run; AT-SPI bus (`at-spi-bus-launcher`); IBus 1.5.26 with Unikey 0.7.0~beta1 for L3 |

Deviations, and what each one implies:

1. **D13 says L3/L4 run on the host; here everything ran in the container.**
   - Sandbox checks (L5) ran inside a container whose own seccomp and apparmor are relaxed. WebKit's bubblewrap sandbox was therefore created under container-relaxed policy. The namespaces, seccomp filter and NoNewPrivs measured are the ones WebKit set up itself.
   - On a desktop host with Ubuntu's apparmor user-namespace restriction (24.04+), bubblewrap may need an apparmor profile. That was not exercised here.
2. **Xvfb is not a real desktop session.**
   - There is no window manager, so fullscreen, focus-stealing rules and window placement are not representative. L9 fullscreen could not be completed (section 4, L9).
   - There is no compositor and no GPU, so all rendering is software. Performance numbers (L12) are not desktop numbers.
   - Wayland was not tested (X11 only).
3. **A `getpwuid` shim was used (`harness/passwd-shim.c`).** The container uid has no passwd entry, and libdbus refuses to work without one. The shim is preloaded into:
   - the session `dbus-daemon` and the IBus daemon, in every gate;
   - the app itself only for L3, because its GTK AT-SPI bridge uses libdbus.

   The browser processes of the other gates ran without it.
4. **`XDG_RUNTIME_DIR` is a short path per run.** WebKit's a11y D-Bus proxy socket path inside the sandbox must fit `sun_path`. A long runtime path made bwrap fail, and WebKitGTK then aborted the UI process (evidence: `L5/long-runtime-dir-abort.stderr.log`; finding S4).
5. **IBus reached GTK through XIM (`ibus-x11`), not the GTK 3 IBus module.** The `ibus-gtk3` package (`im-ibus.so`) is not installed in the dev container and could not be installed. The im-ibus path of a standard Ubuntu desktop was not exercised.
6. **L12 compared against GNOME Web in the container, not on the host** (instruction from the task brief).
   - The page cache was warm (the container cannot drop caches).
   - GNOME Web ran with its ad blocker and Safe Browsing turned off (section 4, L12).
7. **The machine has no camera or microphone.** L6 ran twice: once without devices, and once with WebKit's mock capture devices (a test-only setting) so that `getUserMedia` reaches the permission handler.
8. **Network access.** Test traffic stayed on local servers (`127.0.0.1` / `localhost`, a throwaway test CA generated per run, keys never committed), except for these cases:
   - L13 made a single page load of `https://accounts.google.com/`. No identifier, email or credential was entered.
   - Unintended: before the L12 harness disabled GNOME Web's ad blocker, earlier L12 attempts started GNOME Web with fresh profiles and default settings. It downloaded its filter list from `easylist-downloads.adblockplus.org`. That was a plain filter-list download that GNOME Web makes on its own; it sent no personal data. The final L12 run disables it. A debug run with the same settings and `G_MESSAGES_DEBUG=all` showed no external name resolution.

## 3. Versions

| Component | Version |
|---|---|
| WebKitGTK (`libwebkit2gtk-4.1-0`) | 2.50.4-0ubuntu0.22.04.1 (`pkg-config webkit2gtk-4.1` 2.50.4) |
| WebKitWebDriver (`webkit2gtk-driver`) | 2.50.4-0ubuntu0.22.04.1 |
| GTK 3 | 3.24.33-1ubuntu2.2 |
| GLib | 2.72.4-0ubuntu2.11; glib-networking 2.72.0 |
| libsoup 3 | 3.0.7 |
| bubblewrap / xdg-dbus-proxy | 0.6.1-1ubuntu0.3 / 0.1.3-1ubuntu0.1 |
| GStreamer | 1.20.3 (core), 1.20.1 (plugins-base) |
| Tauri / tauri-runtime-wry / tauri-cli | 2.13.0 / 2.13.0 / 2.13.0 |
| wry / tao | 0.58.2 / 0.38.0 |
| webkit2gtk-rs / webkit2gtk-sys | 3.1.0 (feature `v2_40`) / 3.1.0 |
| gtk-rs (gtk / gdk) | 0.19.0; glib / gio crates 0.22.11; javascriptcore-rs 2.1.0; soup3 0.9.0 |
| tauri-driver | installed by `scripts/setup-ubuntu.sh` (prints no `--version`) |
| Rust | rustc 1.100.1 (2026-11-25) |
| GNOME Web (L12) | epiphany-browser 42.4-0ubuntu1 (same WebKitGTK 2.50.4) |
| Xvfb / AT-SPI / IBus / Unikey | 21.1.4 / 2.44.0 / 1.5.26 / 0.7.0~beta1 |

Source: `L1/build.log` (build commands, `cargo tree`, `Cargo.lock` versions, binary sizes) and the `versions` block of every `result.json`.

## 4. Linux gate matrix

Status values follow D15. "Evidence" is relative to `docs/architecture/feasibility/`.

| ID | Criticality | Status | Evidence | Notes |
|---|---|---|---|---|
| L1 | architecture | **PASSED** | `L1/result.json`, `L1/chrome-and-content.png`, `L1/build.log` | 18/18 checks |
| L2 | architecture | **PASSED** | `L2/result.json`, `L2/*.png` | 16/16 checks; scales 1 and 2, three window sizes |
| L3 | architecture | **PASSED** | `L3/result.json`, `L3/*.png` | 12/12 checks; IBus through XIM (deviation 5); Enter-during-composition finding (P3) |
| L4 | security | **PASSED** | `L4/result.json` | 12/12 checks |
| L5 | security | **PASSED** | `L5/result.json`, `L5/settings.json`, `L5/features.json`, `L5/long-runtime-dir-abort.stderr.log` | 13/13 checks; Linux sandbox limitations recorded (S1-S5) |
| L6 | security | **PASSED** | `L6/result.json`, `L6/*.png` | 12/12 checks; no requesting origin (P1); wake lock and `permissions.query` findings (S6, S7) |
| L7 | architecture | **PASSED** | `L7/result.json` | 7/7 checks |
| L8 | architecture | **PASSED** | `L8/result.json` | 4/4 checks; recovery times recorded |
| L9 | spec-affecting | **PENDING (not passed)** | `L9/result.json` | Dialogs, before-unload, external schemes and downloads passed. Mixed content is detectable only through `resource-load-started` (P2). Fullscreen is not verifiable here: the UI process aborts (A1) |
| L10 | spec-affecting | **PASSED** | `L10/result.json` | 6/6 checks; HSTS state readable through the website data manager |
| L11 | architecture (test level) | **PASSED** | `L11/result.json`, `L11/result-series1.json` | Series 2: 20/20. An earlier series 1 got 18/20 because of a test-design race (both reported) |
| L12 | informational | **RECORDED** | `L12/result.json`, `L12/epiphany-ten-tabs.png` | Raw numbers against GNOME Web (container) |
| L13 | informational | **RECORDED (partial)** | `L13/result.json`, `L13/google-signin-page.png` | Page load only. Full sign-in **not run: needs the owner's account (manual)** |
| L14 | spec-affecting | **PASSED** (confirms the specified behavior) | `L14/result.json` | No integrated reputation service in WebKitGTK 2.50.4 |

The prototype implements the setup each gate needs. Every check below was made by a script against the running app, using one of:

- a test-only control socket;
- real X input through AT-SPI or XTest;
- `/proc` inspection;
- the local servers' request logs;
- screenshots.

Nothing was asserted by inspection alone.

### L1: Tauri 2 shell on Ubuntu 22.04: PASSED

- The app builds with `cargo build --locked` (debug, release, and the `e2e` feature in its own target dir) and runs under Xvfb.
- The chrome is served from bundled assets at `tauri://localhost/`.
- CSP `default-src 'self'; script-src 'self'; object-src 'none'; frame-src 'none'; connect-src ipc: http://ipc.localhost` blocked:
  - `eval`, `new Function`, dynamic inline script;
  - remote script, `fetch`, image and iframe.

  `securitypolicyviolation` events were reported for connect-src, frame-src, img-src, script-src and script-src-elem. No probe request reached the test server.
- Chrome navigation was cancelled in all three cases: `location.href`, `window.open`, and core-initiated `WebviewWindow::navigate`. The chrome stayed on `tauri://localhost/`, and no request reached the server.
- IPC: 50/50 `invoke` round trips with a Vietnamese payload echoed, median 1 ms. Core-to-chrome events were acknowledged 5/5.

### L2: content hosting in the Tauri window: PASSED

- **Separate context:** content views use a separate `WebKitWebContext` with its own website data manager.
  - Data: `<data>/vietbrowser-spike/Profiles/Default/Engine/`
  - Cache: `<cache>/vietbrowser-spike/content/`
  - Chrome data: `<data>/vietbrowser-spike/Shell/`
  - Each content view gets a fresh `WebKitUserContentManager` with no handlers.
- **Placement:** the content view filled the content rectangle exactly, measured by widget allocation, page `innerWidth`/`innerHeight` and screenshot pixel checks (no magenta gaps):
  - at 1280x800, then resized to 1000x700 and 1400x900, at scale 1;
  - at 1280x800 and 1000x700 at scale 2 (`GDK_SCALE=2`, devicePixelRatio 2 in both chrome and content).
- **Focus:** a click on the omnibox focuses the chrome view; a click in the page moves GTK focus into the content view; ordinary keys reach the page.
- **Shortcuts:** with a page that captures every key (`preventDefault` on keydown), Ctrl+L focused the omnibox with its text selected, and Ctrl+T opened and activated a new tab. The page saw only the Control key, never the L or T keydown.
- **F6** moved focus from the omnibox to the content and back (informational).

### L3: overlays above content: PASSED (with an input-method caveat)

- **Placement:** the overlay view, a chrome-context `WebKitWebView`, appeared at the requested rectangle below the omnibox, drawn above the content view (pixel check inside the content area). It rendered the suggestion items sent through its channel.
- **Focus and keyboard:** focus stayed in the omnibox while the overlay was open (the overlay view is not focusable). Down arrow moved the selection.
- **Dismissal:** Escape dismissed the overlay, and so did a click in the content area, which also focused the content. Clicking an item sent `activate` through the overlay channel, and the core navigated the tab.
- **AT-SPI:** a script read the overlay item names ("Gợi ý thời tiết Hà Nội", "Tin tức Việt Nam", "Trang thử nghiệm phím"; role `list item`) and the omnibox name.
- **Vietnamese input:** with IBus and the Unikey engine (Telex), typing `thowfi tieets` in the omnibox while the overlay was open produced `thời tiết`, with no dropped or duplicated characters.
- **Caveats** (in `result.json` notes):
  - **Input path:** GTK reached IBus through XIM (deviation 5).
  - **Enter during composition:** Enter pressed with an uncommitted word submitted `thời ` before the commit arrived. Under XIM there is no preedit in the DOM, only the commit. This contradicts `localization#composition-not-submitted-early` for the XIM path (finding P3).
  - **Sandboxed content and AT-SPI:** the page heading of the sandboxed content page was not found through AT-SPI in this environment (finding A5).
  - **Omnibox role:** the omnibox showed up with role `embedded`, an odd role from the Tauri/WebKit tree.

### L4: content isolation: PASSED

- **Globals and handlers:** neither the top frame nor a cross-origin iframe has application globals (`__TAURI__`, `__TAURI_INTERNALS__`, IPC, chrome or overlay objects) or `window.webkit.messageHandlers`. Posting to likely handler names failed.
- **Internal schemes unreachable:** `tauri:`, `ipc:`, `vietbrowser:`, `asset:` and `file:` targets could not be reached by any route:
  - `fetch`: all failed;
  - iframes: none loaded. `decide-policy` cancelled 6 internal-scheme frame navigations, and WebKit itself blocked `file:` from an http page;
  - top-level navigation by script, link click and HTTP 302 redirect: cancelled in `decide-policy` with the page unchanged;
  - popups opened with a user gesture: refused.
- **Windows-style Tauri origins:** `http://ipc.localhost` and `http://tauri.localhost` (not used on Linux) also failed.
- **Storage:**
  - content cannot see the chrome's `localStorage` or cookies;
  - the two website data managers hold disjoint origins;
  - on disk, chrome storage is only under `Shell/` and content storage only under `Profiles/Default/Engine/`, with positive controls found in both.
- **No leak to chrome handlers:** no chrome-side handler (overlay channel, `vietbrowser:` scheme handler, Tauri IPC) received anything from content.

### L5: engine hardening: PASSED (with Linux sandbox limitations)

- **Scrubbed variables:** the app was started with six hostile variables:
  - `WEBKIT_INSPECTOR_SERVER`, `WEBKIT_INSPECTOR_HTTP_SERVER` (each with a free port);
  - `WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS`, `WEBKIT_INJECTED_BUNDLE_PATH`;
  - `JSC_useJIT`, and an unknown `WEBKIT_INSPECTOR_EXTRA_FUTURE_VAR`.

  All six were removed at startup, with security events that name the variables (not their values). None reached any child process (`/proc/<pid>/environ` of the web, network, bwrap and dbus-proxy processes). No TCP listener was owned by the app process tree (`ss -ltnp`), and none was on the requested ports.
- **Negative control:** the same start with the spike's `--unsafe-no-env-scrub` flag opened both inspector ports, and the HTTP inspector answered (HTTP 200). This shows the scrub is what keeps them closed. The flag exists only in the spike.
- **Content context:**
  - `sandbox_enabled = true`, `automation_allowed = false`, TLS errors policy `Fail`, process model `MultipleSecondaryProcesses`;
  - no automation session started.
- **Namespaces:** compared with the UI process in `/proc/<pid>/ns`, the content web process has its own **user, pid, net, mnt and uts** namespaces, a seccomp filter (`Seccomp: 2`) and `NoNewPrivs: 1`. It is a child of `bwrap`, not of the UI process. It **shares the IPC and cgroup namespaces** with the UI process (finding S2).
- **Mounts:** the content process's mount namespace does not contain the session home or the chrome `Shell/` data directory. It does contain the content profile's `mediakeys` directory and the **whole `$XDG_CACHE_HOME` read-write** (S2).
- **Other processes:** the network processes are **not sandboxed**; they share all namespaces with the UI process. There is no GPU process.
- **Forbidden settings** are false on content, overlay and chrome views: `enable-developer-extras`, `enable-write-console-messages-to-stdout`, `allow-file-access-from-file-urls`, `allow-universal-access-from-file-urls`. Full settings dump: `L5/settings.json`.
- **TLS errors enforced:** an untrusted certificate fails the load with `load-failed-with-tls-errors` (`UNKNOWN_CA`), and nothing commits.
- **Chrome context:** **its sandbox is disabled**. Tauri/wry does not enable the WebKit sandbox for the context it creates, so the chrome page and the overlay view run unsandboxed (finding S1). Content is unaffected.
- **`TAURI_WEBVIEW_AUTOMATION=true`** enables WebKit automation on the chrome context even in a non-e2e build. The content context stays automation-disabled, and no listener opens because `WEBKIT_INSPECTOR_SERVER` is scrubbed (finding S5).
- **Renderer isolation**, recorded in a separate launch:
  - a cross-site iframe runs **in the same process** as its parent;
  - a browser-initiated cross-site navigation from a page that had a cross-site iframe kept its process;
  - renderer-initiated cross-site navigation swapped process, and so did browser-initiated navigation without an iframe;
  - an unrelated same-site tab got a new process.

  Feature flags (`L5/features.json`): `SiteIsolation` and `SiteIsolationSharedProcess` are `unstable` and off; `ProcessSwapOnCrossSiteNavigation`, `CrossOriginOpenerPolicy` and `CrossOriginEmbedderPolicy` are on. This measures C20: WebKitGTK 2.50 has no site isolation (S3).

### L6: permission denial: PASSED

- **Probe:** a probe page made each request on a real click (one request per click), in two configurations: no capture devices, and mock capture devices.
- **Denied by the handler:** every request the engine reported was denied explicitly by the `permission-request` handler:
  - without devices: clipboard, geolocation, notification and pointer lock (5 requests);
  - with mock devices: the same kinds plus user media (10 requests).
- **No engine UI:** no new visible GTK toplevel at any step, no notification shown, nothing launched.
- **Standard denied results:**
  - geolocation: `PositionError` code 1;
  - notifications: `requestPermission()` resolved `denied`, and `Notification.permission` is `denied`;
  - camera, microphone, and camera+microphone (mock devices): `NotAllowedError`;
  - clipboard read: `NotAllowedError`;
  - pointer lock: `pointerlockerror`.

  With mock devices, cross-site iframe camera and geolocation requests also reached the handler and were denied with the standard result.
- **Without capture devices,** `getUserMedia` rejects with `OverconstrainedError` before any permission request. This is the engine's no-device behavior, not a denial.
- **Unsupported in this engine build** (API absent): MIDI sysex, window management, local fonts, EME (Clear Key and Widevine), persistent storage, Web Share, idle detection.
- **Not triggered by any probe:** WebKitGTK 2.50 has 9 permission request classes. Four were not triggered: `DeviceInfo`, `MediaKeySystem` (EME is absent), `WebsiteDataAccess` (`requestStorageAccess` rejected `NotAllowedError` without reaching the handler) and `InstallMissingMediaPlugins`. The handler denies any class, including unknown ones.
- **Findings:**
  - The handler cannot learn the requesting origin (P1). For the iframe requests it saw only the view URI, i.e. the top-level origin.
  - The screen wake lock is **granted** with no permission request (S6).
  - `permissions.query` is inconsistent: after the denial it reports `notifications=prompt` and `camera=prompt` (S7).

### L7: new windows: PASSED

- **Related view as a tab:** `window.open` after a click emitted `create`. The handler returned a related view (`WebView::builder().related_view(...)`, same context, content settings, new user content manager), which was shown on `ready-to-show` and activated as a tab. Tested same-origin and cross-origin.
- **Opener `postMessage`** worked both ways with explicit target origins, same-origin and cross-origin (the OAuth pattern).
- **Gesture flag:** `is_user_gesture` was true for click-initiated requests (`window.open`, `noopener`, `target=_blank` link) and false for a load-initiated `window.open`.
- **Settings parity:** popup views carry the opener's content settings, with no differences.
- **`window.close()`** in a script-opened child emitted `close`, and the tab was removed.
- **No gesture, `javascript-can-open-windows-automatically=false`:** `window.open` returns `null`, no `create` is emitted, and no tab opens.
- **`noopener` and `target=_blank` links** emit `create`. The child has no `window.opener`.

### L8: failure recovery: PASSED

| Case | Result (final run) |
|---|---|
| Content web process killed | `SIGSEGV` sent with `kill(2)`: **the process survived** (A3). `SIGABRT`: process died, `web-process-terminated` reason `Crashed` after 76.4 ms. Other tabs, chrome and UI kept working; reload 105.3 ms; kill to reloaded 212.6 ms |
| `webkit_web_view_terminate_web_process` | Reason `TerminatedByApi` after 0.3 ms; reload 101.7 ms |
| Unresponsive page (busy loop) | `is-web-process-responsive` went false only after input reached the view: not after 25 s without input, nor within 8 s after a click, but 3030 ms after a key press (A2). Chrome and the other tabs stayed usable; terminate plus reload 103.0 ms; responsive afterwards |
| Content network process killed (`SIGKILL`) | WebKit started a new network process; no signal is reported to the embedder. The next navigation, issued 500 ms after the kill, finished 530.4 ms after it; cookies persisted |

### L9: engine UX hooks: PENDING (not passed)

| Item | Result |
|---|---|
| Script dialogs | `alert`, `confirm` and `prompt` arrived as `script-dialog` events and were held asynchronously (`webkit_script_dialog_ref`, handler returns TRUE). Chrome round trips during a held dialog took about 1.4 ms, and other tabs and the UI kept working. The browser's answers reached the page: alert returned, confirm → false, prompt → "Nguyễn Văn A". **PASS** |
| Before-unload | Arrived as `BeforeUnloadConfirm` for both navigation and tab close (`try_close`). "Stay" cancelled both; "leave" proceeded. **PASS** |
| External schemes | `mailto:` and a custom scheme were intercepted in `decide-policy` with the gesture flag (click: true, load-initiated: false). Nothing was launched. **PASS** |
| Downloads | A non-displayable response is turned into a download in `decide-policy`, and `decide-destination` saves it to `XDG_DOWNLOAD_DIR`. Content was correct; a `.sh` file was saved mode 0644 and was not executed or opened. **PASS** |
| Mixed content | `insecure-content-detected` was **not emitted**: deprecated in 2.46 and "generally no longer emitted" per the gir. The passive HTTP image on the HTTPS page loaded; the active HTTP script was blocked. `resource-load-started` (not deprecated) reported the HTTP subresource load of the HTTPS page. **Detectable through the workaround** (P2) |
| Fullscreen | `enter-fullscreen` was emitted, then **the UI process aborted (SIGABRT) about 0.2 s later**, both when WebKit fullscreens the window itself and when the embedder handles the signal. MiniBrowser (also with `WEBKIT_DISABLE_DMABUF_RENDERER=1` or `WEBKIT_DISABLE_COMPOSITING_MODE=1`) and GNOME Web 42 abort the same way in this container. A backtrace shim placed the abort inside libwebkit2gtk during IPC message dispatch. `leave-fullscreen` could not be observed. **Not verifiable here** (A1) |

Fullscreen is the only L9 criterion not met, and the cause is not established. The container has Xvfb without a window manager; no window manager or nested compositor is installed, and none could be installed. L9 needs a re-run in a desktop session. If the abort reproduces there, any page can crash the browser with `requestFullscreen`, and that becomes a security (denial-of-service) and architecture finding.

### L10: certificates: PASSED

- **TLS error signal:** `load-failed-with-tls-errors` fired for every top-level case, with the expected flag and before any commit:
  - unknown CA (by IP and by DNS name): `UNKNOWN_CA`;
  - expired certificate: `UNKNOWN_CA | EXPIRED`;
  - wrong host: `UNKNOWN_CA | BAD_IDENTITY`.
- **Certificate details:** subject, issuer, validity and the SHA-256 fingerprint of the DER certificate are available from the `GTlsCertificate` properties. The fingerprint equals `openssl x509 -fingerprint -sha256`.
- **Per-host session allowance:** `allow_tls_certificate_for_host` let the allowed certificate load for that host, and the page then reports its TLS errors. A different certificate on the same host stayed blocked, and so did another host. After an app restart the error returns, so the allowance is session-only.
- **Subresources:** image, script, fetch and iframe loads from an untrusted host were blocked, both from an HTTP page and from an allowed HTTPS page. No top-level TLS signal fired, and the server logged handshake failures but never received an HTTP request.
- **HSTS detectability:** the HSTS cache can be read through `WebsiteDataManager::fetch(HSTS_CACHE)`.
  - An STS header received over a certificate-error connection is ignored, as RFC 6797 requires (empty cache).
  - With a valid certificate (the real site in L13), the cache listed `google.com` after one load.
  - The data manager lists HSTS hosts, but no per-host query API was found. That still answers D18's question: HSTS state *is* observable.

### L11: headless automation: PASSED

- **Drivers:** `tauri-driver` (with `--native-driver /usr/bin/WebKitWebDriver`) drove the chrome UI of the `e2e` build under Xvfb. The `e2e` control channel drove content.
- **Smoke suite**, per run:
  1. new session;
  2. chrome title;
  3. IPC ping through `execute/async`;
  4. type a URL in the omnibox and press Enter, then confirm that the content loaded through the control channel;
  5. new-tab button and tab count;
  6. content has no Tauri globals;
  7. delete the session and check that the app exited.

| Series | Runs | Passed | Total per run (min / median / max ms) | Session create (median ms) | Omnibox to content load (median ms) |
|---|---|---|---|---|---|
| 2 (final; tab count through one atomic script) | 20 | **20** | 777.4 / 1286.9 / 1785.0 | 115.6 | 135.6 |
| 1 (earlier run; tab count through WebDriver Find Elements) | 20 | **18** | 965.6 / 1048.3 / 1597.7 | 115.2 | 133.1 |

Series 1 failed twice, in runs 6 and 10, with `stale element reference` from Find Elements. This was investigated, not retried until green: a click makes the chrome re-render its tab strip 2-5 times, and Find Elements is not atomic against that. Series 2 counts tabs in one script, and the harness records re-renders per run: 2 or 5 per click in the final run. The final series took 24.5 s. Both series are kept as evidence (finding A8).

### L12: Linux performance baseline: RECORDED (informational)

**Setup:**

- **Machine:** `nproc` 24, AMD Ryzen 9 5900X, `free -g` total 62 GiB (57 available at the run), kernel 6.8.0-149-generic.
- **Environment:** ubuntu:22.04 dev container, Xvfb with no GPU and no compositor, on a shared host.
- **Browsers:** the spike release build against GNOME Web 42.4. Both use WebKitGTK 2.50.4 with its sandbox, in the same container.
- **Profiles:** a fresh, empty profile for every cold start.
- **GNOME Web settings:** ad blocker and Safe Browsing off through a GSettings keyfile backend in the fresh profile. With its defaults, a fresh profile downloads filter lists from the internet and holds the first page until they are ready, about 4 s here.
- **Page load completion:** the page's `onload` beacon as seen by the local server.

| Measure | Spike | GNOME Web | Method |
|---|---|---|---|
| Cold start (spawn → first page beacon), ms | raw 239.8, 752.2, 245.3, 243.1, 744.1; **median 245.3** | raw 1435.6, 1447.2, 1415.0, 905.4, 899.3; **median 1415.0** | 5 runs each, fresh profile, warm page cache |
| New tab (request → beacon), ms | raw 145.4, 139.0, 153.2, 138.4, 144.8; **median 144.8** | raw 247.4, 1246.4, 1207.2, 1225.3, 674.7; **median 1207.2** | Spike: in-process test command. GNOME Web: `epiphany URL` forwarded over D-Bus, which includes starting the client process. **Not comparable** |
| 10 pages, one per tab: PSS of the whole process tree | **1411.8 MiB**: web processes 1289.5, UI 84.4, network 24.5, bwrap 6.8, xdg-dbus-proxy 6.5. 65 processes; 12 web processes, 10 of them sandboxed | **1286.9 MiB**: web processes 1136.9, UI 121.4, network 15.0, bwrap 6.9, xdg-dbus-proxy 6.7. 62 processes; 10 web processes, all sandboxed | All 10 pages loaded in both. The spike's two extra web processes are the unsandboxed chrome and overlay views |
| Recovery (SIGKILL of the tab's web process → reload → beacon), ms | raw 630.6, 140.3, 143.6; **median 143.6** | raw 79.3, 63.7, 55.7; **median 63.7** | Spike: reload command. GNOME Web: F5 through XTest after a click. Includes a new sandboxed process for the spike; GNOME Web's process reuse was not analyzed |

**Reading the numbers:**

- **Memory:** about 10% above GNOME Web for 10 pages. Both run one sandboxed web process per tab, each with its own `bwrap` and `xdg-dbus-proxy`. The spike adds two unsandboxed chrome-context processes. This is the process model's cost, not a spike defect (A6).
- **Cold start:** the spike is faster here. Its chrome is a single bundled page, and GNOME Web initializes much more (session, bookmarks, history and others).
- **What these numbers are not:** none of them are desktop or release numbers (no GPU, software rendering, warm cache).
- **Discarded attempt:** an earlier L12 attempt used `epiphany --new-tab URL`, which opened nothing in GNOME Web 42.4 (1 of 10 pages loaded). It also left the ad blocker on. Those numbers were discarded; the gate now checks that all 10 pages loaded in both browsers.

### L13: Google sign-in: RECORDED (page load only)

The gate ran exactly once. It made one navigation of the content view to `https://accounts.google.com/`, with the engine's default user agent and no spoofing. Nothing was typed or clicked.

| Item | Result |
|---|---|
| User agent (WebKitGTK default) | `Mozilla/5.0 (X11; Ubuntu; Linux x86_64) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/60.5 Safari/605.1.15` |
| Final page | `https://accounts.google.com/v3/signin/identifier` (query redacted), title "Đăng nhập - Tài khoản Google". The load finished 0.53 s after the navigation decision (two redirects), according to the run's event log. The recorded `load_ms` of 4588 includes a fixed 4 s render wait after the load finished |
| Rendering | The identifier page rendered with its "Email hoặc số điện thoại" field (`identifier_field_present: true`); see `L13/google-signin-page.png` |
| Browser-blocked message before identifier entry | **None.** Checked in Vietnamese and English for "may not be secure", "Couldn't sign you in", unsupported-browser and "try a different browser" texts |
| TLS | Valid: `CN=accounts.google.com`, issuer `C=US,O=Google Trust Services,CN=WE2`, no errors. The certificate details path of L10 works on a real site |
| HSTS (L10 follow-up) | After the load, the content data manager's HSTS cache lists `google.com`. HSTS state is observable on Linux |
| **Full sign-in outcome** | **Not run: needs the owner's account (manual).** No identifier, email or credential was entered |

Google may still refuse the browser after the identifier step ("This browser or app may not be secure", C16). Only the manual run with the owner's account can show that. W6 remains the product decision point.

The query string of the final URL was redacted from `L13/result.json` after the run; it contained the sign-in flow parameters and a flow token. The gate script now redacts it itself.

### L14: reputation service on Linux: PASSED

- **Public API:** no function, type, property, signal or exported symbol for a reputation service exists, and no settings property either. Searched: 220 public headers, two gir files (identifiers only), 2258 exported symbols, 63 settings properties.
  - One doc comment mentions phishing. It belongs to `allow-top-navigation-to-data-urls` and is not an API.
- **Library strings:** no reputation-service endpoint (lookup URL) appears in the strings of `libwebkit2gtk-4.1.so.0`.
- **Behavior:**
  - **Setup:** every HTTP(S) request of the app was routed to a local logging proxy through proxy environment variables, with loopback excluded.
  - **Positive control:** a navigation to `reputation-probe.invalid` arrived at the proxy, so the route works.
  - **Result:** three local navigations and 8 s of idle time made the engine contact no other host.
- **The `SafeBrowsing` feature flag:**
  - **What exists:** WebKitGTK 2.50 lists a runtime flag `SafeBrowsing` (category Other, status `embedder`, default and enabled `true`). The library carries WebKit's cross-platform Safe Browsing plumbing: the `SafeBrowsingEnabled` preference, and log messages for "Safe Browsing found a match".
  - **What is missing:** a lookup endpoint, an API to configure a provider, and a warning signal for the embedder. With the flag enabled, nothing was contacted.
  - **Conclusion:** the flag is not a usable reputation service. The match path presumably depends on a platform provider that the GTK port does not have [K: inferred from the binary and the behavior; WebKit sources not inspected].
- **Consequence:** the specified Linux behavior ("protection unavailable", D18, C15) stands. Task 5.24 is unblocked by this gate.

Before the final version, the first L14 run used a naive keyword grep and reported FAIL on the flag name and the doc comment. The gate was then rewritten to separate API names from doc text and to add the endpoint and behavior checks; `result.json` is from the rewritten gate.

## 5. Findings that need an owner decision or an update-change

Each finding is listed with the gate that found it, its criticality, and a suggested handling. None of them is a failed gate criterion, except where stated.

### Security

- **S1. The chrome context runs unsandboxed (L5).**
  - **What:** wry creates the chrome `WebKitWebContext` without calling `webkit_web_context_set_sandbox_enabled(TRUE)`, and the context reports `sandbox_enabled = false`. The chrome page and every overlay view run in web processes that share the UI process's namespaces, with no seccomp.
  - **Spec conflict:** `trust-boundaries/forbidden-engine-configuration` says builds SHALL NOT "disable the renderer sandbox". The spike enables the sandbox only where the adapter creates the context (content).
  - **Exposure:** the chrome loads only bundled assets under a strict CSP and cannot navigate away (L1). A compromise needs a bug in that bundled code or in WebKit reached through it.
  - **Options for the update-change:**
    1. Have the Linux adapter create the chrome context, or get a hook in wry or Tauri to enable the sandbox before the first chrome web process starts. The gir says calling it later "is a fatal error", and Tauri 2.13 exposes the view only after it started loading. That needs a wry patch or an upstream request.
    2. Record it as a Linux limitation (Linux is not a release platform, D18) with a release-verify check for Windows parity.
- **S2. The content sandbox is weaker than the design assumes (L5).**
  - Shared IPC namespace (System V IPC / shared memory) and shared cgroup namespace with the UI process. Measured on X11; not tested on Wayland.
  - The whole `$XDG_CACHE_HOME` is bind-mounted read-write. On a desktop this exposes other applications' caches to a compromised content process.
  - The network process is not sandboxed.

  These are WebKitGTK 2.50 behaviors, not spike choices. **Suggested handling:** add them to D18 / threat model D14 as recorded Linux limitations. Optionally, point the content process at an app-private cache by giving the browser its own `XDG_CACHE_HOME`; this needs testing.
- **S3. No site isolation on WebKitGTK 2.50 (L5).** Cross-site iframes share their parent's process, and the `SiteIsolation` flag is unstable and off. This replaces assumption C20 with a measurement; D18 already plans to record it.
- **S4. If the sandbox cannot start, WebKitGTK aborts the whole UI process (L5 evidence, deviation 4).**
  - **What:** a bwrap failure (here a too-long runtime-dir socket path) ends in `g_error` (`readPIDFromPeer: Unexpected short read`). The browser cannot show an error page or fall back. The same is expected when unprivileged user namespaces are unavailable [A].
  - **Suggested handling:** a startup pre-flight in the Linux adapter (engine-host runtime check): user namespaces available, bwrap executable, runtime-dir path length. On failure it shows the browser's own error and refuses to start. It never falls back to an unsandboxed content context.
- **S5. `TAURI_WEBVIEW_AUTOMATION=true` enables WebKit automation on the chrome context in non-e2e builds (L5).** tauri-runtime-wry enables it, and tauri-driver sets the variable. Nothing listens without `WEBKIT_INSPECTOR_SERVER`, which is scrubbed. **Suggested handling:** add `TAURI_WEBVIEW_AUTOMATION` to `ENGINE_ENV_VARS` in `vb-security` (startup scrub and release-verify) for non-e2e builds.
- **S6. The screen wake lock is granted silently (L6).** `navigator.wakeLock.request('screen')` succeeds with no permission request. The site-permissions deny list does not name it, and the handler never sees it. **Suggested handling:** disable the `ScreenWakeLockAPI` feature through `webkit_settings_set_feature_enabled` (2.42; this raises the minimum to 2.42), or add it to the spec as allowed.
- **S7. `permissions.query` disagrees with the denial (L6).** After denial it reports `notifications=prompt` while `Notification.permission` is `denied`. Camera and microphone report `prompt`. **Suggested handling:** answer `query-permission-state` (2.40) with `denied` for the denied kinds, verified in Group 5 (5.23).

### Architecture

- **A1. Fullscreen not verified (L9).** The UI process aborted on `enter-fullscreen` in the container, as did MiniBrowser and GNOME Web. L9 stays PENDING until a desktop session test.
  - Tasks 5.12, 5.16 and 5.18 depend on L9. Only 5.12 depends on fullscreen.
  - The owner may re-run L9 on a desktop (`harness/gate_l9.py`), or split L9 through an update-change so that dialogs, external schemes and downloads unblock now.
- **A2. Unresponsiveness is detected only when the UI process sends the web process a message (L8).** In practice that means input. A hung background tab is not noticed until it is used. **Suggested handling:** for the renderer-failure-recovery spec, define the hang detection trigger as user interaction with the tab, or have the adapter send a periodic message to the active tab. That needs a WebKit web-process extension or an isolated-world script evaluation; to be designed.
- **A3. An external `SIGSEGV` does not kill the WebKit web process (L8).** JavaScriptCore installs its own SIGSEGV handling. Crash injection in tests must use `SIGABRT`, `SIGKILL` or `terminate_web_process`. This affects test design only.
- **A4. wry puts the chrome cache in the chrome data directory (`Shell/`).** This deviates from the D8 layout (cache under `$XDG_CACHE_HOME`). **Suggested handling:** accept it, or set the cache directory if wry exposes it; minor.
- **A5. Sandboxed content was not reachable through AT-SPI in the container (L3 note).** The sandboxed page's heading was not found, although the chrome and overlay were. With the container's passwd shim and private buses, the cause is not determined. **Suggested handling:** the M-linux Orca procedure (5.27) must check content accessibility on a desktop; if it fails there, it is an accessibility finding.
- **A6. Memory cost of the process model (L12).** Every content view gets its own sandboxed web process plus a `bwrap` and an `xdg-dbus-proxy`. 10 pages took 1411.8 MiB PSS over 65 processes, against GNOME Web's 1286.9 MiB over 62 processes. Informational; it informs the 50-tab benchmark (5.28).
- **A7. Blocked-popup indicator.** With `javascript-can-open-windows-automatically=false`, WebKit drops gesture-less popups without any signal (L7). **Suggested handling:** set the setting to true and decide in `create` from `is_user_gesture`: return no view and raise the indicator. L7 verified that `create` reports the gesture flag in that configuration.
- **A8. WebDriver Find Elements is not atomic while the chrome re-renders (L11).** End-to-end tests must use single-script queries or waits on a stable state.

### Spec-affecting

- **P1. Permission requests carry no requesting origin (L6).**
  - **What:** the `WebKitPermissionRequest` classes for geolocation, user media, notification, clipboard, pointer lock, device info and media key system have no origin accessor in 2.50. The handler sees only the view URI. Only `WebsiteDataAccessPermissionRequest` (requesting domain) and `PermissionStateQuery` (security origin) carry one.
  - **Spec impact:** `site-permissions/permission-decisions-are-origin-scoped#embedded-iframe-request` requires the indicator to name the embedded origin. That cannot be met on Linux with the public API. Denial itself works for frames.
  - **Suggested handling:** an update-change for the Linux scope: the indicator names the top-level origin and states that the request came from an embedded frame when that can be detected; otherwise it names only the top-level origin. Alternatively, investigate a web-process extension. That would be a new trust component and is not recommended for the foundation.
- **P2. Mixed-content detection must use `resource-load-started` (L9).** `insecure-content-detected` is deprecated (2.46) and not emitted. The adapter can detect passive mixed content by watching `resource-load-started` for `http:` / `ws:` requests on an `https:` page. Active mixed content is blocked by WebKit before any request. `connection-security#mixed-content-downgrade` stays implementable. **Suggested handling:** the design (C14, D4 event mapping) names the mechanism. Group 5 tests subframe and worker cases.
- **P3. Enter during an IBus composition submitted the omnibox early, over XIM (L3).** This contradicts `localization#composition-not-submitted-early` for the XIM input path. The `ibus-gtk3` path of a standard desktop, which has DOM composition events, was not available to test. **Suggested handling:** the M-linux IBus Unikey procedure (5.26) checks it on a desktop. If it reproduces there, Group 4/5 needs an omnibox mitigation or a spec note.

## 6. Minimum WebKitGTK version

Recommended runtime minimum: **2.40**. It becomes **2.42** if the adapter adopts `webkit_settings_set_feature_enabled` (suggested for S6). The version check uses `webkit_get_major_version` and `webkit_get_minor_version`.

To derive it, the "since" version of every API the spike calls was read from the installed gir (`/usr/share/gir-1.0/WebKit2-4.1.gir`) by `harness/api_versions.py`. Each API was classified by role (essential, test, diagnostic, candidate). Full table: `api/webkitgtk-api-versions.json`.

| Role | Highest "since" | APIs at that version |
|---|---|---|
| essential (product behavior verified by the gates) | **2.40** | `webkit_response_policy_decision_is_main_frame_main_resource` (download decisions only for the main resource) |
| test (`e2e` build only) | 2.40 | `webkit_web_view_call_async_javascript_function` (control channel) |
| candidate (suggested by findings) | 2.42 | `webkit_settings_set_feature_enabled` (S6); `query-permission-state` / `webkit_permission_state_query_finish` are 2.40 (S7) |
| diagnostic (gate evidence only) | 2.42 | `webkit_settings_get_all_features`, `webkit_settings_get_feature_enabled` |

The next-highest essential APIs are at **2.34**:

- `webkit_web_view_terminate_web_process`
- `webkit_web_view_get_is_web_process_responsive`
- `webkit_user_media_permission_is_for_display_device`

Other floors:

- website data manager TLS policy: 2.32;
- sandbox: 2.26;
- async script dialogs: 2.24.

Without the main-resource check, the floor would be 2.34, consistent with D3's "at least 2.34".

Certificate details use the `GTlsCertificate` `subject-name`, `issuer-name`, `not-valid-before` and `not-valid-after` properties, which need **GLib 2.70**. Ubuntu 22.04 ships GLib 2.72.4 and WebKitGTK 2.50.4 (jammy-updates).

## 7. API approach for Group 5 (as implemented and verified in the spike)

### Content view placement and bounds (5.2, 5.7, 5.11)

1. **Chrome view and window:** `WebviewWindow::with_webview` → `PlatformWebview::inner()` gives Tauri's chrome `WebKitWebView`; `WebviewWindow::gtk_window()` gives the `GtkApplicationWindow`.
2. **Overlay root:** the chrome view's parent is tao's `GtkBox`. The adapter removes the view, adds it as the main child of a new `GtkOverlay`, and packs the overlay back into the box.
3. **Content container:** a `GtkStack` (transition `None`) added with `gtk_overlay_add_overlay`, with `set_overlay_pass_through(false)`. Each tab's `WebKitWebView` is a stack child; `set_visible_child` shows only the active tab.
4. **Bounds:** the `GtkOverlay::get-child-position` handler returns the content rectangle, computed from the overlay allocation and the insets the chrome sent with `layout.setContentInsets` (a Tauri command; values are validated as non-negative and within the window, and rejected with a security event otherwise). Window resizes re-run it; inset changes call `queue_resize`. Insets are CSS px = GTK logical px, so scale 2 needs no conversion.
5. **Shortcuts:** `key-press-event` on the toplevel window runs before the focused widget, so the browser shortcuts (Ctrl+T, Ctrl+L, Ctrl+W, F6) are taken before content sees them.
6. **Focus:** `gtk_widget_grab_focus` on the target view; `focus-in-event` tracks the owner.

### Separate context and data directories (5.1)

- **Content data manager:** `WebsiteDataManager::builder().base_data_directory(<XDG_DATA_HOME>/<app>/Profiles/Default/Engine).base_cache_directory(<XDG_CACHE_HOME>/<app>/content)`. Then:
  - `set_tls_errors_policy(Fail)`;
  - `CookieManager::set_persistent_storage(<engine>/cookies.sqlite, Sqlite)`.
- **Content context:** `WebContext::builder().website_data_manager(&dm)`, then, before the first view:
  - `set_sandbox_enabled(true)`;
  - `set_automation_allowed(false)`;
  - `set_preferred_languages(...)`.

  The `automation-started` signal is logged as a security event.
- **Content settings**, shared by tabs and popups:
  - developer extras off, console-to-stdout off;
  - file-URL access and universal file access off;
  - modal dialogs off, back/forward gestures off;
  - JS opening windows automatically off (see A7);
  - media stream on, so that capture requests reach the handler (D3);
  - fullscreen on.
- **Content views:** each gets a new `UserContentManager` with no handlers or scripts.
- **Chrome context:** Tauri's `WebviewWindowBuilder::data_directory(<XDG_DATA_HOME>/<app>/Shell)`. wry also places the cache there (A4). The `vietbrowser:` scheme is registered **only** on the chrome context (`register_uri_scheme` plus `SecurityManager::register_uri_scheme_as_secure`).
- **Env scrub:** the startup scrub (`scrub.rs`, mirroring `vb-security` `ENGINE_ENV_VARS`) runs first thing in `main`, before GTK or any thread starts. Add `TAURI_WEBVIEW_AUTOMATION` (S5).

### Overlay view and its channel (5.8)

- **View:** a `WebKitWebView` in the **chrome** context with its own `UserContentManager` and chrome settings. It loads `vietbrowser://overlay/index.html`, has `set_can_focus(false)`, and is added as a second overlay child above the stack and positioned by the same `get-child-position` handler.
- **Chrome → core:** `overlay_show(rect, items)`, `overlay_select`, `overlay_hide` (Tauri commands).
- **Core → overlay:** `evaluate_javascript` calling the overlay page's own functions.
- **Overlay → core:** the script message handler `vbOverlay`, registered on the overlay's manager only (`window.webkit.messageHandlers.vbOverlay.postMessage`). Messages are validated (`type`, and the URL scheme for `activate`); anything else is rejected with a security event.
- **Core → chrome:** Tauri event `vb://event`.
- **Dismissal:** Escape in the omnibox, `focus-in-event` on a content view, or activation.

### Signals and calls by concern (5.3, 5.4, 5.16-5.18, 5.22, 5.23)

| Concern | Mechanism |
|---|---|
| Permissions | `WebView::permission-request` → `webkit_permission_request_deny` for every class, including unknown ones. Details by downcast: `UserMediaPermissionRequest` `is_for_audio_device` / `is_for_video_device` / `is_for_display_device`; `MediaKeySystemPermissionRequest` `get_name`. Origin: only `webkit_web_view_get_uri` (P1). Candidate: `query-permission-state` (S7) |
| New window | `WebView::create` (navigation action: `is_user_gesture`, request URI, frame name) → return `WebView::builder().related_view(&opener).settings(content).user_content_manager(new)`, or no view to block. Then `ready-to-show` → insert and activate the tab, and `close` → remove the tab (`window.close`) |
| Dialogs | `WebView::script-dialog` → `webkit_script_dialog_ref`, return TRUE. Later `webkit_script_dialog_confirm_set_confirmed` / `webkit_script_dialog_prompt_set_text`, then `webkit_script_dialog_close` and unref. Types: Alert, Confirm, Prompt, BeforeUnloadConfirm. Tab close uses `webkit_web_view_try_close` → `close` |
| External schemes | `WebView::decide-policy` (navigation and new-window actions): scheme not allowed → `ignore()`, with `is_user_gesture` and the page origin passed to browser UI. Internal schemes are blocked the same way |
| Downloads | `decide-policy` (response): `!is_mime_type_supported` → `download()`. Then `WebContext::download-started` → `Download::decide-destination` → `set_destination(XDG_DOWNLOAD_DIR/...)`; `finished` / `failed`. Never opened |
| TLS | Policy `Fail` on the data manager. `WebView::load-failed-with-tls-errors(uri, cert, errors)` → interstitial. `WebContext::allow_tls_certificate_for_host` → session bypass. `webkit_web_view_get_tls_info` at commit for the main resource. `GTlsCertificate` `certificate` (DER, SHA-256 via `g_compute_checksum_for_data`), `subject-name`, `issuer-name`, `not-valid-before`, `not-valid-after`. HSTS: `WebsiteDataManager::fetch(HSTS_CACHE)` |
| Mixed content | `WebView::resource-load-started` (request URI `http:`/`ws:` while the page URI is `https:`) (P2). Not `insecure-content-detected` |
| Crash and recovery | `WebView::web-process-terminated` (reason `Crashed` / `ExceededMemoryLimit` / `TerminatedByApi`). `notify::is-web-process-responsive` (A2). `webkit_web_view_terminate_web_process`. Reload with `webkit_web_view_reload`. A network process crash is recovered by WebKit with no signal to the embedder |
| Fullscreen | `WebView::enter-fullscreen` / `leave-fullscreen` (return TRUE to handle in the embedder). Not verified (A1) |
| Load and navigation | `load-changed`, `load-failed`, `notify::title`, `decide-policy`; `webkit_navigation_action_is_redirect` for the redirect policy |

### Test command channel (5.6, `e2e` harness)

- **Chrome:** `tauri-driver` plus `WebKitWebDriver`, using the capability `tauri:options.application`.
- **Content:** a test-only Unix domain socket (`SPIKE_CONTROL` in the spike).
  - **Protocol:** JSON lines.
  - **Dispatch:** on the GTK main thread through `glib::MainContext::default().invoke`.
  - **Commands:** state, events, navigate, eval (through `call_async_javascript_function`, 2.40), terminate, responsive, tls, website data, settings, features, resize, focus, toplevels, quit.
- **Build gating:** the product compiles the channel into the `e2e` feature only. In the spike the socket opens only when its variable is set, and the `e2e` feature keeps `WEBKIT_INSPECTOR_SERVER` (needed by WebKitWebDriver). release-verify must prove both are absent (5.29).

## 8. Linux adapter decision (proposed, for owner review)

Proceed with **A+L on Linux** as designed in D1/D2/D3: a Tauri 2 shell, raw `webkit2gtk-4.1` content views in a separate sandboxed `WebKitWebContext` inside a `GtkOverlay`, chrome-context overlay views, and a runtime minimum of WebKitGTK 2.40 (2.42 if S6 adopts feature flags).

- No re-evaluation trigger fired: L2, L4 and L5 passed. B-L and C-L are not needed.
- L11 passed, so the L4-linux level through `tauri-driver` is available.

Conditions before the affected Group 5 tasks start:

1. **Owner decision on S1** (chrome-context sandbox), through an update-change: either a wry/Tauri hook, or a recorded Linux limitation. This affects 5.1, 5.6, 5.8 and 5.29.
2. **Update-change for P1** (origin in permission indicators on Linux), before 5.23.
3. **L9 completion:** fullscreen re-tested in a desktop session, or L9 split by update-change. This affects 5.12, 5.16 and 5.18.
4. **Design updates:**
   - P2 (mixed content via `resource-load-started`) in C14/D4;
   - S2/S3 (sandbox limitations, no site isolation) in D14/D18;
   - S4 (sandbox pre-flight) in engine-host;
   - S5 (`TAURI_WEBVIEW_AUTOMATION` in the forbidden env list).
5. **Desktop checks during Group 5:** P3 (IBus Enter on `ibus-gtk3`, 5.26) and A5 (content AT-SPI, 5.27).

## 9. Deferred gates

These gates need infrastructure that is not available: a Windows 10/11 machine or VM, Windows ARM64, macOS, or a hosted CI repository. They are `DEFERRED` and were not run. A deferred gate is never reported as passed.

| ID | Question | Pass criterion (unchanged) | Criticality | Status |
|---|---|---|---|---|
| W1 | Content-host child window over the Tauri chrome webview: resize, DPI, focus, `AcceleratorKeyPressed` | All behave on Win10 + Win11, 100%/150%/200% DPI | architecture | DEFERRED |
| W2 | Owned popup overlays: placement, focus, IME, dismissal, Narrator | Omnibox dropdown fully usable over content | architecture | DEFERRED |
| W3 | Content env exposes no host objects, Tauri IPC, or message channel | Probe page finds nothing; no handler invoked | security | DEFERRED |
| W4 | Certificate details via CDP; `ServerCertificateErrorDetected`; HSTS detectability | Subject/issuer/validity/fingerprint obtainable; HSTS known or not | spec-affecting | DEFERRED |
| W5 | SmartScreen interstitial behavior, language, subframes, back-to-safety | Meets safe-browsing spec or gap list recorded | spec-affecting | DEFERRED |
| W6 | Google account sign-in in the content env | Recorded outcome (pass/fail, UA used) | informational | DEFERRED |
| W7 | `PermissionRequested` deny + suppress engine prompt for all kinds | No engine prompt appears | security | DEFERRED |
| W8 | `NewWindowRequested` → new tab with opener preserved | OAuth-style popup `postMessage` works | architecture | DEFERRED |
| W9 | Renderer and browser-process failure kinds, recovery | Recovery path works | architecture | DEFERRED |
| W10 | Baseline vs Edge on the reference machine: cold start, new tab, memory (10 tabs) | Numbers recorded | informational | DEFERRED |
| W11 | Script dialogs, before-unload, external scheme events customizable | Browser-owned UI possible | spec-affecting | DEFERRED |
| W12 | Windows 11 ARM64 runs the app | App runs; L4-win smoke passes | architecture | DEFERRED |
| M1 | macOS: platform-independent crates build and pass L1/L2 | Pass on macOS | (documents macOS as a dev host) | DEFERRED |
| C1 | Hosted CI: `cargo xtask check` on Linux, Windows, macOS; L3/L4-win on Windows; ARM64 build check; pinned actions | Pipeline green | release-binding | DEFERRED |

## 10. Reproduction

From the worktree root on the host (Docker and the `vietbrowser-devenv:local` image are required):

```sh
source ~/.cargo/env
# build (debug, release, e2e) and gates L1-L11, L14, the API version table:
cargo xtask devenv run bash spikes/linux-webkitgtk-host/harness/env.sh bash harness/run_all.sh
# a single gate, e.g. L5:
cargo xtask devenv run bash spikes/linux-webkitgtk-host/harness/env.sh bash harness/run_all.sh L5
# informational gates, run on purpose only:
cargo xtask devenv run bash spikes/linux-webkitgtk-host/harness/env.sh bash harness/run_all.sh L12
cargo xtask devenv run bash spikes/linux-webkitgtk-host/harness/env.sh bash harness/run_all.sh L13   # loads accounts.google.com once
```

How the scripts work:

- **`env.sh`** points `CARGO_TARGET_DIR` at the spike's own `target/` and changes into the spike directory.
- **Each gate script** (`harness/gate_lN.py`, Python standard library plus `gi`):
  1. starts its own Xvfb, session bus, AT-SPI bus and local HTTP/HTTPS servers;
  2. generates a throwaway CA under the run directory (`harness/make-certs.sh`);
  3. drives the app;
  4. writes `docs/architecture/feasibility/<gate>/result.json`.
- **Run directories:** `runs/` (gitignored) keeps each run's logs, event streams and profiles.
- **Exit status:** a gate's process exits 0 even when a check fails, so read `all_checks_passed` and the `FAIL` lines. `run_all.sh` prints both.
- **`L11_SERIES=1`** reproduces the Find-Elements variant of the smoke suite.

Prototype layout:

- `src/`: the host, Rust.
- `chrome/`: the bundled chrome page.
- `overlay/`: the overlay page, served through `vietbrowser:`.
- `probes/`: content probe pages.
- `harness/`: servers, gates, helpers.
