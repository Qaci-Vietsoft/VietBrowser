# Proposal

## Why

A user whose laptop slows down cannot easily tell whether the browser is to blame, or which tab is. Chromium 156 already has most of the answers, but they are spread over five places, and two of them are tools for developers:
- Memory Saver and Energy Saver, in Settings > Performance;
- the performance alert that appears when background tabs are heavy;
- the Task Manager (Shift+Esc), a table of processes;
- `chrome://discards`, a debugging page;
- the "Delete browsing data" dialog, for the cache.

Other browsers and tools gather these in one place behind one button:
- Edge's "Browser essentials" heart button;
- Opera GX's "GX Control";
- CleanMyMac's "Browser Care", which since October 2026 adds heavy-tab and duplicate-tab cleanup to Chrome.

Chromium 156 has no duplicate-tab cleanup: its tab declutter feature was removed.

VietBrowser can offer the same in one place, in plain Vietnamese, using only what runs on the device.

## What Changes

- **A Health button in the toolbar** opens a **Health panel** with:
  - a one-line status in plain words, such as "Ổn định" ("Running smoothly") or "Máy đang thiếu bộ nhớ" ("Your computer is low on memory");
  - what the browser and the whole computer use:
    - processor (CPU), memory (RAM), free disk space and battery (when the computer has one);
    - the browser's graphics memory and network speed;
  - the heaviest tabs and extensions, each with a "Cho ngủ" ("Put to sleep") or "Đóng" ("Close") action;
  - quick actions:
    - put inactive tabs to sleep;
    - close duplicate tabs, with undo;
    - clear cached files, with the size freed, keeping sign-ins;
    - switch Memory Saver and Energy Saver on or off.
- **A full Health page** (`chrome://vietbrowser-health`) with the complete tab, extension and process lists, and the same actions.
- **One alert, not two.** When Chromium's own check finds heavy tabs, the Health button shows a dot and the panel explains it. Chromium's separate performance alert is not shown.
- **Low overhead, on the device only:**
  - values are measured only while the panel or the page is open;
  - nothing is stored after they close, and nothing is sent anywhere;
  - incognito tabs are counted without their titles or addresses.
- **What is in the first version, and what comes later:**

  | First version (MVP) | Later |
  |---|---|
  | Every value Chromium already measures on Windows and macOS: CPU, memory, disk and battery for the computer; CPU, memory, graphics memory and network speed for the browser, its tabs and extensions | Graphics processor (GPU) use and network speed for the whole computer. These need new code for each system, and macOS has no public way to read GPU use |
  | Sleep a tab, sleep inactive tabs, close duplicate tabs, clear the cache, saver switches | Limits in the style of Opera GX (a memory cap, a CPU cap, a bandwidth cap) |
  | Live values while the panel or page is open | History graphs kept between sessions (opt-in), a weekly summary |
  | — | Startup impact of extensions; per-tab energy impact on macOS |

- **Out of scope:**
  - cleaning anything outside VietBrowser's own data, such as system junk or other apps' files;
  - "freeing" memory used by other apps;
  - listing other apps' processes.

  A browser should not reach outside its own data. CleanMyMac-style system cleanup is a different product.

## Capabilities

### New Capabilities
- `health-center`: the Health button, panel and page. Covers how they open, the status line and its alert, the languages, keyboard and screen-reader access, and how incognito and other profiles are shown.
- `resource-monitoring`: which resource values are shown for the computer, the browser, tabs and extensions, on which platforms, how often they update, and the limits on the feature's own overhead and on what it keeps or sends.
- `resource-optimization`: the actions:
  - putting tabs to sleep, and which tabs are protected;
  - finding and closing duplicate tabs, with undo;
  - clearing cached files;
  - the Memory Saver and Energy Saver switches.

### Modified Capabilities
None. No capability exists yet in `openspec/specs/`.

## Acceptance (summary)

The specs hold the full scenarios. In short:
- On Windows 11 and macOS, the panel opens from the toolbar within the budget in design D4. It shows the values each platform supports, and hides the battery on computers without one.
- The heaviest tab in a test with a CPU-heavy page is listed first, and "Cho ngủ" frees its memory. Protected tabs (playing audio, unsaved form input) are not put to sleep, and the panel says why.
- Two tabs with the same address are found. Closing duplicates keeps one, and undo brings the others back.
- Clearing the cache keeps cookies, history and saved passwords.
- With the panel closed, no sampling runs. With it open, the added CPU use stays within the budget in design D4.
- The traffic test shows no new connection.

## Impact

- **New code** in `fork/src/vietbrowser/browser/health/`:
  - a metrics collector built on Chromium's resource attribution, Task Manager, CPU probe, system info and battery sampler;
  - the duplicate-tab finder;
  - the panel and page (plain WebUI, VietSoft style);
  - Vietnamese and English strings, and tests.
- **Patches, in the pattern of patch 0036:**
  - a toolbar action and command id;
  - the WebUI configuration and the bubble host;
  - build dependencies.

  Expected footprint: about 6 to 8 Chromium files.
- **Defaults** through the overlay's existing pref hooks:
  - the Health button pinned;
  - Chromium's separate performance alert off.
- **Design source:** the VietSoft pack has no health icon. A line icon in the pack's style is proposed (design D11) and needs the design owner's approval.
- **Docs:**
  - a roadmap row (next free number, V1 [P]) and a capability-map row;
  - results and timings in `docs/architecture/fork-gates.md`.
- **No new service, no new connection, no owner spending.**
