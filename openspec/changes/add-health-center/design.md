# Design

## Context

See proposal.md for why, and the three specs for the requirements. Tags:
- [V]: verified in the Chromium 156.0.8078.149 checkout or in a cited source on 2026-12-16;
- [A]: an assumption, to be checked by the task named;
- [P]: a proposed value, for owner review.

**What Chromium 156 already has** [V]:

| Need | Chromium piece | Path | Notes |
|---|---|---|---|
| Per-tab CPU and memory | Resource attribution: `QueryBuilder`, `ScopedResourceUsageQuery`, `CpuProportionTracker` | `components/performance_manager/public/resource_attribution/` | Splits a shared renderer process between its pages. Chromium's hover-card memory and its CPU health tracker use it |
| Extensions, GPU process, browser totals, network speed, GPU memory | Task Manager model: `TaskManagerInterface`, `TaskManagerObserver` | `chrome/browser/task_manager/` | Usable as a library: the `processes` extension API already observes it. Network numbers update only while an observer is registered |
| Computer CPU | `system_cpu::CpuProbe` | `components/system_cpu/cpu_probe.h` | Windows, macOS and Linux implementations |
| Computer memory and disk | `base::SysInfo` | `base/system/sys_info.h` | `AmountOfAvailablePhysicalMemory`, `AmountOfFreeDiskSpace`, `AmountOfTotalDiskSpace` |
| Battery | `BatteryStateSampler`, `BatterySaverModeManager` | `base/power_monitor/`, `chrome/browser/performance_manager/public/user_tuning/` | Windows and macOS only; Linux reports no battery |
| Heavy-tab check | `PerformanceDetectionManager` (CPU, memory, network; healthy, degraded, unhealthy) | same `user_tuning/` folder | Always created on desktop. Its toolbar alert is `PerformanceInterventionButtonController`, shown when `performance_tuning.intervention_notification.enabled` is true (the default) |
| Putting a tab to sleep | `user_tuning::DiscardPage`, `GetCannotDiscardReasonsForPageNode` | `user_tuning/user_tuning_utils.h` | What `chrome://discards` uses. Reasons include audible, capturing, form interaction, PDF, pinned, active, DevTools, extension-protected and others |
| Memory Saver, Energy Saver | Local State prefs `performance_tuning.high_efficiency_mode.state` and `performance_tuning.battery_saver_mode.state` | `components/performance_manager/public/user_tuning/prefs.h` | The same prefs as Settings > Performance |
| Cache size and clearing | `CacheCounter`; `content::BrowsingDataRemover` with `DATA_TYPE_CACHE` | `chrome/browser/browsing_data/counters/`, `content/public/browser/browsing_data_remover.h` | |
| A bubble anchored to a toolbar button | `WebUIBubbleManager`, `DefaultTopChromeWebUIConfig` | `chrome/browser/ui/views/bubble/`, `chrome/browser/ui/webui/top_chrome/` | Used by Tab Search. Not preloaded unless the configuration asks (`IsPreloadable()` is false by default) |

**What Chromium 156 does not have** [V]:
- **Duplicate tabs.** The desktop tab declutter feature is gone. `kTabStripDeclutter` now only changes how the tab strip looks. Only UMA metrics count duplicates (`TabStatsTracker::ReportTabDuplicateMetrics`, with and without the `#` fragment).
- **GPU use.** The Task Manager shows GPU memory, not GPU use.
- **Network speed for the whole computer.**

**What the overlay already has:**
- the pattern of patch 0036 for a toolbar action, a command id and a WebUI configuration;
- the pinned-action defaults in `frame/frame_defaults.cc`;
- the strings catalog;
- the VietSoft tokens, and the plain-WebUI approach of the summary panel (`add-ai-page-summary` task 3.1).

No fork patch touches `performance_manager`, `task_manager` or the toolbar container.

## Goals / Non-Goals

**Goals:**
- One button, one panel and one page that answer "is the browser slowing my computer, and what can I do?" in plain Vietnamese.
- Reuse Chromium's measurements and actions; add only what is missing (duplicate tabs, the status line, the UI).
- No cost while closed, a measured budget while open, nothing stored, nothing sent.
- Windows and macOS first. Linux builds and tests it as the development platform.

**Non-Goals:**
- Anything outside VietBrowser's own data or processes: system cleanup, other apps' memory, other apps' process lists.
- Limits that change how pages run (Opera GX's RAM, CPU and network limiters). Those are Future, after a study of what they break.
- Replacing Chromium's Task Manager, `chrome://discards` or Settings > Performance. They stay, and the page links to them.

## Decisions

### D1. Entry point: a pinned toolbar action that opens a bubble

**Choice:**
- A new action, `kActionShowVietBrowserHealth`, with the command `IDC_VIETBROWSER_HEALTH`, added as in patch 0036.
- It is pinnable, and pinned by default by appending to the `toolbar.pinned_actions` default in `frame/frame_defaults.cc`.
- It is also in the app menu under "Công cụ khác" ("More tools").
- Pressing it opens the Health panel, a WebUI bubble anchored to the button. The panel's "Xem chi tiết" ("See details") opens `chrome://vietbrowser-health` in a new tab.

**Alternatives:**

| Option | Why not |
|---|---|
| A side panel | It takes page width for as long as it is open. A status check is a glance. Edge and Chrome both use a flyout anchored to a button for this |
| An icon inside the address bar | That area is for the current page. Health is about the whole browser |
| Settings only | Not found by the users who need it. That is the problem the proposal describes |

### D2. Panel and page technology

- **The panel:** a `DefaultTopChromeWebUIConfig` hosted by `WebUIBubbleManager`, as Tab Search is. `IsPreloadable()` stays false, so no renderer exists until the first press.
- **The page:** a plain `DefaultWebUIConfig`.
- **The panel's holder** [V, task 1.1]: Chromium's `WebUIContentsWrapperT` accepts only WebUI names listed in its histograms (`tools/metrics`), so the overlay gives the panel its own specialization of it (`health/health_panel_contents_wrapper.h`), as Chromium's own bubble tests do. No patch touches the histograms.
- **Unpinned button** [V, task 1.1]: when the panel is opened from the app menu while the button is unpinned, the button is shown in the toolbar while the panel is open, and the panel is anchored to it, as Chromium does for Chrome Labs.
- **Both:**
  - plain JavaScript with `chrome.send` and `cr.webUIListenerCallback`, like the summary panel. No Lit or Mojo, for the reasons recorded in `add-ai-page-summary` task 3.1;
  - the VietSoft tokens and components;
  - a Content Security Policy with no connections;
  - strings from the overlay catalog.

**[V, task 4.1] Found while building it:**
- **Shared code.** The panel and the page share `shared.js` (the status line, the value cards, the rows and the quick actions) and `format.js` (numbers).
- **Words with a count** ("2 tab ẩn danh", "Cho 7 tab không dùng ngủ") come through Chromium's `PluralStringHandler`, as Settings does: eight plural messages.
- **The status line on the page** too: `HealthStatusHandler` serves `getStatus` and `status-changed` to both.
- **Numbers** use `Intl.NumberFormat` in the interface's language: "2,5 GB" and "3,5%" in Vietnamese, "2.5 GB" in English. Sizes step by 1024, as the Task Manager does. A space that does not break keeps a number with its unit, so "62,7 GB" never splits across lines.
- **No site icons.** The CSP has `img-src 'none'`, and the rows carry no address (D12), so rows show titles only.
- **The switch.** The VietSoft pack has no switch: the panel's follows Settings', a button with `role="switch"` and `aria-checked`, whose knob moves, so that its state is not shown by colour alone.
- **The test binary** allows a test 90 s, not Chromium's 45 s, unless `--test-launcher-timeout` says otherwise, for the 60-second traffic scenario (`test/browser_tests_main.cc`, a copy of Chromium's test main with that one change).

### D3. Where each value comes from

| Value | Source | Windows | macOS | Linux (dev) |
|---|---|---|---|---|
| Per-tab CPU % and memory | Resource attribution, one `ScopedResourceUsageQuery` over page contexts while open, CPU through `CpuProportionTracker` | yes | yes | yes |
| Extensions, GPU process, network service, other helpers | Task Manager observer: refresh 2 s; CPU, memory footprint, network, GPU memory | yes | yes | yes |
| Browser CPU, memory, graphics memory | Sum of Task Manager processes, each process once | yes | yes | yes |
| Browser network speed, download and upload | The network service's counters of bytes received and sent, read every 2 s (patch 0041) [V, task 2.1] | yes | yes | yes |
| Browser graphics memory | Task Manager GPU memory | yes | yes | yes |
| Computer CPU | `CpuProbe` | yes | yes | yes |
| Computer memory, free disk | `SysInfo`; the disk is the volume holding the user data folder, which holds every profile | yes | yes | yes |
| Battery level, charging, time left | `BatteryStateSampler` observer; the time left from the device service's battery monitor [V, task 2.1] | yes | yes | hidden |
| Computer GPU use | Future: PDH "GPU Engine" counters (Windows 10 1709+, WDDM 2.0) | Future | no public API [V]; not offered | no |
| Computer network speed | Future: `GetIfTable2` octet counters; `sysctl NET_RT_IFLIST2` (64-bit) | Future | Future | Future |

**Why two sources for tabs and processes:**
- Resource attribution splits a shared renderer between its pages. The Task Manager would show one row for all of them.
- The Task Manager is the only source for extensions, the GPU process and network speed.

Each column of the UI has one source, so two numbers that disagree are never shown side by side.

**Upstream churn:** all Chromium calls go through one adapter, `health/metrics_source.{h,cc}`. A rebase that changes these APIs touches one file. Gate F3 reports it.

**Found while building it** (task 2.1):
- [V, task 2.1] **Network speed.** The Task Manager cannot give the browser's current speed. The network service reports a request's bytes only when the request completes (`URLLoader::NotifyCompleted`), and only for requests created while the Task Manager was open. A large download in progress would show 0. The network service already counts every byte its sockets receive (`net::activity_monitor`, read by the network quality estimator). Patch 0041 counts the bytes sent in the same way, where Chromium logs each send, and adds `NetworkService.GetNetworkActivity`, which returns both totals. The hub reads them every 2 s and turns the difference into a speed. The speed covers all of the browser's traffic, every profile included, as one number. The Task Manager's network use of each task stays, for the rows of task 2.2.
- [V, task 2.1] **Time left.** The battery sampler gives the level and the power source, not the time left. On Windows and macOS the adapter asks the device service's battery monitor, the one behind the web's Battery Status API. It asks only once the sampler has found a battery: with none, the monitor reports a full battery that is charging. The code is not built on Linux; it is checked on Windows in task 6.2, where the VM has no battery, and on a Mac laptop in task 6.5.
- [V, task 2.1] **One CPU scale.** The Task Manager gives a process's CPU as a percent of one core. The panel shows the browser's and each tab's CPU as a percent of the whole computer, like the computer's own value from `CpuProbe`, so that they can be compared. The adapter divides by the number of cores, as Chromium's heavy-tab check does for pages.
- [V, task 2.1] **Viewers follow visibility.** The bubble keeps a closed panel's page for 30 s, to reopen it faster (`WebUIBubbleManager`). So the panel or the page is a viewer while its contents are visible, not while they exist. The same rule stops the measuring for a page in a background tab.
- [V, task 2.1] **Order of the values.** Memory, disk and battery come at once. The CPU, the network speed and the browser's values come with the Task Manager's first refresh, once its background calculations are done. Measured on the Linux development build: the first values 0.34 s after the click, all of them 2.34 s after it.
- [V, task 2.1] **Reopening.** A panel reopened within those 30 s reuses its page, which stays hidden until it asks to be shown. Task 1.1 asked only once, when the page loaded, so the panel did not reappear. The page now asks again each time it becomes visible, and redraws its status line first, as Chromium's Tab Search does.
- [V, task 2.1] **Testable without Chromium.** The adapter is the only file that calls Chromium's sources. `metrics_hub` decides when to read them, and `health_values` builds the values. Neither calls a Chromium source, so unit tests run them on a fake source.

**Found while building it** (task 2.2):
- [V, task 2.2] **Extensions are found by their process.** A Manifest V3 extension runs a service worker, which the Task Manager lists as a worker, not as an extension. The adapter asks Chromium's `ProcessMap` which extension each renderer process runs. Chromium's own extensions, such as the PDF viewer, count as the browser and get no row. A tab that shows an extension's page stays a tab.
- [V, task 2.2] **Each viewer gets its own profile's rows.** The hub measures once for every window. Each panel or page then builds the rows its profile may see: its tabs with their titles, and its extensions; incognito tabs as one row of counts and totals; each other profile as one row with its name, its tab and extension counts, and the totals of both. An incognito tab's title is never read. A panel opened from an incognito window shows its original profile's tabs, and the incognito tabs as one row like any other window.
- [V, task 2.2] **Both orders at once.** The panel receives its five heaviest rows by memory and by CPU, so the order toggle of task 4.1 needs no request; the page receives every row and sorts its own tables. A row without the chosen value yet, such as CPU before the second reading, comes last.
- [V, task 2.2] **One scale for tabs and extensions.** A tab's CPU is its share from resource attribution, an extension's that of its process; both are a percent of the whole computer. Measured on the Linux development build: a page that keeps one core busy reads 4.17% on a 24-core computer, which is one core.
- [V, task 6.2] **A viewer that leaves at once.** On Windows a panel can close before the pages' first CPU reading comes back. Stopping Chromium's CPU tracker before it has a first reading fails a CHECK (`CPUProportionTracker::Stop`), so closing the panel crashed the browser in 3 Windows tests. The adapter now stops the tracker only when it is tracking. A test adds and removes a viewer in the same task, then a new viewer gets values; it crashes without the fix on Linux too.
- [V, task 6.2] **No battery on the Windows VM.** Windows' battery sampler reports 0 batteries and external power there, so no battery value and no Energy Saver switch are shown. The battery scenario itself waits for a laptop (task 6.5).

### D4. Sampling policy and budgets

**Sampling:**
- Sampling starts when the panel opens or the page becomes visible, and stops within 2 s of the panel closing or the page being hidden.
- Nothing is sampled while closed. Chromium's own `PerformanceDetectionManager` keeps running as in Chrome; the status dot (D6) only observes it. [V, task 2.3] The one exception is the status's free disk space, read every 5 minutes (D6).
- The update interval is 2 s [P]. Chrome's Task Manager uses 1 s; 2 s halves the cost and still reads as live.
- Nothing is written to disk. The page's short trend line (the last 5 minutes) lives in the page's memory and is lost when it closes.

**Budgets** [P]. They are measured in task 6.3 on the Windows 11 VM and recorded as indicative until reference machines exist (`add-performance-baseline`):

| Measure | Budget |
|---|---|
| Panel visible after the button is pressed (warm) | ≤ 500 ms median of 20 |
| First values shown | ≤ 2.5 s |
| Added browser CPU while the panel is open, averaged over 60 s | ≤ 1% of one core |
| Added CPU while closed | none measurable; the test asserts that no sampler runs |
| Memory of the panel's renderer | recorded; ≤ 50 MB private footprint |

[V, task 6.3] **Measured on the Windows 11 VM, 2026-12-17, medians of 20** (indicative; details in `fork-gates.md`):
- Panel visible, warm: 62 ms. First values: 65 ms; all values: 2.07 s, which follows from the 2 s interval.
- Added CPU while open: 0.58% of one core (0.43–0.75%).
- The panel's renderer: 54.8 MB at first values, which **misses** the 50 MB budget; 41.8 MB after 60 s open, which meets it. The panel's own files are about 40 KB, so most of this is a renderer process's own cost. The budget is left as written. Whether it should apply after a settling time, or the renderer should be made smaller, is open.

### D5. What the panel shows (UI)

**Panel**, 380 dip wide. Labels are in English here; the Vietnamese strings are in the table below. This is the layout after the owner's review of 2026-12-21 (task 4.3); what it replaced is in the note after the page.

```
+----------------------------------------------+
| Browser health                          [x]  |
| ((v) Running smoothly)                       |
|     (the cause, only when not smooth)        |
+----------------------------------------------+
| [ Close 2 duplicate tabs ]   only with some  |
| +------------------------------------------+ |
| | [ic] Memory                  6.2 / 8 GB  | |
| |      Browser 2.1 GB                      | |
| |      [ Sleep 7 inactive tabs  ~1.2 GB ]  | |
| |      Memory Saver                  [on]  | |
| +------------------------------------------+ |
| | [ic] CPU                            12%  | |
| |      Browser 4%                          | |
| +------------------------------------------+ |
| | [ic] Disk                    48 GB free  | |
| |      [ Clear cached files  ~840 MB ]     | |
| +------------------------------------------+ |
| | [ic] Battery              64%, charging  | |
| |      Energy Saver                 [off]  | |
| +------------------------------------------+ |
+----------------------------------------------+
| Heaviest tabs and extensions                 |
|                      Memory v   CPU          |
| Video - YouTube        820 MB   18% [Sleep]  |
| Facebook               390 MB    1% playing  |
| Extension: Foo         120 MB    0%          |
| 2 incognito tabs       300 MB                |
+----------------------------------------------+
| See details >                                |
+----------------------------------------------+
```

**Layout and behaviour:**
- **One card per resource,** each with a drawn icon, its name, the computer's value, and VietBrowser's share on one line where the browser has one. The action or switch that helps sits on its card: sleeping inactive tabs and Memory Saver on memory, clearing cached files on disk, Energy Saver on battery. The battery card shows only on a computer with a battery.
- **Each value once.** No sentence repeats a card's value, and "Computer" is not written on every card: the main value is the computer's, and the browser's line says "Browser".
- **Only what can be done.** "Sleep N inactive tabs" shows only while a tab can sleep, and "Close N duplicate tabs" only while there are duplicates, above the cards. No disabled button stands in for a status. A result ("Freed about 1.1 GB", "Closed 2 tabs. Undo") stays in view after its button goes.
- **The heaviest list** shows the top 5 tabs and extensions. Its column headings, "Memory" and "CPU", are the sort buttons: memory, the default, or CPU.
- A row whose tab cannot sleep shows the reason, such as "đang phát âm thanh" ("playing audio"), instead of a button. The visible tab never offers "Sleep".
- Each action shows its effect before it runs (the count and an estimate), and a short result after ("Đã giải phóng khoảng 1,1 GB", "Freed about 1.1 GB").

**Page** (`chrome://vietbrowser-health`). Sections from top to bottom:
1. the status line;
2. the panel's suggestion and cards, in one row, each card with its 5-minute trend line. The page adds a network card (download and upload, each once) and, on the memory card, the browser's graphics memory;
3. one table, "Tab và tiện ích" ("Tabs and extensions"): name, memory, CPU, network, and "Sleep" or the reason the tab cannot sleep. It is sortable and lists every tab and extension of this profile. The window column shows only when the profile has more than one window. Incognito tabs, other profiles and "Các phần khác của trình duyệt" ("Other parts of the browser", every other process together) are one row each at the end;
4. links:
   - "Trình quản lý tác vụ" (Task Manager), which also breaks the other parts down by process;
   - "Cài đặt hiệu suất" (Settings > Performance);
   - "Xóa dữ liệu duyệt web" (Delete browsing data).

**[V, task 4.3] The owner's review of 2026-12-21.** The owner found the panel and the page full of repeated content and asked for a design that is easy to understand and to use, pointing to a system cleaner's overview as an example: one card per resource, with its value and its action. Changed from the first build (task 4.1):
- **The summary line** "VietBrowser uses 2.1 GB, 27% of memory" is gone: it repeated the memory card.
- **"Computer" and "Browser" on every card:** now only the browser's line is labelled.
- **Disabled buttons as status** ("No tab can sleep now", "No duplicate tabs"): gone. The action shows only when it can be done.
- **The actions** moved from a list under the cards onto the card each one helps. "Close duplicates" sits above the cards when there are some.
- **The sort toggle** above the list became the list's column headings, which also label the values.
- **The page's state column** read "Active" next to a "Sleep" button. It is merged with the action column.
- **The window column** ("Window 1") showed even with one window. It now shows only with more than one.
- **The empty extensions section** ("No extensions") is gone: extensions are rows of the one table.
- **The table of other parts by process** (main, GPU, network service, others) is one row. The Task Manager link gives the breakdown.
- **The network card's main value** repeated its download line. It now shows download and upload, each once.
- **The graphics memory card** became a line on the memory card.

**Strings** (Vietnamese first; English in the English UI):

| Key | Tiếng Việt | English |
|---|---|---|
| Title | Sức khỏe trình duyệt | Browser health |
| Healthy | Ổn định | Running smoothly |
| Degraded | Hơi chậm | A little slow |
| Unhealthy | Đang quá tải | Overloaded |
| Sleep | Cho ngủ | Sleep |
| Sleep inactive | Cho %d tab không dùng ngủ | Sleep %d inactive tabs |
| Close duplicates | Đóng %d tab trùng | Close %d duplicate tabs |
| Clear cache | Xóa tệp lưu tạm | Clear cached files |
| Undo | Hoàn tác | Undo |
| Memory Saver / Energy Saver | Tiết kiệm bộ nhớ / Tiết kiệm pin | Memory Saver / Energy Saver |

The wording is reviewed by the owner in task 6.4, with captures.

**[V, task 4.1] As built:**
- **Panel cards:** memory, CPU, disk, and battery when the computer has one, one under another in the 380 dip panel, each value beside its name. On the page they stand side by side. Graphics memory and network are on the page only.
- **[V, task 4.3] Found in the desktop review** (2026-12-21): the status pill's mark was drawn in the pill's own colour and could not be seen. It is now a disc in the pill's text colour, and `HealthStatusInputsTest.NothingWrong` checks that it differs from the pill. On the page, "Đóng 1 tab trùng" stretched across the whole width; it is now as wide as its words.
- **The page's table** gives each tab's window by number ("Cửa sổ 2"), numbering the profile's windows in the order Chromium lists them, when the profile has more than one window (task 4.3).
- **Other parts of the browser:** the browser still measures four kinds (the main process, graphics (GPU), the network service and helpers, and the rest). Since task 4.3, the page adds them into one row with their number of processes, memory and CPU.
- **Extensions:** since task 4.3, rows of the one table, named "Tiện ích: <name>", as in the panel.
- **Trend lines** hold 150 points, 5 minutes at one point every 2 s, drawn from the right; memory is drawn as a share of the computer's memory.
- **A long reason** ("Đang mở công cụ cho nhà phát triển") wraps in its column, and the row's name keeps at least 96 px.
- **A tab that could not sleep** after "Cho ngủ", such as one that started playing sound, keeps its button.
- **Not built:** the first mockup's "Close" on a tab row (on hover and in the row's menu) and "[Off]" on an extension row. No spec scenario or task covers them, and "Off" needs Chromium's extension-management checks; the owner decides whether they are added (question of 2026-12-17).

**Accessibility:**
- every control is reachable by keyboard, in order, and Esc closes the panel;
- the values have text labels, and colour never carries meaning alone;
- status changes are announced through a polite live region at most once every 10 s;
- dark mode and 200% text are supported;
- the trend lines are decorative, with values in text beside them.

**[V, task 4.2] Found when checking it:**
- **"200% text" for each surface.** Chromium keeps every chrome:// page at its default font size whatever Settings' font size says (`ChromeContentBrowserClientWebUiPart`), and keeps its toolbar bubbles at 100% zoom (`TopChromeWebUIController`).
  - The page therefore grows with page zoom (Ctrl and +, or Settings > Appearance > Page zoom), as Chromium's own pages do. It was checked at 200%.
  - The panel grows with the system's display scale, as the toolbar does. It was checked at 200%.
  - Neither follows Settings' font size; the owner can ask for that as a change.
- **The panel stays on the screen.** At 200% display scale on a 2560 x 1720 screen (1280 x 860 dip), the panel ran 86 dip past the bottom of the screen, with "Xem chi tiết" out of sight. The same happens at 100% on a 1366 x 768 screen.
  - The cause: Chromium's bubble holds itself to the whole work area, not to the room under the button.
  - The fix: the browser now gives the panel the room from its top to the bottom of the work area, 240 dip at least. The header and the footer stay in view, and the middle scrolls.
- **Names read once.** The close button is named by its title only, so it is not read twice. The sort arrow on the page is drawn, not read; `aria-sort` gives the order. The page's tables are named by their headings.
- **Nothing empty to land on.** A card's empty line and an empty list of incognito and other-profile rows are hidden.
- **Icons are decorative** (`aria-hidden`); each card is a term and its values in the list of values (`dt` and `dd`), so a screen reader reads its label ("Bộ nhớ", "CPU", ...) before its value. The column headings of the panel's list are toggle buttons with `aria-pressed`, in a group named "Sắp xếp theo" ("Sort by").
- **A full 10 s between announcements.** A timer can fire a fraction of a millisecond early; the status line then waits the rest.

### D6. Status line and the alert dot

**The status:** the worst of four inputs.

| Input | Degraded | Unhealthy |
|---|---|---|
| `PerformanceDetectionManager` for CPU, memory and network | its `kDegraded` | its `kUnhealthy` |
| Chromium's memory pressure level | moderate | critical |
| Free space on the profile's disk [P] | under 5 GB | under 1 GB |
| Battery, when present and not charging | — | at or under 20%, Chromium's Energy Saver threshold |

The line names the cause in plain words, for example "Máy đang thiếu bộ nhớ" ("Your computer is low on memory") or "Một tab đang dùng nhiều CPU" ("A tab is using a lot of CPU").

**The dot:**
- A small dot on the Health button, in the pack's danger colour plus a tooltip, appears only for "unhealthy". It goes away when the status recovers or the user opens the panel.
- The dot does not need sampling: the four inputs are already computed or event-driven.
- [V, task 1.2] The dot is in the token vs-danger (#dc2626, the same in both themes), whose use in the pack is the dot on a notification icon, ringed in the toolbar's colour. `brand.py` writes it into `vietsoft_colors.h` as `kVietSoftDanger`.
- [V, task 1.2] Each window keeps its own dot: opening the panel in one window clears that window's dot. Once cleared, the dot comes back only after the status has recovered and become "unhealthy" again; a change while the panel is open counts as seen.
- [V, task 1.2] An unpinned button is shown in the toolbar while it has the dot, as Chromium's own alert button is, and goes when the dot goes. Pinning or unpinning keeps the dot.
- [V, task 1.2] Until task 2.3, the panel's status line uses the heavy-tab input alone. A CPU cause names a tab when the check reports that acting on tabs would help ("Một tab đang dùng nhiều CPU"), and the computer otherwise ("Máy tính đang dùng nhiều CPU").
- [V, task 2.3] **The four inputs.**
  - Memory pressure comes from Chromium's memory pressure listeners. Chromium names each listener with a value of the enum `MemoryPressureListenerTag`, so patch 0042 adds one, numbered 1000, far from Chromium's own. Chromium measures the pressure on Windows and macOS only; on Linux the input stays normal unless a test simulates it.
  - Free disk space has no event. It is read on a background thread when the first window opens, every 5 minutes [P] and when the panel opens. It is the only input read while the panel is closed, one system call each time; the panel's measurements of D4 still stop when it closes.
  - The battery comes from the battery sampler that Chromium already runs for Energy Saver, on Windows and macOS.
  - The computer's three inputs are followed once for all windows (`SystemStatus`). An input notifies the windows only when it crosses a threshold.
- [V, task 2.3] **The cause named on a tie:** memory pressure first, then the heavy-tab check (CPU, memory, network), then the disk, then the battery. Critical memory pressure usually comes with heavy tabs, and the computer's own shortage is the cause the spec names. The new causes read "Máy đang thiếu bộ nhớ" ("Your computer is low on memory"), "Ổ đĩa sắp đầy" ("Your disk is almost full") and "Pin sắp hết" ("Your battery is low").
- [V, task 6.2] **Real memory pressure on Windows.** Browser tests run without Chromium's memory pressure monitor, so it was checked with the built `chrome.exe` in the Windows 11 VM (16 GB), by taking memory in another process (`tools/windows-vm/guest/health_memory_pressure.py`). Windows' thresholds are 1000 MB free for moderate and 400 MB for critical, polled every 5 s. With 810 to 850 MB free the status read "Hơi chậm", "Máy đang thiếu bộ nhớ" 3.2 s later; below 400 MB it read "Đang quá tải" 20.2 s later, while Windows' paging moved the free memory between 300 and 1070 MB; 3.1 s after the memory was given back it read "Ổn định".

**Chromium's alert:** its separate toolbar alert is turned off by default, by setting the Local State default of `performance_tuning.intervention_notification.enabled` to false.
- [V, task 1.2] The overlay's pref-default hook covers profile prefs only, and Local State registers its defaults before the features are known. No patch is needed: when a normal window's Health action is made, the overlay changes the default with `PrefService::SetDefaultPrefValue`, as Chromium does for the glic hotkey. With the feature off the default stays true. The user can still turn the alert on in Settings > Performance.
- [V, task 1.2] `PerformanceDetectionManager` keeps computing with that pref off. Only `ShouldShowPerformanceInterventionNotification` reads the pref, and only Chromium's alert button and the settings page call it. A test also shows the heavy-tab check still reporting with the pref off.
- [V, task 1.2] Chromium has a test hook for the heavy-tab list but none for the status. Patch 0040 adds `NotifyStatusObserversForTesting` beside it. The hook only forwards to the private notifier, and only the overlay's tests call it.

**Why replace rather than keep both:** two buttons appearing for the same event teach users to ignore both. Edge has one Browser essentials button.

### D7. Sleep a tab, sleep inactive tabs

**One tab:** "Sleep" calls `DiscardPage` with the external reason and `ignore_min_time`. The tab stays in the strip and reloads when selected, as with Memory Saver.

**Protected tabs:** a tab that `GetCannotDiscardReasonsForPageNode` protects is never put to sleep. Its first reason is shown in words. Examples:
- playing audio;
- sharing the screen;
- unsaved form input;
- a video call;
- a PDF.

**Inactive tabs:** "Sleep inactive tabs" covers every background tab of this profile's normal windows that has no protection reason. Before it runs, the button shows the count and the estimated memory, the sum of those tabs' current memory.

**[V, task 3.1] Found while building it:**
- **The rules.** `GetCannotDiscardReasonsForPageNode` gives English words, and keeps every tab protected for 10 minutes after it was last seen. The Health Center asks `DiscardEligibilityPolicy::CanDiscard` itself: the rules of Memory Saver (`PROACTIVE`), without the 10 minutes, since here the user asks. So a tab that sends notifications, or that changed its title in the background (new mail), is protected too. The external reason that `DiscardPage` then uses skips every rule, so the check comes first, every time.
- **The words.** Chromium's 30 reasons become 16 states, each with its words in Vietnamese and English: for example "Đang phát âm thanh", "Đang dùng camera hoặc micrô", "Đang chia sẻ màn hình", "Có nội dung chưa lưu", "Tab đã ghim", "Đang ngủ". The first reason Chromium gives is the one shown. The owner reviews them in task 6.4.
- **A tab asleep keeps its row.** Chromium measures nothing for a tab without a renderer, so the adapter adds each tab asleep, or restored and not loaded, with 0 memory and 0% CPU.
- **A tab asleep gets a new id.** Discarding replaces the tab's contents, and its id with them; the row has the new id at the next update.
- **The result.** The memory freed is Chromium's own estimate at the discard, the figure Memory Saver shows. In the tests it equalled the preview's sum.
- **Reloading.** Chromium reloads a sleeping tab when it is selected in the window in use, as with Memory Saver.

### D8. Duplicate tabs

**What counts as a duplicate:**
- tabs of the same profile, in normal windows, across all windows;
- whose committed URLs are equal, including the `#` fragment;
- `http`, `https` and `file` URLs only; internal pages do not count.

Comparing the fragment as well is the cautious choice: on many web apps the fragment is the content (`mail.example.vn/#inbox` and `#sent`). Chromium's own duplicate metric reports both ways.

**Which tab stays** in each group:
1. the active tab of the active window, if it is in the group;
2. otherwise a pinned tab;
3. otherwise the most recently active tab.

Pinned tabs are never closed.

**Closing:**
- Tabs close through the normal close path, so a page's "leave site?" prompt can stop it. A protected tab (D7's reasons) is skipped and reported.
- After closing, the panel shows "Đã đóng %d tab. Hoàn tác" ("Closed %d tabs. Undo") for 10 s.
- Undo restores each closed tab to its window and index from the tab-restore entries (the same as Ctrl+Shift+T).
- Each closed tab also stays in Recently closed.

**[V, task 3.2] Found while building it:** the addresses are compared as the browser writes them, so `https://Example.vn` and `https://example.vn/` are the same page. A group whose other tabs are all pinned has nothing to close, and is not counted.

**[V, task 3.3] Found while building it:**
- **The window in use** is the window of the panel or the page that the user acts from; its active tab stays.
- **Tabs in use.** Of D7's reasons, those that mean the user is using the tab keep it open: shown in its window, playing audio, camera or microphone, a device, sharing the screen, picture-in-picture, unsaved input, a PDF, developer tools. Memory Saver's other reasons (notifications, title changes in the background, the "always keep active" setting) do not: they keep a page running, and the duplicate that stays keeps it running. The panel receives how many tabs would close and how many stay in use.
- **A page's own steps.** A page with a "leave site?" prompt or an unload handler closes later, or stays if the user stays. The answer counts it as waiting; it is not part of Undo, and goes to Recently closed if it closes.
- **Undo** keeps the tab-restore entries of the last close in the panel or the page, from the tab strip's own record of each closed tab. It reopens the last closed first, so each tab takes back its place, and they leave Recently closed, as with Ctrl+Shift+T.

**[V, task 4.1] Found while drawing it:** Chromium's `RestoreEntryById()` selects each reopened tab and brings its window forward, as Ctrl+Shift+T does. That took the user away from the tab they were looking at, and closed the panel they clicked "Hoàn tác" in, so "Đã mở lại 2 tab" was never seen. Undo now reopens each tab through its window's `AddRestoredTab()`, not selected, at its place behind the tab in front, and removes its entry from Recently closed. Where the closing above says "the same as Ctrl+Shift+T", the tab now comes back without being selected.

**Future:** near-duplicates (same page, different fragment or tracking parameters), shown as suggestions only.

### D9. Clearing cached files

**Before clearing:** `CacheCounter` gives the size. It is shown as "khoảng" ("about"), because the counter is an estimate for some backends.

**Clearing:** after a confirmation that names what is kept, `BrowsingDataRemover` removes `DATA_TYPE_CACHE` for all time, for web origins. Kept:
- sign-ins (cookies);
- history;
- passwords;
- site data.

It is the same data type as "Cached images and files" in Delete browsing data.

**Anything more:** a link opens Chromium's Delete browsing data dialog (`kActionClearBrowsingData`). Nothing more destructive is offered in the panel.

**[V, task 3.4] Found while building it:**
- **The size** comes from the helper behind `CacheCounter`, `ConditionalCacheCountingHelper`: the counter reports nothing when the count fails, and the helper gives the error. The panel then has no size to show.
- **Clearing** goes through the call Delete browsing data makes when only "Cached images and files" is ticked: the cache data type, with no origin type, as the dialog passes none for the cache, through `browsing_data_important_sites_util::Remove` with a filter that keeps nothing out. The answer carries the size after clearing; in the test, 4.0 MiB went to 0 B.
- **The profile** is the one the panel's window comes from, also from an incognito window (D12).
- **The dialog** opens in the window in use, as `chrome://settings/clearBrowserData`, through `chrome::ShowClearBrowsingDataDialog`, the function behind `kActionClearBrowsingData`.

### D10. Memory Saver and Energy Saver switches

- **The switches** write the same Local State prefs as Settings > Performance, so the two always agree.
- **Memory Saver** keeps Chromium's default level, Balanced.
- **Energy Saver:**
  - "on" maps to `kEnabledBelowThreshold`, Chromium's default, which turns on at 20% battery;
  - "off" maps to `kDisabled`;
  - "on whenever unplugged" is in Settings, linked from the page.
- **On a computer without a battery,** the Energy Saver row is hidden.
- **When a policy sets either pref,** the switch is shown read-only with "Do tổ chức của bạn quản lý" ("Managed by your organization").

**[V, task 3.4] Found while building it:**
- **Memory Saver** is set through `UserPerformanceTuningManager::SetMemorySaverModeEnabled`, which writes the setting Settings writes and leaves the level as it is.
- **Energy Saver's** manager has no setter: the panel writes the Local State setting, as Settings does, and the manager follows it. "On" from the panel keeps "on whenever unplugged" when Settings has it.
- **The battery** is known a moment after startup, or never on Linux, where Chromium has no battery sampler. The row appears when Chromium learns the computer has one.
- **Changes made elsewhere,** in Settings or by a policy, reach the open panel and page as `savers-changed`.
- **A switch a policy sets:** a request from the panel changes nothing.

### D11. The Health icon

- The VietSoft pack has `shield.svg` but no health icon. Its icons are Lucide-style line icons (ISC), on a 24-unit canvas with a 2-unit stroke and round caps.
- **Proposed:** Lucide's `activity` (a pulse line), converted to a Chromium `.icon` like the frame's icons (add-vietbrowser-frame D3).
- **Needs the design owner's approval** (task 0.1). `design/vietsoft/` is not edited; the icon lives in the overlay with its source and licence noted.
- [V, task 1.3] The source is Lucide's `activity.svg`, unchanged, read from the Lucide repository on 2026-12-16 (latest release 1.93.0). It is under ISC; Lucide's licence does not list it among the icons derived from Feather. It is in `fork/branding/icons/activity.svg`, recorded in that folder's `manifest.json`. `brand.py` writes it as `kVietbrowserFrameHealthIcon` in the frame's icon set, the only entry that replaces no Chromium icon. Captures of the toolbar, light and dark, with and without the mark, are in this change's `review/` folder.

### D12. Privacy and security of the feature

**Privacy:**
- **Incognito:** tabs in incognito windows are shown as one row, "%d tab ẩn danh" ("%d incognito tabs"), with their total memory and CPU. They have no titles, addresses or icons.
- **Other profiles:** their tabs are shown as one row per profile, with the profile name and totals.
- **Nothing kept:** nothing is written to disk, and no new connection is made. The traffic test of `establish-chromium-fork` covers this (task 6.2).

**Security:**
- The WebUI handler acts only on tab ids from its latest snapshot of this profile's windows. It checks each id again before acting, and it never navigates to a URL the page provides.
- The page is `chrome://`, so web pages cannot open or script it.
- Extensions cannot inject into it without `--extensions-on-chrome-urls`, which is on the forbidden-switch list of `add-security-hardening`.

### D13. Tests

**Unit tests:**
- duplicate grouping and which tab is kept;
- status computation from each input;
- number formatting in Vietnamese (comma decimals, "GB");
- reason-to-text mapping.

**Browser tests (Linux and the Windows 11 VM):**
- the action opens the panel, and Esc closes it;
- a CPU-heavy test page is listed first by CPU;
- "Sleep" discards a background tab, and a tab playing audio is refused with its reason;
- duplicates are closed, and undo restores them to their windows and positions;
- the cache counter drops to near zero after clearing, while a test cookie and a history entry remain;
- sampling stops within 2 s of closing;
- the page makes no network request;
- incognito tabs appear without titles.

**Manual:** the overhead measures of D4, on Windows; macOS is deferred.

## Implementation complexity

| Part | Size | Notes |
|---|---|---|
| Action, command, bubble host, WebUI registration (patch) | S | The pattern of patch 0036; about 6 to 8 Chromium files |
| Metrics adapter over four Chromium sources, with sampling start and stop | M | The main upstream-churn risk; kept in one file. [V, task 2.1] Six sources, and patch 0041 (24 added lines in `net`, 14 in the network service) for the network speed |
| Status line and dot | S | Observes existing signals |
| Sleep one, sleep inactive | S | Chromium does the work |
| Duplicate finder, close and undo | M | New logic; undo across windows |
| Cache size and clear | S | |
| Panel and page UI, vi and en, dark mode, accessibility | M | Two surfaces sharing one script |
| Tests and overhead measures | M | Windows VM; macOS deferred |
| **Overall** | **M** | One new patch file, about 1,500 to 2,500 lines of overlay code [A]. [V, tasks 1.2 to 2.3] Four patch files: 0039 (entry point), 0040 (a test hook), 0041 (network counters) and 0042 (a memory pressure listener tag) |

## Risks / Trade-offs

- **[Risk] The panel's own renderer uses memory on a low-memory computer.**
  - Mitigation: it is not preloaded and is destroyed when the panel closes. Its footprint is measured against D4.
- **[Risk] Users read "VietBrowser uses 2.1 GB" as a fault.**
  - Mitigation: the status line judges health from pressure and the heavy-tab check, not from the size, and the number is shown beside the computer's total.
- **[Risk] A sleeping tab loses state that Chromium cannot see** (a game, an unsent chat line).
  - Mitigation: Chromium's protections, and only on the user's action. Automatic sleeping stays with Memory Saver.
- **[Risk] Closing duplicates closes something the user wanted.**
  - Mitigations: the exact-URL rule; pinned and protected tabs kept; "leave site?" prompts honoured; undo; Recently closed.
- **[Risk] Upstream changes** to `performance_manager` and the Task Manager. These are active areas.
  - Mitigation: one adapter file, and browser tests that fail loudly on a rebase.
- **[Risk] Turning off Chromium's own alert hides a signal** if our dot fails.
  - Mitigation: a browser test drives an unhealthy status and asserts the dot. The pref stays user-visible in Settings.
- **[Trade-off] No computer-wide GPU or network numbers in the MVP.**
  - Per-system code for little gain in a first version; macOS has no public GPU API. Recorded as Future in the proposal.
- **[Trade-off] Two toolbar buttons** (Health and the Privacy Center of `add-privacy-center`) add to a toolbar the owner has reviewed.
  - Both can be unpinned. The owner decides the defaults in task 0.1.

## Migration Plan

- **Rollout:** the feature sits behind an overlay feature, `kVietBrowserHealthCenter`, on by default in development builds.
- **Rollback:**
  - turning the feature off removes the action, the panel and the page;
  - Chromium's own alert comes back, because its pref default is set only while the feature is on;
  - nothing is stored, so there is no data to migrate or delete.

## Open Questions

- The exact wording of the status causes, after the owner reviews the captures (task 6.4). It does not change the specs.
- Whether to add a keyboard shortcut. None is planned, to avoid clashing with Vietnamese input methods (gate F9).
