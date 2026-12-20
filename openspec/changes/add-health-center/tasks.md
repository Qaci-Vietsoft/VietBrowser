# Tasks

**Status tags** (as in `establish-chromium-fork`):
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or change the project does not have yet. A deferred task is never reported as passed.

**Evidence:**
- A scenario counts as verified only by a test, or a recorded manual procedure, run on the platform it names.
- Tests carry `covers: <capability>/<requirement-slug>#<scenario-slug>` comments.
- Results and timings of every build, test and measure go in `docs/architecture/fork-gates.md`, under a heading for this change, newest first.
- Linux is the development platform. The Windows 11 VM is the Windows platform. macOS waits for decision 0.4(a).

## 0. Decisions

- [ ] 0.1 `OWNER` Record in this change's design (D11, D6, D4) the owner's and design owner's answers. Verify that the design states each answer with its date, and that undecided items stay marked [P]. The questions:
  - the Health icon: Lucide `activity` in the pack's style, or another;
  - whether the Health button is pinned by default, next to the Privacy Center button of `add-privacy-center`;
  - the disk thresholds of D6;
  - the budgets of D4.

## 1. Entry point, panel shell and alert

- [x] 1.1 `READY` Add the overlay feature `kVietBrowserHealthCenter`, the action `kActionShowVietBrowserHealth`, the command `IDC_VIETBROWSER_HEALTH`, the app-menu item, and the bubble host and WebUI configurations (`chrome://vietbrowser-health` and the panel's top-chrome host), as one new patch in the pattern of patch 0036. Pin the action by default in `frame/frame_defaults.cc`. Verify with browser tests:
  - `health-center/health-button-in-the-toolbar#opening-from-the-toolbar`, `#unpinned-button` and `#closing-with-the-keyboard`;
  - the patch applies cleanly with `fork/scripts/apply.py --check`, every other patch still checks on its own, and the patch is listed in `fork/patches/series`.
- [x] 1.2 `BLOCKED: 1.1` Set the Local State default of `performance_tuning.intervention_notification.enabled` to false while the feature is on (D6), through the overlay's pref hook or, if that hook does not reach Local State, a one-line patch (done without either: D6). Confirm the two [A] of D6. Verify with browser tests:
  - `health-center/alert-on-the-button#a-background-tab-becomes-heavy`, using `PerformanceDetectionManager`'s test hooks to drive an unhealthy status (the status hook is patch 0040);
  - `#the-user-looks`;
  - Chromium's own alert button does not appear.
- [x] 1.3 `BLOCKED: 1.1` Add the Health icon chosen in 0.1 (or the proposed one until then) as a vector icon with its source and licence noted. Add the alert mark. Verify that the brand check (`fork/scripts/brand.py check`) passes, and capture the toolbar in light and dark mode.

## 2. Measurements

- [x] 2.1 `BLOCKED: 1.1` Write `health/metrics_source.{h,cc}`, the one adapter over resource attribution, the Task Manager observer, `CpuProbe`, `SysInfo` and the battery sampler (D3). It starts on the first viewer and stops within 2 s of the last one leaving (D4) (the network speed needed patch 0041, and the time left the device's battery monitor: D3; the panel draws the values in task 4.1, and the time left is checked on Windows in task 6.2). Verify with unit tests on fake sources:
  - each value maps to the right field;
  - each process is counted once;
  - an absent battery is reported as absent, not zero.

  Verify with browser tests:
  - `resource-monitoring/fresh-values-while-open-none-while-closed#panel-closed`;
  - `values-for-the-browser#download-in-progress`, against a local test server;
  - `platform-support#a-value-the-platform-cannot-provide`.
- [x] 2.2 `BLOCKED: 2.1` Rank the heaviest tabs and extensions, and group incognito tabs and other profiles (D12) (the tests read the rows the panel and the page receive; task 4.1 draws them, with the order toggle and the words "2 tab ẩn danh"). Verify with browser tests:
  - `resource-monitoring/heaviest-tabs-and-extensions#a-cpu-heavy-page`, with a local test page that loops;
  - `#an-extension-with-a-background-page`, with a test extension;
  - `health-center/incognito-and-other-profiles-stay-private#incognito-tabs-open`.
- [x] 2.3 `BLOCKED: 2.1` Compute the status line from the four inputs of D6 (patch 0042 adds the memory-pressure tag; on Linux the pressure is simulated, since Chromium has no evaluator there; the real memory-pressure and battery inputs are checked on Windows in task 6.2). Verify:
  - unit tests for each input and level;
  - `health-center/status-line-in-plain-words#low-memory-on-the-computer` and `#nothing-wrong`, with a simulated memory-pressure level.

## 3. Actions

- [x] 3.1 `BLOCKED: 2.1` Sleep one tab, and sleep inactive tabs with a preview, through `DiscardPage` and the cannot-discard reasons (D7). Write the reason texts (the tests read the rows and send the requests the panel and the page will; task 4.1 draws the buttons, the reasons and the result). Verify with browser tests:
  - `resource-optimization/put-a-tab-to-sleep#sleeping-a-heavy-tab`;
  - `protected-tabs-are-not-put-to-sleep#tab-playing-audio` and `#sleeping-all-inactive-tabs-skips-a-form`;
  - `sleep-inactive-tabs-with-a-preview#preview-and-result`.
- [x] 3.2 `READY` Write the duplicate finder and the choice of the tab to keep (D8) (a pure function, `health/duplicate_tabs`; task 3.3 reads the tab strips into it and closes the tabs). Verify with unit tests on tab-strip fixtures:
  - exact-URL grouping including the fragment;
  - pinned tabs kept;
  - internal pages ignored.
- [x] 3.3 `BLOCKED: 3.2, 1.1` Close duplicates through the normal close path, with undo from the tab-restore entries (the tests send the requests the panel will; task 4.1 draws the button and the Undo notice). Verify with browser tests:
  - `resource-optimization/close-duplicate-tabs#same-page-open-three-times` and `#different-fragments-are-not-duplicates`, and `undo-closing-duplicates#undo`;
  - a page with a "leave site?" handler stops its own close.
- [x] 3.4 `BLOCKED: 1.1` Cache size and clearing (D9), and the Memory Saver and Energy Saver switches (D10) (the tests send the requests the panel will; task 4.1 draws the button, its confirmation and the switches). Verify with browser tests:
  - `resource-optimization/clear-cached-files-keeping-sign-ins#clearing-keeps-the-user-signed-in`, with a test cookie, a history entry and a cached resource;
  - `memory-saver-and-energy-saver-switches#switch-and-settings-agree` and `#managed-by-policy`;
  - `actions-stay-inside-the-browser#no-action-on-other-applications`, by listing changed files outside the profile and cache folders before and after.

## 4. Panel and page

- [x] 4.1 `BLOCKED: 2.2, 3.1` Build the panel and the page (D2, D5): plain WebUI, the VietSoft tokens and components, strings in the overlay catalog in Vietnamese and English, and a CSP with no connections (the D5 mockup's "Close" on a tab row and "Off" on an extension row are not built: no scenario covers them, and the owner decides; see D5). Verify with browser tests:
  - `health-center/full-health-page#opening-the-page`;
  - `health-center/language-and-accessibility#vietnamese-number-format`;
  - `health-center/no-network-request-and-no-web-access#traffic-while-open`, against the request recorder;
  - `resource-monitoring/nothing-kept-nothing-sent#reopening-after-a-restart`, by restarting the browser in the test and checking the profile folder for new files;
  - a web page cannot open `chrome://vietbrowser-health`;
  - the scenarios of tasks 2.1, 2.2 and 3.1 again, on the drawn panel and page: the values shown, the CPU order chosen with the toggle, the row "2 tab ẩn danh", the "Cho ngủ" button and the reason "Đang phát âm thanh" in its place, "Cho 7 tab không dùng ngủ" with "khoảng 1,2 GB", and the memory freed after it, "Đóng 2 tab trùng", then "Đã đóng 2 tab. Hoàn tác" for 10 seconds, "Xóa tệp lưu tạm" with its size and a confirmation that names what is kept, and the two switches, with "Do tổ chức của bạn quản lý" under a switch a policy sets.
- [x] 4.2 `BLOCKED: 4.1` Check the accessibility of the panel and the page with Chromium's accessibility tree dump: keyboard order, names, live-region announcements, dark mode and 200% text. Verify `health-center/language-and-accessibility#keyboard-only`, recording the tree in `fork-gates.md`. (200% text: the page at 200% page zoom and the panel at 200% display scale, as Chromium keeps chrome:// pages at its default font size; see D5)
- [x] 4.3 `READY` Simplify the panel and the page after the owner's review of 2026-12-21 (D5): one card per resource with a drawn icon, its value, the browser's share and the action or switch that helps; no summary line; actions only when they can be done; sort by the list's column headings; on the page, one table of tabs and extensions, the window column only with more than one window, the other parts as one row, and graphics memory and network once each. Update the user pages and the captures. Verify with browser tests:
  - `health-center/one-card-per-resource#each-value-once`;
  - `health-center/each-action-where-it-helps#actions-on-their-cards` and `#nothing-to-do`;
  - `health-center/full-health-page#opening-the-page` and `#one-window-no-extension`;
  - the scenarios of task 4.1 and `health-center/language-and-accessibility#keyboard-only` again, on the new panel and page, with no text below the contrast minimum in light and dark.

## 5. Docs

- [x] 5.1 `BLOCKED: 4.1` Add the roadmap row (next free number, V1 [P]) and a capability-map row. Write a short user page in Vietnamese and English on what the Health panel shows, and that it keeps and sends nothing. Verify that the links resolve, and that `openspec validate add-health-center` passes. (roadmap row 33 and node HC; capability-map row in area D; `docs/help/health.en.md` and `health.vi.md`; links checked by script, 2026-12-16)

## 6. Integration and release platforms

- [x] 6.1 `BLOCKED: 4.1` On Linux, run `vietbrowser_unittests` and the full `vietbrowser_browser_tests`. Verify that every test passes, none is newly skipped, and the numbers and times are recorded. (2026-12-17: 156 of 156 unit tests in 0.9 s; 283 browser tests and 8 `PRE_` steps, none failed, skipped or disabled, in 160.7 s; recorded in `fork-gates.md`)
- [x] 6.2 `BLOCKED: 6.1` On the Windows 11 VM, run the same tests, then the traffic test with the panel and page open for 60 s. Verify on Windows:
  - the values of `resource-monitoring/values-for-the-computer#laptop-on-battery`. The VM has no battery, so record `#desktop-without-a-battery` on Windows and the battery scenario as not run;
  - no new connection.
  - (2026-12-17: the first Windows run found a crash when the panel closed before the first page reading, now fixed with a test, and 4 test faults of Windows. After the fixes: 155 of 155 unit tests in 33 s and 280 browser tests in 659 s on Windows, none failed, skipped or disabled; Linux again 156 and 284. No battery: no value and no Energy Saver switch. No TCP connection while open; the one mDNS endpoint is the browser's own, seen without Health too. Real memory pressure gave "Hơi chậm" and "Đang quá tải". The battery scenario is not run. Recorded in `fork-gates.md`)
- [x] 6.3 `BLOCKED: 6.2` Measure the D4 budgets on the Windows 11 VM, 20 runs each, and record them as indicative, with the machine and date. Verify `resource-monitoring/measured-cost-within-budget#cpu-cost-while-open`, or record the miss with its numbers. (2026-12-17, Windows 11 VM, 8 processors, 16 GB, medians of 20: panel visible 62 ms warm; first values 65 ms, all values 2.07 s; added CPU while open 0.58% of one core, so `#cpu-cost-while-open` is met. The panel's renderer misses the 50 MB budget at first values, 54.8 MB, and meets it after 60 s, 41.8 MB; the miss is recorded and left open. Recorded in `fork-gates.md` and design D4)
- [ ] 6.4 `OWNER` Show the owner captures of the panel and the page, in Vietnamese and English, light and dark. Record the review and any wording changes. Verify that the review is recorded in `fork-gates.md`.
- [ ] 6.5 `DEFERRED: 0.4(a) (a Mac)` On macOS, run the tests, the battery scenario on a laptop, and the D4 measures. Verify on macOS:
  - `resource-monitoring/values-for-the-computer#laptop-on-battery`;
  - `platform-support`.
