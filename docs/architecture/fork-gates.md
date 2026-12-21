# Fork gates

Gate record for the change [`establish-chromium-fork`](../../openspec/changes/establish-chromium-fork/design.md) (design D8). Each gate has a pass criterion and a fallback, and a status: `PENDING`, `PASSED`, `FAILED` or `DEFERRED`. A gate is `PASSED` only with recorded evidence from a run on the platform it names. A dry run is reported as a dry run. A deferred gate is never reported as passed.

## Status

| Gate | Pass criterion | Status | Evidence |
|---|---|---|---|
| F1 Linux build | Vanilla Chromium at the pinned version builds in the container and opens a test page; build time, peak RAM and disk recorded | PASSED (2026-12-09) | [Record below](#2026-12-09-gate-f1-vanilla-chromium-build-task-13): Chromium 156.0.8078.149, 1 h 53 min, peak 23.3 GB, 37.1 GB on disk |
| F2 Overlay | Branded build from `fork/` builds and passes the smoke test; patch footprint reported | PASSED (2026-12-09) | [Record below](#2026-12-09-gate-f2-overlay-build-and-smoke-test-task-26): Linux branded build, smoke test 11 of 11 checks; footprint 5 patches, 10 patched files, +33 −16 lines, plus 373 string files rebranded in place |
| F3 Rebase dry run | Rebase to the next tracked major: all checks green; hours and conflicts recorded | PENDING | |
| F4 Security update dry run | A patch-level update of the tracked branch reaches a verified build within 3 working days | PENDING | |
| F5 Background connections | Traffic test passes on Linux: first run plus 10 minutes idle | PENDING: waiting for decisions 0.4(d) and 0.4(i) | [Record below](#2026-12-09-traffic-test-background-requests-and-website-sign-in-for-f5-tasks-33-34-35-38): the traffic test fails on 5 hosts listed as pending; 0 unlisted hosts after task 3.8; a planted fetch is caught |
| F6 Windows build | `win-x64` and `win-arm64` build and pass the smoke test on Windows | PENDING: `win-x64` passed the smoke test on a Windows 11 virtual machine (2026-12-13); `win-arm64` and Windows 10 not run | [Record below](#2026-12-13-windows-x64-build-cross-compiled-on-linux-and-tested-in-a-windows-11-virtual-machine-establish-chromium-fork-task-71-in-progress-gate-f6-pending): smoke test 14 of 14 checks; browser tests 182 of 182, unit tests 42 of 42 |
| F7 macOS build | `mac-arm64` and `mac-x64` build and pass the smoke test | DEFERRED: no Mac (decision 0.4(a)) | |
| F8 Signing | Signed Windows installer; signed and notarized macOS app | DEFERRED: no signing identities (decision 0.4(b)) | |
| F9 Vietnamese input | Telex in the address bar with matching history, no corruption (Linux IBus now; Windows and macOS later) | PASSED on Linux (2026-12-11); Windows and macOS: task 7.4 | [Record below](#2026-12-11-interface-language-changed-in-settings-with-a-relaunch-and-vietnamese-input-in-the-address-bar-on-linux-gate-f9-passed-on-linux-establish-chromium-fork-tasks-43-and-45): real X11 keys through IBus Unikey and a retype tool's keys, `vieệt nam` before patch 0030, `việt nam` after; settings search `tìm kiếm` |

## Records

Gate runs are recorded below, newest first, with the date, the Chromium version, the host and the measured numbers.

### 2026-12-21: the Windows test installer of 21/12, published as the GitHub pre-release v0.1.0-dev.20261221

- **Host:** as in the record below. Times are UTC, 15:40 to 15:57 on 2026-12-21 (local time UTC+8).
- **The request.** The owner asked for the code to be pushed to GitHub, and for a newer Windows version to be released, with the Health Center, Claude in Chrome and the VietBrowser names. Asked where to publish it, the owner chose a public pre-release on the project's GitHub repository, as for the installer of 15/12. This departs from `add-windows-macos-dev-packages` (D5 and its spec), which asks for a location that is not public.
- **The installer:** `out/win-dev/mini_installer.exe`, published as `VietBrowser-0.1.0-dev-Setup-x64.exe`. It is 163,757,568 bytes, SHA-256 `ca72d6cb6b4b9d4d7d51b2ead10e5fe396df03ab8cf9224627efd7a4d915d66f`, and not signed.
  - It comes from the tree of commit 7aab3da: building `chrome` and `mini_installer` again found no work (0 steps, 20 s).
  - The VM's smoke test and program-name check installed this same file (the same SHA-256), and the browser suite ran on the same staged build (record below).
- **Keys:** `verify.py keys` does not run on `win-dev` outputs (record below). Its check was run on the files the installer packs instead: the names `chrome.release` lists outside its Google Chrome section, with the cross build's `clang_x64/brotli`.
  - 13,805 compile files and 36 files with 36,203 pack resources: no key, client ID, secret or key define (2.3 s).
  - Seven names of the list are not in this build's output: `chrome_child.dll`, `chrome_renderer.dll`, `libLiteRtWebGpuAccelerator.dll`, `optimization_guide_internal.dll`, `v8_context_snapshot.bin`, `Extensions\*.*` and `ffmpeg.dll`.
- **Installing over the 15/12 pre-release,** without uninstalling it, on the Windows 11 VM, as a user without administrator rights. A one-off copy of `program-name-check.ps1` without its uninstall step ran it, with the 15/12 release's own installer (SHA-256 `1620cf7b…0581`) as the previous build.
  - 12 of 14 checks passed:
    - the same profile, with its bookmark and extension;
    - the desktop and Start menu shortcuts target `vietbrowser.exe`;
    - `Start-Process vietbrowser` works, and every process is `vietbrowser.exe`;
    - the registration's commands name `vietbrowser.exe`, and so does the uninstall entry's icon;
    - uninstalling removes the program.
  - The 2 that failed are leftovers of the old name:
    - `chrome.exe` and `chrome.VisualElementsManifest.xml` stay in the application folder;
    - the user's App Paths entry for `chrome.exe` still points at the old file.
  - Uninstalling the new build removes the folder, but not that App Paths entry. On a computer with Google Chrome, the entry would take precedence over Chrome's for "chrome" in the Run dialog. The entry was removed from the VM afterwards.
  - Times: installing the 15/12 build 48.9 s, adding the bookmark and extension 25.2 s, installing the new build over it 18.2 s, opening the profile 11.9 s, `Start-Process` 8.3 s, a link 3.1 s, uninstalling 11.4 s. The job took 164 s.
  - So the install guide asks testers of 15/12 to uninstall it first, keeping their data, as D6 of `add-windows-macos-dev-packages` says. The program-name check covers that path (record below: 14 of 14).
- **The files published:**
  - the installer;
  - `SHA256SUMS.txt`;
  - `HUONG-DAN-CAI-DAT.txt`, in Vietnamese: what is new since 15/12, the uninstall-first step for testers of 15/12, the checksum, installing and uninstalling, and the limits.

  The installer of 16/12 was moved to `windows/2026-12-16/`. The `windows/` folder is not committed.
- **Publishing:**
  - 7aab3da was pushed in 3 s.
  - `gh release create v0.1.0-dev.20261221 --prerelease`, with 7aab3da as its target, took 16 s with the upload. It was published at 15:55:08.
  - Read back, the release is a pre-release, not a draft, with its tag at 7aab3da and three files of the same sizes.
  - An anonymous download of the installer (24 s) has the same SHA-256.
  - The first try was refused (HTTP 422) because the target commit was mistyped. Nothing was created.
- **Not done here:**
  - The owner's review (task 5.2 of `rebrand-addresses-and-program-name`).
  - The plan for test packages still asks for a location that is not public.
  - The installer is not signed.

### 2026-12-21: VietBrowser addresses and the program file name, on Linux, in the desktop image and on the Windows 11 VM (rebrand-addresses-and-program-name 1.1 to 5.1)

- **Host:** as in the record below: Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` and `win-dev`, Docker, and the Windows 11 VM (QEMU with KVM, 8 processors, 16 GB). Times are UTC, 07:43 to 15:37 on 2026-12-21 (local time UTC+8).
- **The request.** The owner asked for every "chrome" that users see to read VietBrowser, and chose two parts on 2026-12-21: `vietbrowser://` addresses, and the program file's name. Kept as they are: the user agent (Chrome/156), the extension API names `chrome.*`, "Chrome Web Store", "Claude in Chrome", "Google Chrome" in the Claude in Chrome note, and the Chromium attribution. Out of scope (the owner's decision): Google help links and the hidden Settings search words.
- **What was built:**
  - **Addresses:** the overlay `//vietbrowser/common:addresses` maps `chrome://` to `vietbrowser://` and back, with the short names `vietbrowser://health` and `vietbrowser://summary`. Patch 0045 (11 files, +105 −6) calls it from seven places: the URL fixer, the scheme classifier, the address bar's shown text, the copied text, the built-in suggestions, one pass over the suggestion list, and the external protocol handler, which refuses `vietbrowser:` from web pages. Inside the browser, pages keep their `chrome://` addresses, for extensions and policies.
  - **Interface text:** the rebrand step writes `vietbrowser://` in every message that shows an address as text, in English and Vietnamese. Link targets (`href`, `src`) keep `chrome://`. The string audit forbids a shown `chrome://`. `ui/strings/ui_strings.grd` joined the catalogs rebranded in place.
  - **Program file:** patch 0046 (11 files, +63 −31) names the program `vietbrowser` on Linux and `vietbrowser.exe` on Windows. It changes the build's output name, the process name constants, the installer's constants and `chrome.release`, and the version resource's original file name. It also changes `chrome_proxy.exe`, the launcher support and the import reordering step. Its description lists every `chrome.exe` reference that stays, and why. The helper files keep their names: `chrome.dll`, `chrome_elf.dll`, `chrome_proxy.exe`, `chrome_crashpad_handler`, `chrome-sandbox` and `chromedriver`.
  - **Tools:** 22 scripts, guest scripts and image files now run the new name. New:
    - `verify.py program`;
    - `desktop_image.py smoke` checks the program, the files and the processes' names, and `desktop_image.py profile` checks a kept profile;
    - `winvm.py program-name`, with `program-name-check.ps1`, `fill-folder-dialog.ps1` and `profile_carryover_check.py`;
    - VM jobs in the desktop session without administrator rights.
- **Found and fixed during the work:**
  - **The address that a page reports:** `WebContents::GetLastCommittedURL()` returns the shown (virtual) address. The test of the debug pages' link reads the frame's own address instead.
  - **6 test builds failed (22 to 47 s each)** on names that changed in this Chromium: `base::Contains`, `base::Value::List`, `match_at` returning a reference, and gmock's `HasSubstr` with `std::u16string`.
  - **Two tests were wrong at first:**
    - `OlderFormSuggestions` counted search suggestions too. It now skips them.
    - The summary page's short name needs an AI gateway, so its case moved to a fixture with one (`AddressesSummaryTest.SummaryShortName`).
  - **The regression check of task 2.5:** with `vietbrowser` taken out of the denied schemes, both `AddressesFromWebsiteTest` tests fail. Put back, both pass.
  - **The rebrand step changed `desc` attributes** whose text has a `>`. The message pattern now skips quoted values; 2 catalogs were written back, with the same message counts.
  - **The extension promotion strings** (`IDS_EXTENSIONS_PROMO_*`) are shown only by Google's New Tab Page, not in this build. The link-inside-a-text test uses the debug pages' message instead, and the spec says so.
  - **Build files:**
    - GN requires the Linux installer's inputs to be built by a dependency, so patch 0046 names the new file in `chrome/installer/linux/BUILD.gn`.
    - `build/win/reorder-imports.py` had `chrome.exe` written in, and gained a `--name` option.
    - Windows reads a program's Start tile from `<program>.VisualElementsManifest.xml`, and setup's constant follows.
  - **On the Windows VM:**
    - Started with administrator rights, the browser starts a copy of itself without them and exits with 0 (`MaybeAutoDeElevate`). Windows also ignores a user's own App Paths entries for such a program. The check now runs as the user's ordinary programs do.
    - An extension loaded through DevTools or `--load-extension` is gone at the next start, so the check uses "Load unpacked". Its folder dialog runs in a utility process, and UI Automation lists its "Folder:" box and buttons without their actions, so they get Windows messages instead.
    - Three runs failed while these were found (128, 188 and 250 s); a diagnostic job of 62 s dumped the dialog's tree. One run ended when QEMU itself crashed (exit 139, a segfault in `qemu-system-x86_64`), and the VM was restarted (155 s). QEMU crashed the same way during the first try of the final browser suite, at about test 250 of 410; the VM was restarted (141 s) and the suite was run again from the start.
  - **The paste on Windows:** the first Windows run failed `AddressesTest.CopyAndPaste`; 409 of 410 passed, in 917 s. Run alone, the test failed 3 times out of 3 (32 s each).
    - The cause: in this Chromium the address bar reads the clipboard asynchronously (`OnOmniboxPaste`). On Windows the text arrives after the paste command returns, and the test looked too early. The test now waits for the text.
    - The rebuilds: Linux 36 s; Windows 3 steps, 1.2 min, 7.4 GB. Staged again in 48 s and unpacked in 167 s. The test then passed on Windows (2.4 s).
  - **`covers:` names:** three comments used `vietbrowser-s-own-pages`, but the project drops apostrophes (`vietbrowsers-own-pages`). They were fixed; it was a comment-only change, and the test target rebuilt in 57 s.
- **Checks of the sources (final tree):**

  | Check | Result | Time |
  |---|---|---|
  | `gn check`, Linux: `//vietbrowser/*`, `//chrome:*`, `//chrome/common:*`, and the URL formatter, omnibox, autocomplete, toolbar, external protocol and Linux installer targets | passed, 9 groups | 14.6 s |
  | `gn check`, Windows: the same without the Linux installer, plus `//chrome/installer/*` and `//chrome/chrome_proxy/*` | passed, 10 groups | 18.2 s |
  | `verify.py strings`, `program`, `keys`, `brand` on `linux-dev` | passed: 29,170 strings, none showing Chrome, Chromium or a `chrome://` address; `vietbrowser --version` gives "VietBrowser 156.0.8078.149"; 0 keys; 102 brand files | 1.8 s, 0.1 s, 17.0 s, 0.1 s |
  | `verify.py strings`, `program` on `win-dev` | passed: 29,586 strings; `vietbrowser.exe`, original file name `vietbrowser.exe` | 2.3 s, 0.07 s |
  | `verify.py keys`, `brand` on `win-dev` | did not run through. `keys` looks for `brotli` in the output folder, but a cross build has it in `clang_x64/`. `brand` looks for `product_logo_48.png`, a Linux file. Both checks were Linux-only before this change | 9.8 s, 0.1 s |
  | Script tests (`fork/scripts/tests`) | 329 run, 326 passed, 3 skipped | 9.6 s |
  | `covers:` comments | all 28 scenarios of the two specs are named; no comment names a scenario that is not there | 0.1 s |
  | `openspec validate --strict` | valid | 1 s |
  | `apply.py --check` | 44 patches already applied. Footprint: 44 patches, 161 patched files, +1,829 −166 lines, 628 Chromium files touched (before: 42, 144, +1,661 −129, 529) | 18.7 s |

- **Builds:**

  | Build | Result |
  |---|---|
  | Linux, unit tests (task 1.1) | failed in 0.1 min (a compile error); then exit 0, 3 steps, 14 s |
  | Linux, `chrome` and the test targets (tasks 2.1 to 2.6) | 6 failed builds (above); each passing build 25 to 36 s, 2 to 5 steps, 4.0 to 6.4 GB |
  | Linux, the test targets (task 3.1) | 2 failed (the matchers, 36 and 22 s); then passing builds of 31 to 33 s |
  | Linux, patch 0046 (task 4.1) | exit 0, 18 steps, 45 s, 7.0 GB |
  | Windows, patch 0046 (task 4.1) | exit 0, 129 steps, 1.6 min, 13.1 GB |
  | Windows, current check (task 5.1) | exit 0, 5 steps (ChromeDriver notices), 0.2 min, 4.5 GB |
  | Linux, the test target after the `covers:` fix | exit 0, 3 steps, 57 s, 6.7 GB |
  | Linux, the test target after the paste fix | exit 0, 2 steps, 36 s, 4.0 GB |
  | Windows, the test target after the paste fix | exit 0, 3 steps, 1.2 min, 7.4 GB |
  | Desktop image (task 4.3) | 34.8 s: 401 MB staged, image built in 32 s |
  | Windows build staged for the VM, and unpacked in it | 18 s, then 134 s; after the paste fix, 48 s, then 167 s |

- **Tests:**

  | Run | Result | Time |
  |---|---|---|
  | Linux unit tests (task 1.1) | 258 of 258, with 11 new address tests | 1 s |
  | Linux browser suite after task 2.4 | 408 of 408, none retried | 160 s |
  | Linux browser suite after patch 0046 | 414 run, 405 results, all passed, none retried | 134 s |
  | Linux unit tests, final | 258 of 258 | 0.6 s |
  | Linux browser suite, before the paste fix | 414 run, 405 results, all passed, none retried | 146.2 s |
  | Linux browser suite, final (while the VM ran its own suite) | 414 run, 405 results, all passed, none retried | 184.2 s |
  | Windows unit tests, final | 249 of 249, none retried | job 32 s |
  | Windows browser suite, before the paste fix | 409 of 410; `AddressesTest.CopyAndPaste` failed (above). Retries are off on the VM | 917 s, job 952 s |
  | Windows browser suite, final | 410 run, 401 results, all passed, none retried. All 19 address tests passed, `CopyAndPaste` in 1.2 s | 800 s, job 829 s |
  | `smoke_test.py --target linux-dev` | 14 of 14: start 0.45 s, https 0.24 s, tab 0.04 s, window 0.11 s, quit 0.17 s | 3.2 s |
  | Desktop image smoke | passed: the program is `/opt/vietbrowser/vietbrowser`, no file is named `chrome`, all 10 browser processes are named `vietbrowser`, the renderers run in seccomp mode 2 | 10.6 s |
  | Desktop image profile: the image from before the rename (`/opt/vietbrowser/chrome`) adds a bookmark to a volume, the new image (`/opt/vietbrowser/vietbrowser`) finds it | passed; both report the profile folder `/home/vietbrowser/.config/vietbrowser-dev/Default` | 4.6 s |
  | `agent_connector_check.py`, on the build and with `--docker` | passed: 15 tools, only `AF_UNIX` sockets | 0.4 s, 1.8 s |
  | Windows `program-name` check | 14 of 14, below | job 125 s |
  | Windows `smoke-test.ps1` | 14 of 14, installed by its installer in 20 s | 14.1 s, job 64 s |

- **The Windows program-name check, step by step:**
  1. The previous build was installed (16.7 s); it runs as `chrome.exe`.
  2. Through `chrome.exe`'s own pages, a bookmark and an unpacked extension (`fbnhpignaimlbjiheeljgfjjedjeffmf`, enabled) were added (16.2 s).
  3. It was uninstalled, keeping data (11.7 s).
  4. The new build was installed (15.2 s): `vietbrowser.exe` and no `chrome.exe`. Its properties give `vietbrowser.exe`, "VietBrowser" and "VietBrowser".
  5. `vietbrowser.exe` opened the same profile folder, `%LOCALAPPDATA%\Chromium\User Data\Default`, with the bookmark and the extension, still enabled (7.6 s).
  6. The desktop and Start menu shortcuts target `vietbrowser.exe`. App Paths has `vietbrowser.exe`, and nothing for `chrome.exe`.
  7. `Start-Process vietbrowser` (the Run dialog's lookup) opened three tabs (8.2 s). Every process is `vietbrowser.exe`: the browser, 3 renderers, the GPU process, 2 utilities and 2 crash handlers. No `chrome.exe` is running.
  8. The four registration commands name `vietbrowser.exe`. A link opened through the registered command (3.1 s) started `vietbrowser.exe`.
  9. The uninstall entry's icon is `vietbrowser.exe,0`.
  10. Uninstalling, keeping data (11.4 s), removed the program, the shortcuts and App Paths.
- **Not done here:**
  - The owner's review (task 5.2).
  - On Windows 11 only the user can choose the default browser, so the check runs the registered command with a link.
  - The Windows installation keeps Chromium's names: the folder and profile `%LOCALAPPDATA%\Chromium\…`, the publisher "The Chromium Authors", and the registration keys `ChromiumHTM.…` and `Chromium.…`. This is an open question for the owner in the change's design.
  - `verify.py keys` and `brand` on Windows outputs.

### 2026-12-21: the owner's review of the Health Center and the AI panel, on Linux, in the desktop image and on the Windows 11 VM (add-health-center 4.3, add-ai-side-panel 3.6, add-ai-agent 5.4)

- **Host:** as in the record below. Times are UTC, 16:31 to 17:52 on 2026-12-20, which was 2026-12-21 in local time (UTC+8).
- **The request.** The owner found the Health panel and page full of repeated content, and "Tóm tắt trang này" redundant beside Claude in Chrome. They pointed to a system cleaner's overview as an example: one card per resource, with its value and its action. Their picture of it is not kept. Only the layout pattern was borrowed, in the VietSoft tokens with our own icons.
- **The plan first** (16:31 to 16:34): the three changes' specs, designs and tasks were updated (new requirements "One card per resource", "Each action where it helps" and "No page button in the panel"; new tasks 4.3, 3.6 and 5.4). All three are valid with `--strict`.
- **What was built:**
  - **Health panel:** one card per resource (memory, CPU, disk, and battery when there is one), each with a drawn icon, the computer's value and the browser's share on one line. The action or switch sits on the card it helps. "Đóng N tab trùng" sits above the cards, and only while there are duplicates. No disabled button stands in for a status. The summary line is gone, and the list's column headings are its sort buttons.
  - **Health page:** the same cards plus network. Then one table, "Tab và tiện ích", whose window column shows only with more than one window; the other parts of the browser are one row.
  - **AI panel:** "Tóm tắt trang này", its "unavailable" line and the panel's page-text path are removed. The header is one row: provider, host, "Mở trong tab". Asking goes through "Hỏi Tiện ích AI" on selected text.
  - **The agent section:** Claude in Chrome without a heading; its note shows only while the extension is not installed or is off. Claude Code is under one line, "Dành cho nhà phát triển: Claude Code", closed while the setting is off and open while it is on, with its expanded state given to screen readers.
  - **Strings:** 23 messages removed in each language (29,216 to 29,170 strings), 2 reworded ("Tab và tiện ích", the Claude in Chrome note). No patch changed: still 42.
  - **Tests:** new `HealthDrawnTest.EachValueOnce`, `ActionsOnTheirCards`, `NothingToDo`, `OneWindowNoExtension`; `AiPanelTest.AddressWithAQuery` and `NoPageButtonInThePanel`. The summarize tests moved to "Hỏi Tiện ích AI", and the agent's `Off` test now covers the closed line.
- **Found and fixed during the work:**
  - **The first test build failed** (34 s): the new Health tests were placed before the class they use. They were moved.
  - **3 of 159 failed in the first focused run**, all in the new tests:
    - `NoPageButtonInThePanel` crashed: it reopened the panel for each provider, which closed it. It now switches with the provider menu, and no longer counts the menu's own arrow as a button.
    - `EachValueOnce` compared a value with a no-break space against the page's raw text. Both sides are now normalised.
    - `OneWindowNoExtension` used a check that sees only the `hidden` attribute for a column hidden by CSS. That check was removed; the computed `display` is checked instead.
  - **In the desktop image** (manual review):
    - The status pill's mark was drawn in the pill's own colour and could not be seen. Its disc now takes the pill's text colour. `HealthStatusInputsTest.NothingWrong` checks this, and fails with the earlier CSS.
    - On the page, "Đóng 1 tab trùng" stretched across the whole width. It is now as wide as its words.
- **Checks of the sources (final tree):**

  | Check | Result | Time |
  |---|---|---|
  | `gn check out/linux-dev "//vietbrowser/*"` | passed | 7 s |
  | `verify.py strings`, `agent`, `keys`, `brand` | passed: 29,170 strings, none naming the product as Chrome; 0 keys; 102 brand files | 2 s, 0.09 s, 4.5 s, 0.5 s |
  | Script tests (`fork/scripts/tests`) | 312 run, 309 passed, 3 skipped (as before) | 14 s |
  | `openspec validate --strict`, the three changes | valid; every scenario named by a `covers:` comment except `#laptop-on-battery`, which still waits for a Mac laptop (task 6.5) | 1 s each |
  | Links of the 21 changed documents | 55 relative links, 0 broken. Each control named on the help pages is the string's text; the two action buttons are now quoted as they read ("Sleep N inactive tabs", "Cho N tab không dùng ngủ") | 0.1 s |

- **Builds:**

  | Build | Result |
  |---|---|
  | Linux, `chrome` | exit 0, 35 steps, 83 s, 9.2 GB |
  | Linux, both test targets | failed in 34 s (above); then exit 0, 4 steps, 46 s, 8.3 GB |
  | Linux, the browser tests (the three test fixes, two builds) | exit 0, 40 s and 39 s |
  | Linux, `chrome` and the browser tests (the pill's mark) | exit 0, 41 s, 5.0 GB |
  | Linux, `chrome` (the page's suggestion) | exit 0, 13 s |
  | Desktop image `0.1.0-dev-7a91f04-dirty`, three times | 126 s, 29 s, 28 s |
  | Windows `-1797786466`, all targets, 17:07:59 | exit 0, 48 steps, 1.3 min, 14.0 GB: the build of the Windows results |

- **Tests on Linux:**

  | Run | Result | Time |
  |---|---|---|
  | `Health*`, `AiPanel*`, `AiAgent*`, 6 jobs, 16:47 | 159 results, 3 failed (above) | 103 s |
  | The three, after the fixes | 3 of 3 | 1 s |
  | `vietbrowser_browser_tests`, all, before the desktop review | 386 results (395 with the 9 `PRE_` steps): all passed at the first try | 172 s |
  | `vietbrowser_unittests` | 247 of 247 | 0 s |
  | Pictures: `AiPanelCaptureTest`, `AiPanelColourTest`, `AiAgentCaptureTest` (light and dark; `AiPanelColourTest` and `AiAgentCaptureTest` check the text's contrast, 4.5:1 or more) | 8 of 8 | 2 s, 3 s, 39 s |
  | `Health*`, after the pill's mark | 63 of 63 | 80 s |
  | `vietbrowser_browser_tests`, all, final tree | 386 results, all passed. `PasswordLeakCheckWithApiKeyTest.SubmittedPasswordIsChecked` timed out at the first try (62 s, waiting for the leak-check request) and passed on the retry; its file is unchanged, and the host was still stopping the VM. Alone, `--gtest_repeat=5` with no retries: 5 of 5 | 284 s; 9 s |
  | `vietbrowser_unittests`, final tree | 247 of 247 | 2 s |

- **Tests on the Windows 11 VM** (build `-1797786466`, `--interactive --jobs 1`, no retries):

  | Run | Result | Time |
  |---|---|---|
  | Start | the VM's container had exited; `winvm.py stop`, `start`, `wait` | 157 s |
  | Stage | 5,240 files, 3.18 GB | 25 s |
  | Unpack | the container stopped with exit code 139 seconds into the unpack, as on 2026-12-18; restarted (141 s), then unpacked | 161 s |
  | `vietbrowser_unittests` | 238 of 238 | 6 s |
  | `Health*`, `AiPanel*`, `AiAgent*` | 159 of 159 at the first try: 63 Health, 38 panel, 58 agent | 614 s |

- **The desktop review** (manual, in the desktop image, Vietnamese interface, a fresh profile, `127.0.0.1` only; the container was stopped and removed afterwards):
  - The first container was started without `--security-opt seccomp=unconfined`, and the browser stopped at "No usable sandbox". With the option from the image's README, it ran.
  - Two identical file tabs, a `chrome://version` tab and Settings were opened. Identical `chrome://` pages are not counted as duplicates: only web pages and files are.
  - The panel showed the pill, "Đóng 1 tab trùng", the memory, CPU and disk cards, and the list with "Bộ nhớ ↓" and "CPU" as headings. The page showed the same cards plus network, then one table with no window column, and the other parts as one row.
  - Pictures: `health-panel-desktop-light.png` and `health-page-desktop-light.png` in `openspec/changes/add-health-center/review/`, after both fixes. They show the container's own pages only.
- **Pictures:** 12 changed or new in `add-ai-agent/review/`, and 4 in `add-ai-side-panel/review/` (the header and the consent request, light and dark). The panel's toolbar, button and window pictures, and the Health toolbar pictures, are unchanged.
- **Desktop image, at the developer's request:** after commit 4783255, the image was rebuilt from `out/linux-dev` (141 s). It is tagged `0.1.0-dev-4783255-dirty`: the record counts untracked files, and files outside this work were left untracked. `desktop_image.py smoke` passed (12 s), and `agent_connector_check.py --docker` passed (15 tools, 2 s). The image was pushed to the developer's private Docker Hub repository in 25 s, digest `sha256:7a63ed8aab35…367f`. An anonymous lookup of the repository answers 404, and an anonymous pull of the tag 401.
- **Not done:** the owner's review of the new pictures (Health task 6.4), and the real Claude in Chrome on Windows.

### 2026-12-19: Claude in Chrome in the AI panel, on Linux, on the Windows 11 VM and with the real extension (add-ai-agent, task 5.3)

- **Host:** as in the record below: Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` and `win-dev`, and the Windows 11 VM (QEMU with KVM, 8 processors, 16 GB). Times are UTC, 18:45 to 19:41 on 2026-12-18, which was 2026-12-19 in local time.
- **The developer's test of 2026-12-18, before this task** (design D13). In the desktop image `0.1.0-dev-5117dde-dirty`, on their own Apple Silicon Mac (the container's log showed Rosetta), the developer installed Claude in Chrome from the Chrome Web Store in VietBrowser, signed in with their own paid Claude plan, and asked it, from its side panel, to open vnexpress.net. It did: Chromium's debugger bar and a tab group of the extension were shown. Their screenshots showed account details and are not kept; this description replaces them.
- **What was built:**
  - With Claude chosen, the panel's agent section starts with "Claude in Chrome": its note, then "Cài Claude in Chrome" (its store page in a new foreground tab) or "Mở Claude in Chrome" (its side panel), or the text "Mở Claude từ nút Tiện ích trên thanh công cụ". VietBrowser's own agent follows under "Dành cho nhà phát triển: Claude Code".
  - `//vietbrowser/browser/ai_panel/claude_in_chrome.{h,cc}`: the ID, the store address, and whether the extension is on. The panel's controller observes the profile's `ExtensionRegistry`.
  - 7 strings in English and Vietnamese. `fork/string-audit.json` allows the phrase "Claude in Chrome", and "Google Chrome" in the note only.
  - No patch changed: the series is still 42 patches.
  - Tests: 7 new browser tests, `AiAgentClaudeInChromeTest` (`NotInstalled`, `Installed`, `OpensFromItsButton`, `FollowsTheExtension`, `WithoutSidePanel`) and `AiAgentCaptureTest.ClaudeInChrome/Light` and `/Dark`. Local test extensions stand in for Claude in Chrome. The store page is checked by its address only: every host name of the test goes to this computer, and the tab is stopped. `AiAgentCaptureTest` now also checks that the section's text has a contrast of 4.5:1 or more, light and dark, with the helper that `AiPanelColourTest` used, now in `test/view_capture.{h,cc}`.
- **What changed during the work** (also in `design.md`, "Implementation notes for D13"):
  - **The real extension.** The first build only showed the extension's side panel entry. In the desktop image, with Claude in Chrome installed from the store (no sign-in), "Open Claude in Chrome" showed the fallback text: the extension registers its panel only when its toolbar button is clicked. The button now runs the extension's action, as that click does, when there is no entry, and `OpensFromItsButton` covers it with a stand-in that behaves the same way. In a new image, the same steps opened Claude in Chrome's own panel ("Log in", for paid plans), and the extension put the tab in its "Claude" group.
  - **The consent request moved above the agent section.** On Windows, `AiPanelColourTest.TextContrast` failed: the consent buttons were below the window's edge, as the longer section pushed them down in the VM's smaller window. The notice and the consent request are right under the header again, as `add-ai-side-panel` D2 places them.
  - **A test race fixed:** `AiPanelCaptureTest.ToolbarAndChooser` failed twice in runs of 6 jobs (it passed alone): the panel's slide-in had stalled for 3 samples, so the test took a half-way position for the end. The test now also waits until the button is inside the window and beside the page, for up to 10 s.
- **Checks of the sources (final tree):**

  | Check | Result | Time |
  |---|---|---|
  | `gn check out/linux-dev "//vietbrowser/*"` | passed (the panel now depends on `//chrome/browser/extensions`; `gn path` found no way back from it to the panel) | 6 s |
  | `verify.py strings`, `agent`, `keys`, `brand` | passed: 29,216 strings (14 new: 7 in each language), none naming the product as Chrome; the rest as before | 1 s, 0.06 s, 3.1 s, 0.3 s |
  | Script tests (`fork/scripts/tests`) | 312 run, 309 passed, 3 skipped (as before), during the Windows build | 12 s |
  | `openspec validate add-ai-agent --strict` | valid: 41 scenarios, each named by a `covers:` comment | 1.1 s |
  | Links of the changed documents | 49 relative links, 0 broken; each name of a control on the help pages is the string's text | 0.1 s |

- **Builds:**

  | Build | Started | Result |
  |---|---|---|
  | Linux, `chrome` and both test targets | 18:45 | exit 0 at the first try, 40 steps, 1.1 min, 10.8 GB |
  | Linux, the browser tests (the test race) | after it | exit 0, 2 steps, 0.6 min |
  | Linux, `chrome` and the browser tests (the action, the order) | after it | exit 0, 8 steps, 0.9 min, 8.6 GB |
  | Linux, the browser tests (the test race, again) | after it | exit 0, 0.6 min, 4.2 GB |
  | Windows `-1797620161`, all targets | 18:56 | exit 0, 45 steps, 1.3 min, 13.6 GB |
  | Windows `-1797621625`, all targets | 19:20 | exit 0, 13 steps, 1.7 min, 11.1 GB: the build of the final Windows results |

- **Tests on Linux (final tree):**

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests` | 247 of 247 passed | 1 s |
  | The panel's and the agent's tests (`AiAgentClaudeInChromeTest`, `AiAgentPanelTest`, `AiAgentEnglishTest`, `AiAgentCaptureTest`, `AiPanel*`), 6 jobs, three runs | 51 of 51 at the first try, each run | 51 s, 55 s, 55 s |
  | `vietbrowser_browser_tests`, all, headless, 6 jobs | 381 results (390 with the 9 `PRE_` steps): all passed at the first try, none skipped, none disabled | 172 s |

  - 58 of the browser tests are the agent's, 250 s in all across the 6 jobs. The slowest is still `HealthTrafficTest.TrafficWhileOpen`, 61.1 s; then the four `AiAgentCaptureTest` pictures, 40.2 to 42.3 s each (20.5 s for one alone).
  - An earlier full run, before the last two changes: 380 of 380 at the first try, 160 s.
  - No socket directory was left in the temporary directory. Seven left on 2026-12-18 at 14:26, each with an empty ordinary file named `socket`, from a development version of a unit test, were removed.
- **Tests on the Windows 11 VM** (`--interactive --jobs 1`, no retries):

  | Run | Result | Time |
  |---|---|---|
  | Build `-1797620161`: stage, unpack | 5,240 files, 3.18 GB | 23 s, 137 s |
  | `vietbrowser_unittests` | 238 of 238 passed | 22 s |
  | `AiAgent*` and `AiPanel*` | 94 results, 90 passed: the two `AiPanelColourTest.TextContrast` (the consent, above), `AiAgentTest.DownloadAllowed` (the download did not finish) and `AiAgentTest.SetValue` (a crash after reading a blank tab). The test server logged failed TLS handshakes in both, while the desktop image was being built on the host | 298 s |
  | Build `-1797621625`: stage | 5,240 files, 3.18 GB | 22 s |
  | Unpack | the VM's container stopped with exit code 139 at 19:25:06, seconds into the unpack, as on 2026-12-18 at 15:21:57; restarted (`winvm.py stop`, `start`, `wait`), then unpacked | 141 s, 73 s |
  | `vietbrowser_unittests` | 238 of 238 passed | 3 s |
  | `AiAgent*` and `AiPanel*` | 95 of 95 passed at the first try: 58 agent tests, 37 panel tests, `DownloadAllowed` and `SetValue` among them | 191 s (215 s with the job) |

- **The real extension, in the desktop image** (manual run, without signing in, English interface; containers started with a fresh profile on `127.0.0.1` only, stopped and removed afterwards):
  - Image `vietbrowser-desktop:0.1.0-dev-7a91f04-dirty`, built from `out/linux-dev` in 242 s, then again in 31 s with the final code.
  - On 2026-12-21, at the developer's request: `desktop_image.py smoke` passed (9 s) and `agent_connector_check.py --docker` passed (15 tools, 1 s), then the image was pushed to the developer's private Docker Hub repository in 24 s, digest `sha256:8c20881188e3…22cb`. An anonymous lookup of the repository answers 404, and an anonymous pull of the tag 401.
  - Steps and results with the final image: the AI panel, Claude chosen, showed "Claude in Chrome" with "Install Claude in Chrome". The button opened `chromewebstore.google.com/detail/claude/fcoeoabgfenejglbffodgkkbkcdhcgfn` in a new tab, the AI panel staying open. The store showed "Switch to Chrome to install extensions and themes" and a pop-up for Google Chrome, closed with "Don't use Chrome". "Add to Chrome" brought VietBrowser's own dialog, 'Add "Claude"?', listing the debugger, all sites' data, notifications, downloads and native applications. After "Add extension", the extension opened claude.ai's sign-in in a new tab, and the panel's button became "Open Claude in Chrome" by itself. Pressing it opened Claude in Chrome's side panel, "Log in: Claude in Chrome is available to all paid plan subscribers", in place of the AI panel.
  - Pictures of these runs are not kept: they show third-party pages only, and the pictures in `review/` show the section.
- **Pictures:** 12 PNGs in `openspec/changes/add-ai-agent/review/`, from `AiAgentCaptureTest` on Linux at twice the pixel density: the section off, waiting and active (Claude in Chrome not installed), installed (`ai-agent-panel-claude-in-chrome`), after Open found no panel (`-no-panel`), and the window during a session, light and dark. They show test pages and `/opt/vietbrowser` only.
- **Documents:** the help pages (`docs/help/ai-agent.en.md`, `.vi.md`) start with Claude in Chrome, its paid plan, Anthropic's support of Google Chrome only, and its own rules; Claude Code follows "for developers". The desktop image's README has a Claude in Chrome section and the fix for a black desktop (a profile kept in a volume and locked by an earlier container: `--hostname vietbrowser`, or removing `Singleton*`), which the developer met on 2026-12-18. The roadmap (row 27) and the capability map mention Claude in Chrome.
- **Not done:** the Claude in Chrome part has not been tried on Windows with the real extension, nor signed in by VietBrowser's checks (the developer's own run above was signed in). Release builds still wait for Q1 and Q11.

### 2026-12-18: the AI agent for Claude Code, on Linux and on the Windows 11 VM (add-ai-agent, tasks 0.3 to 6.3 and 6.5)

- **Host:**
  - Builds and Linux runs: Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` and the cross-compiled `win-dev`.
  - Windows runs: the Windows 11 VM of the records below (QEMU with KVM, 8 processors, 16 GB), in its desktop session.
  - Times are UTC.
- **Kinds of verification:**
  - Unit and browser tests on Linux (headless, 6 jobs) and on Windows (`--interactive --jobs 1`, no retries).
  - One traffic run under Xvfb.
  - The desktop image, with its connector reached through `docker exec -i`.
  - A script on Windows with the installed package and a second user account.
  - Pictures of the drawn panel and window.
  - **No test called a model.** A scripted test agent speaks MCP, and the pages come from local test servers under the scenario host names (`vnexpress.net`, `www.vietcombank.com.vn`, `claude.ai` and others, mapped by the host resolver).
  - Not done here: the developer's run with their own Claude Code (task 6.4) and macOS (task 6.6).
- **What was built:**
  - The overlay `//vietbrowser/browser/ai_agent`, 10,309 lines with its unit tests:
    - the feature `kVietBrowserAiAgent` and the pref `vietbrowser.ai_agent.enabled`;
    - the local channel: a Unix socket in a private directory linked from `<user data dir>/AgentSocket`, or on Windows a named pipe with a current-user DACL;
    - the connector `vietbrowser-agent-mcp`;
    - the MCP server and its 15 tools;
    - the approval, the session and the "Claude" tab group with its bar;
    - `AgentPolicy` with `blocked_sites.json`, the navigation throttle, held downloads and file choosers;
    - the agent section of the AI panel.
  - The browser tests, `test/ai_agent_browsertest.cc`, are 2,209 lines. `test/view_capture.{h,cc}` is shared with the panel's picture tests.
  - Patch 0044, `ai-agent-hooks`: 5 files, +34 lines. It adds the infobar identifier, the throttle's line, and the connector in the Linux package and in `chrome.release`. The series is 42 patches.
  - Patch 0037 gained the toggle "Claude điều khiển trình duyệt" in `chrome://settings/ai`.
  - Scripts:
    - `fork/scripts/agent_connector_check.py` checks the connector locally or in the desktop image (`--docker`);
    - `traffic_test.py` has the scenario `ai-agent-idle`;
    - `tools/windows-vm/guest/agent-check.ps1` checks the installed package and a second account on Windows.
  - The MCP server accepts the protocol versions 2024-11-05, 2025-03-26, 2025-06-18 and 2025-11-25. The version that the developer's Claude Code uses goes into 6.4's record.
- **Deviations from the design:** listed in `design.md`, "Implementation notes (2026-12-18)". The main ones:
  - `tools/list` is answered before Allow;
  - the service is the profile's user data, and the settings page only writes the pref;
  - more fixed CDP commands than D6 lists;
  - payment-card fields are found by `autocomplete` only;
  - a GN argument, `vietbrowser_ai_agent_in_release`, is the only way to turn the feature on in a release build.
- **Checks of the sources (final tree):**

  | Check | Result | Time |
  |---|---|---|
  | `apply.py --check`, on the patched checkout | 42 patches already applied: 144 patched files, +1,661 −129 lines, 529 Chromium files touched | 38.9 s |
  | The series on a clean tree: `git apply`, in order, on the tag's own copies of the 138 files it changes (6 more are new), and of DevTools' 2, in a scratch repository | 42 of 42 apply, patch 0044 among them | 0.2 s |
  | `gn check out/linux-dev "//vietbrowser/*"` | passed | 7.3 s |
  | `verify.py strings`, `agent`, `keys`, `brand` | passed: 29,202 strings; development build with the agent on by default; 13,899 compile files and 24 shipped files without keys; 102 brand files | 0.4 s, 0.07 s, 5.0 s, 0.1 s |
  | Script tests (`fork/scripts/tests`) | 312 run, 309 passed, 3 skipped (CairoSVG and Pillow are not installed) | 10.0 s |
  | `openspec validate --strict`, `add-ai-agent` and `add-ai-side-panel` | valid | 2.7 s, 0.9 s |
  | `covers:` comments | each of the spec's 39 scenarios is named by at least one test or script | |

- **Builds:**
  - Linux builds during the work took 0.5 to 1.0 min each, with peak memory at most 10.1 GB. The last, before the final runs, had 0 steps (4.8 s).
  - Windows (`build.py win-dev ... --detach`):

    | Build | Started | Result |
    |---|---|---|
    | `-1797603281` | 14:14 | exit 1: `local_channel_win.cc`, a span conversion |
    | `-1797603421` | 14:17 | exit 1: `SendMessage` is a Windows macro; the method is now `SendToClient` |
    | `-1797603485` | 14:18 | exit 1, 1.1 min, 11.6 GB: `vietbrowser_unittests` did not link. The settings code pulled in the agent's code, which needs the browser's windows; lld on Linux had dropped the unused references. The settings now depend on `ai_agent:offered` only |
    | `-1797603763` | 14:22 | exit 0, 0.3 min |
    | `-1797603963` | 14:26 | exit 0, 8.1 min, 21.8 GB, with `chrome` |
    | `-1797605307` | 14:48 | exit 0, 0.5 min, 6.1 GB |
    | `-1797606012` | 15:00 | exit 1, 0.5 min, 20.8 GB: the browser tests' test agent used POSIX sockets; it now has a Windows version |
    | `-1797606298` | 15:05 | exit 0, 2.4 min, 26.3 GB |
    | `-1797606485` | 15:08 | exit 0, 1.0 min, 8.7 GB: the first build run on Windows |
    | `-1797607134` | 15:18 | exit 1, 0.1 min: a wrong target name |
    | `-1797607151` | 15:19 | exit 0, 10 steps, 0.5 min, 8.8 GB: the pipe fix below; the build of every Windows result after it |

- **Tests on Linux (task 6.2), final tree:**

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests` | 247 of 247 passed | 1 s |
  | `vietbrowser_browser_tests`, all, headless, 6 jobs | 374 results (383 with the 9 `PRE_` steps): all passed at the first try, none skipped, none disabled | 150 s |

  - 70 of the unit tests are the agent's: policy 21, MCP server 11, local channel 11, connector 7, key presses 6, accessibility text 5, page content 4, channel name 3, feature 2.
  - 51 of the browser tests are the agent's, 133 s in all across the 6 jobs. The slowest are the two `AiAgentCaptureTest` pictures, 29 s each. The slowest test overall is still `HealthTrafficTest.TrafficWhileOpen`, 61.1 s.
  - No socket directory was left in the temporary directory after the run.
  - Unstable tests seen during the work:
    - `AiAgentTest.TurnedOffDuringASession`: the link is removed on the channel's sequence, after the pref changes. The test now waits for it.
    - `AiAgentTest.ReadingAFilledForm` failed once in a run while a Windows build loaded the host. Its output was lost. 24 of 24 repeats passed. Unexplained.
    - `CarryOverTest.ClosingTabsAndBeforeUnload` timed out on its beforeunload dialog once in 10 runs with the agent on, and once in 20 with `--disable-features=VietBrowserAiAgent`. Not the agent's.
- **Tests on Windows (task 6.5):**

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests.exe`, build `-1797606485` | 235 of 235 passed | 9 s |
  | `AiAgent*` browser tests, build `-1797606485` | 46 of 51 passed | 117 s |
  | `vietbrowser_unittests.exe`, build `-1797607151` | 238 of 238 passed, with the 3 new Windows channel tests | 6 s |
  | `AiAgent*` browser tests, build `-1797607151` | 51 of 51 passed | 107 s |
  | All of `vietbrowser_browser_tests.exe`, 16:09 to 16:22 | 370 results (379 with the `PRE_` steps): 369 passed, 1 crashed, none skipped or disabled | 780 s |
  | `AiAgentTest.HandOver`, `--gtest_repeat=20` | 20 of 20 passed | 15 s |
  | All of `vietbrowser_browser_tests.exe` again, 16:45 to 16:58 | 370 results: all 370 passed, the 51 agent tests among them; none skipped or disabled | 778 s |

  - **The 5 failures of the first run** were `ConnectionDenied`, `ConnectionDeniedBeforeAnyCall`, `OneSessionAtATime`, `Stopping` and `StopDuringHandOver`. Each lost the browser's last answer before a close. `DisconnectNamedPipe()` discards what the client has not read yet. The pipe is now closed by closing its handle, and the client reads what is left. Claude Code would have lost the same answers. The new test `LocalChannelTest.AnswerSentJustBeforeClosingIsRead` checks this on Linux and Windows.
  - **The crash:** `AiAgentTest.HandOver`, at its first wait for the hand-over message, with an access violation while reading the agent tab. So the tab's `WebContents` was gone. The agent's code closes a tab only for `tab_close`, which this test does not call. The Windows test binary has no symbols that would say more. It passed in both `AiAgent*` runs, in 20 of 20 repeats and in the second full run. Unexplained.
  - The other suites, the AI panel's 37 among them, passed on Windows.
  - The VM's container stopped with exit code 139 at 15:21:57, while a staging command of this work was interrupted. It was restarted (145 s), and the build was staged again (17 s, 5,240 files, 3.18 GB) and unpacked (62 s).
- **The installed package and another account on Windows (task 6.5):**
  - `winvm.py smoke` installed the build: installer exit 0 in 23 s, then 14 of 14 smoke checks in 28.2 s.
  - `agent-check.ps1` then passed 7 of 7 checks in 6.2 s:
    1. The installed `vietbrowser-agent-mcp.exe` is in `Application\156.0.8078.149\` and is the built file (same SHA-256, 1,503,744 bytes).
    2. With no browser, it answers `initialize` with "VietBrowser is not running…" (`a-connector-for-mcp-clients#browser-not-running`).
    3. The installed browser, with the setting on, opened `\\.\pipe\vietbrowser-agent.<hash>` 0.6 s after its start.
    4. This user's connector reached it: server `vietbrowser` 156.0.8078.149 and 15 tools.
    5. A standard account made for the check, `vbagentother`, called `CreateFileW` on the pipe and got error 5, `ERROR_ACCESS_DENIED` (`a-connector-for-mcp-clients#another-user-account`).
    6. That account's connector got no session; it answered with an error.
    7. The same probe as the browser's user opened the pipe, so the refusal is the account's.
  - The script then stopped the browser it had started and removed the account and its profile. Nothing was left.
  - Two earlier tries of the script did not finish:
    - `net user` waited for an answer to its question about passwords longer than 14 characters; it was stopped after 620 s, before any account was made. The script now uses `New-LocalUser`.
    - The probe passed `0xC0000000`, which PowerShell reads as a negative Int32, so `CreateFileW` was not called. The probe now fails clearly in that case.
    - In both tries, chrome.exe, started from the elevated job, had started itself again without elevation. The script now finds the browser by its user data folder to stop it.
- **Idle traffic (task 6.1, scenario `ai-agent-idle`):**
  - The setting on, no agent, 3 local tabs for 300 s, compared with the setting off.
  - Run 1 (`~/vb-chromium/logs/traffic-20261218-225004`, 608 s) is not counted: `chrome` was relinked during it.
  - Run 2 (`traffic-20261218-230044`, 618 s):
    - Setting off, 300.2 s: 5 hosts, no channel.
    - Setting on, 300.1 s: the channel opened and 5 hosts were seen. None was unlisted, and none was absent from the run with the setting off.
    - `no-new-internet-connection#idle-with-the-setting-on` is verified on Linux.
  - The 5 hosts are Google's update hosts, pending decisions 0.4(d) and 0.4(i). The script exits 1 for them, as in every idle scenario.
  - The run with the setting on ends with SIGTERM, which leaves the link (`chrome::SessionEnding()`). The next channel removes it (design notes, D3).
- **The desktop image (task 6.3):**
  - `desktop_image.py` built `vietbrowser-desktop:0.1.0-dev-220d33b-dirty` in 31 s: 401 MB staged, with `/opt/vietbrowser/vietbrowser-agent-mcp` (1.38 MB).
  - Its smoke test passed in 10 s: 12 browser processes, seccomp sandbox, the viewer connected.
  - `agent_connector_check.py --docker` passed in 3 s. It starts the image with the setting on and runs the connector through `docker exec -i`. A scripted test agent got server `vietbrowser` 156.0.8078.149 and its 15 tools (0.1 s).
  - Locally, `agent_connector_check.py` passed in 0.33 s: without a browser the connector opens no socket; with a browser it opens only an AF_UNIX one and lists 15 tools.
  - At the developer's request, the image was built again from commit `5117dde` (with this record's documents not yet committed), so as not to replace the tag `0.1.0-dev-220d33b-dirty` pushed earlier with another image:
    - `vietbrowser-desktop:0.1.0-dev-5117dde-dirty`, 134 s;
    - its smoke test passed in 13 s (12 browser processes, seccomp sandbox, the viewer connected);
    - `agent_connector_check.py --docker` passed in 2 s (server `vietbrowser` 156.0.8078.149, 15 tools);
    - `desktop_image.py push --private-confirmed` pushed it to the developer's private Docker Hub repository in 25 s, digest `sha256:312c0b0f2d36…f479`. Read back with the developer's login, the tag has the same digest, and an anonymous lookup of the repository answers 404.
- **Pictures (task 5.1):** 8 PNGs in `openspec/changes/add-ai-agent/review/`, taken by `AiAgentCaptureTest`:
  - the panel's agent section off, waiting and active, and the window with the "Claude" group and its bar, each light and dark;
  - the command's text is at 13.2:1 in light and 9.8:1 in dark;
  - they show local test pages only (the address bar reads `vnexpress.net:<port>`), with no IP address and no account.
- **Documents (task 5.2):**
  - User pages `docs/help/ai-agent.vi.md` and `ai-agent.en.md`, with their names checked against the interface strings.
  - The roadmap: row 27 starts early, building on part of row 15. The capability map: "Agentic interaction" is now New development.
  - `docs/architecture/third-party-ideas.md` (task 0.3) and the desktop image's README.
  - 39 relative links, none broken (checked by a script, 29 ms).
- **Open follow-ups:**
  - On Windows, the installer puts the connector in the version folder, so the panel's command must be copied again after an update. The help pages say so; see the design notes, D3 on Windows.
  - A connector run by another account says that agents are turned off. The operating system's refusal is right; only the message is wrong.
  - The `HandOver` crash above.
- **Not done here:**
  - the owner's answers (0.1, risk appetite; 0.2, the blocked-site list);
  - the developer's run with their own Claude Code (6.4);
  - macOS (6.6).

### 2026-12-18: the AI extension on Linux: every test, the idle traffic, and the user page (add-ai-side-panel, tasks 1.2 to 6.1)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. Times are UTC.
- **Kinds of verification:** Linux headless runs, one traffic run under Xvfb, and pictures of the drawn panel. Windows (tasks 1.1, 6.2), the sign-in run with real accounts (task 6.3) and macOS (task 6.4) are not run yet. No real provider website was opened in any test: the tests use local pages under the providers' names.
- **What was built:**
  - The overlay `//vietbrowser/browser/ai_panel`: the provider list (`providers.json`: Claude, ChatGPT, Gemini, Perplexity), the side panel and its native chooser, the navigation rules that keep the panel on its provider's site, the prompt builder, the consent per provider and the settings section. With its tests, 4,956 lines.
  - Patch 0043, `ai-panel-entry-point`: 13 files, +96 lines. It adds two commands, one action, one side panel entry, the navigation throttle, the two preferences and the selection item. The series is 41 patches.
  - Patch 0037 grew by the settings section's first part (task 3.5). It is now 8 files, +275 −2.
- **Deviations from the design, all recorded in `tasks.md`:**
  - There is no WebUI page. The chooser and the panel's header are native views (D2, D9), so task 1.2 was done without a `chrome://` page.
  - The colour checks of task 5.1 measure the drawn pixels (`AiPanelColourTest`: text at 4.5:1 or more, light and dark) in place of a token check in `test_brand.py`.
  - A pop-up from the provider's page (a sign-in window) opens through `NavigateParams`. `chrome::AddWebContents` would have made `//vietbrowser/browser/ai_panel` depend on `//chrome/browser/ui:ui`, a cycle that `gn check` refused.
- **Checks of the sources:**

  | Check | Result | Time |
  |---|---|---|
  | `apply.py --check` | 41 patches apply in order | 16 s |
  | `gn check out/linux-dev "//vietbrowser/*"` | passed, after the two fixes above | 2.6 s |
  | `verify.py strings`, `keys`, `brand` | passed: 29,152 strings; the keys; 102 brand files and 55 copies | 0.8 s, 3.2 s, 0.4 s |
  | `test_brand.py` | 65 of 65 | 0.6 s |
  | Script tests (`fork/scripts/tests`) | 300 run, 297 passed, 3 skipped (CairoSVG and Pillow are not installed) | 10.8 s |
  | `openspec validate --strict`, `add-ai-side-panel` and `add-ai-page-summary` | valid | 0.9 s each |

- **Build:** the first build with the panel took 3.6 min, 452 steps. The last, `-1797572723`, started 05:45 UTC, `chrome` and both test targets: 0 steps ("no work to do"), exit 0, 0.1 min, peak memory 3.7 GB.
- **Tests (task 6.1):**

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests` | 177 of 177 passed | under 1 s |
  | `vietbrowser_browser_tests`, all, headless, 6 jobs, no retries | 332 results: 323 passed and 9 `PRE_` steps; none failed, none skipped, none disabled | 122 s (124 s with the unit tests) |

  - 21 of the unit tests are the panel's: the provider list 6, the prompt builder 9, the navigation rules 4, the preferences 2.
  - 38 of the browser tests are the panel's, 48.4 s in all. 41 are the page summary's, which now runs from the panel.
  - The last full run before task 5.1 had 318 tests and the same 9 `PRE_` steps. The 5 new ones all ran and passed: `AiPanelTest.KeyboardOnly`, `AiPanelTest.ControlsNamed`, `AiPanelEnglishTest.ControlsNamed`, `AiPanelColourTest.TextContrast/Light` and `/Dark`.
  - `AiPanelTest.KeyboardOnly` reaches the button, opens the panel, chooses Claude, runs "Tóm tắt trang này" and agrees, with keys only (Tab, Shift+Tab, F6, Enter). `ControlsNamed` checks that every focusable control in the chooser, the header and the consent has a name, in Vietnamese and in English.
  - The slowest test is still `HealthTrafficTest.TrafficWhileOpen`, 60.8 s.
- **Idle traffic (task 2.4, scenario `ai-panel-idle` of `traffic_test.py`):**
  - The profile has Claude chosen, the panel is never opened, and 3 local tabs stay open for 300 s.
  - Run 1 (`~/vb-chromium/logs/traffic-20261218-132839`) found the choice gone. A browser started in a window for the first time applies the build's `initial_preferences` and replaces the profile's preferences. The scenario now marks the profile as past its first run.
  - Run 2 (`~/vb-chromium/logs/traffic-20261218-133821`), 304 s: the choice was still Claude at the end, and none of the 10 hosts of the provider list was contacted. `ai-side-panel/nothing-connects-before-the-user-asks#idle-browser` is verified on Linux.
  - Both runs saw 5 hosts, none unlisted. The 5 are Google's update hosts (`clients2.google.com`, `update.googleapis.com` and three `gvt1.com` hosts), pending on decisions 0.4(d) and 0.4(i). The script exits 1 for them, as it does in every first-run idle scenario; they are not the panel's.
- **Pictures:** 10 PNGs in `openspec/changes/add-ai-side-panel/review/`: the toolbar, the button, the window with the chooser, the header and the consent, each light and dark, taken by `AiPanelCaptureTest` and `AiPanelColourTest`. They show `about:blank` and test pages only, with no address or account.
- **Documents (task 5.2):**
  - A user page in Vietnamese and English, `docs/help/ai-panel.vi.md` and `ai-panel.en.md`: choosing a provider and signing in with one's own account, what a quick action sends and the consent, where the feature is off, that a page's text may hold instructions to the AI, and "Mở trong tab". Its names follow the interface's strings, which a script checked.
  - The capability map has a row in area E. Its counts are now 79 rows (MVP 56, V1 14, Future 9) and New development 7. The roadmap has row 34 and node `AIP`.
  - Every relative link in the four files resolves (checked by a script).
- **Not done here:** the owner's answers (0.1); the decision on the panel's permission prompts (task 2.3, design D5); Windows (1.1, 6.2); the sign-in run (6.3); macOS (6.4).

### 2026-12-17: the Health panel's own cost on Windows 11, 20 runs each (add-health-center, task 6.3)

- **Host:**
  - Builds: Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` and the cross-compiled `win-dev`.
  - Measures: the Windows 11 VM of the record below (QEMU with KVM, 8 processors, 16 GB, no battery, a 1920-wide screen), in its desktop session. Times are UTC.
  - The numbers are indicative. A VM is not a reference machine; those come with `add-performance-baseline`.
- **Kind of verification:**
  - Two manual browser tests, `HealthBudgetTest.MANUAL_OpeningAndFirstValues` and `HealthBudgetTest.MANUAL_CpuWhileOpen`.
  - `tools/windows-vm/guest/health-budgets.ps1` runs each with `--run-manual --gtest_repeat=20 --test-launcher-jobs=1`, one after the other, and collects the `health budget: {...}` lines each run prints.
- **How each measure is taken:**
  - **Panel visible:** from the click on the Health button to the bubble's widget being shown. Three cases:
    - "first": the first opening after the browser starts;
    - "warm", the budget's case: a new panel page, after the closed one is dropped (`HealthPanelController::DropClosedPanelPageForTesting`);
    - "kept page": reopened within 30 s, while the bubble still keeps the closed panel's page.
  - **First values and all values:** from the same click to the first update the panel's page receives, and to the update in which every value has arrived.
  - **CPU:** the CPU time of the browser process, every renderer and every child process (GPU, network, utilities), read once a second, as a percent of one core.
    - 10 s to settle, then 60 s closed, 60 s open, 60 s closed.
    - Added = open minus the mean of the two closed minutes.
  - **Memory:** the private footprint of the panel's renderer, from Chromium's memory instrumentation, at first values and after 60 s open.
- **Results, 20 runs each:**

  | Measure | Median | Range | Budget (design D4) | Result |
  |---|---|---|---|---|
  | Panel visible, warm | 62 ms | 43–143 ms | ≤ 500 ms, median of 20 | met |
  | Panel visible, first / kept page | 101 / 19 ms | 57–130 / 12–22 ms | — | recorded |
  | First values, warm | 65 ms | 49–144 ms | ≤ 2.5 s | met |
  | First values, first / kept page | 114 / 9 ms | 72–141 / 5–10 ms | — | recorded |
  | All values, warm | 2.07 s | 2.04–2.14 s | ≤ 2.5 s | met |
  | All values, first / kept page | 2.06 / 2.01 s | 2.04–2.13 / 2.01–2.02 s | — | recorded |
  | Added CPU while open, 60 s | 0.58% of one core | 0.43–0.75% | ≤ 1% | met |
  | Panel's renderer, at first values | 54.8 MB | 53.3–57.7 MB | ≤ 50 MB | **missed**, by 4.8 MB |
  | Panel's renderer, after 60 s open | 41.8 MB | 40.9–46.7 MB | ≤ 50 MB | met |

- **CPU, in detail:**
  - Closed before: 0.78% (0.67–1.22). Open: 1.17% (1.06–1.29). Closed after: 0.34% (0.31–0.52).
  - The first closed minute is higher than the last: the browser was still settling after its start.
  - Against the closed minute after alone, the added CPU is 0.80% median and 0.97% at most, still within 1%.
  - `resource-monitoring/measured-cost-within-budget#cpu-cost-while-open` is verified on this machine.
- **CPU while closed:** "none measurable" is checked by `HealthMetricsTest.PanelClosed`. Sampling stops within 2 s of the panel closing, and no value is produced after that. It passed on Windows in the record below.
- **The memory miss:**
  - The panel's own files are about 40 KB (`panel.html`, `panel.js`, `shared.js`, `format.js`, `health.css`), with Chromium's small `cr.js` helpers and no framework. Most of the 54.8 MB is the cost of a renderer process itself.
  - Not measured: an empty renderer's footprint on the same machine, for comparison.
  - The footprint falls by about 13 MB within the panel's first minute. Why was not looked into.
  - Nothing was changed for the miss. Whether the budget should apply after a settling time, or the panel's renderer should be made smaller, is open.
- **A trial on the Linux host first** (one run of each, 206 s, not a budget measure): opening about 45 ms, all values about 2.0 s, added CPU 0.11%, the panel's renderer 51.8 MB, then 40.8 MB.
- **Builds:**

  | Build | Start | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `linux-dev-1797527011` | 17:03 | exit 1: `ChildProcessData` has no `GetProcess` | 0.3 min | 9.0 GB |
  | `linux-dev-1797527059` | 17:04 | 4 steps, exit 0 | 0.6 min | 8.0 GB |
  | `win-dev-1797527326` | 17:08 | 12 steps, exit 0 | 0.8 min | 8.7 GB |

- **Into the VM, after a restart of the VM:** staging 19 s; unpacking 80 s, of which the download took 14 s and the extraction 42 s.
- **Runs:**
  - `MANUAL_OpeningAndFirstValues`: 20 of 20 passed, 15.6–16.6 s each, 329 s in all, from 17:23.
  - `MANUAL_CpuWhileOpen`: 20 of 20 passed, 191.6–192.0 s each, 3834 s in all, until 18:32.

### 2026-12-17: the Health work on Windows 11: every test, its traffic and real memory pressure (add-health-center, task 6.2)

- **Host:**
  - Builds: Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` and the cross-compiled `win-dev`.
  - Tests: the Windows 11 VM (QEMU with KVM, 8 processors, 16 GB, no battery, a 1920-wide screen), in its desktop session. Times are UTC.
- **Kinds of verification:**
  - The test binaries in the VM.
  - For real memory pressure, the built `chrome.exe` driven by ChromeDriver, because browser tests run without Chromium's memory pressure monitor.
  - For traffic, a watch from outside the browser on its connections, beside the test's own request log.
- **Not verified:**
  - The battery scenario `#laptop-on-battery`: the VM has no battery. It waits for a Mac laptop (task 6.5).
  - A real screen reader: NVDA is not installed in the VM.
  - Windows' "Text size" setting and its contrast themes.
  - The D4 budgets (task 6.3).
- **First Windows run, 15:47, 654 s of tests:** 279 results: 271 passed, 5 failed, 3 crashed. Each cause, and what changed:
  - **A crash in the product, 3 tests** (`HealthCenterTest.OpeningFromTheToolbar`, `.ClosingWithTheKeyboard`, `.UnpinnedButton`).
    - Closing the panel before the pages' first CPU reading came back stopped Chromium's CPU tracker before its first reading. That fails a CHECK in `CPUProportionTracker::Stop`.
    - The fix, in `metrics_source.cc`: the tracker is stopped only when it is tracking.
    - New test `HealthMetricsTest.ViewerLeavesBeforeTheFirstReading`. Without the fix it crashes on Linux at the same CHECK (0.9 s); with the fix it passes.
  - **The toolbar captures, 2 tests** (`HealthCaptureTest.ToolbarWithAndWithoutTheMark/Light`, `/Dark`).
    - On Windows, `ui::GrabViewSnapshot` copies the window with `PrintWindow`. Here that gave the toolbar's background without its buttons: a white picture in light mode.
    - The test now takes the compositor's copy (`ui::GrabWindowSnapshotAura`), as on Linux.
  - **`HealthRowsTest.ACpuHeavyPage`.** The busy tab was already first before any tab had a CPU value, and the test stopped waiting there. It now waits for the value too.
  - **`HealthActionsStayInsideTest.NoActionOnOtherApplications`.**
    - Only the time of the other application's `Default` folder differed: 22.273 s before, 22.274 s after. Its files were unchanged.
    - The cause: Windows' folder listing gives a folder's time from a copy that NTFS updates later.
    - The test now reads each entry's own record. On Windows the other application's process is `PING.EXE`; before, that part ran on Linux only.
  - **`HealthAccessibilityTest.ColoursInLightAndDarkMode`, dark mode.**
    - Seven button texts measured 2.56:1. The bubble keeps the panel's page for 30 s, so the switch to dark mode reached that page as a change, and the check measured the buttons' 220 ms colour transition half-way.
    - "Xem chi tiết", which has no transition, passed.
    - The check now waits for running transitions.
    - A user who switches to dark mode and reopens the panel within 30 s sees the button colours fade for 220 ms.
  - **Made for Windows before that run:**
    - `HealthMetricsTest.BatteryAsThisComputerReportsIt` follows what the system reports, in place of a Linux-only check.
    - The display-scale test uses `--force-device-scale-factor` off Ozone.
    - `HealthSaversTest.SwitchAndSettingsAgree` asks whether the device has a battery.
    - One sign-compare error in `health_values_unittest.cc` was fixed.
- **Builds:**

  | Build | Start | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `linux-dev-1797495682` | 08:21 | exit 1: a test helper missing | 0.3 min | 5.3 GB |
  | `linux-dev-1797495720` | 08:22 | exit 1: unreachable code on Linux | 0.3 min | 5.0 GB |
  | `linux-dev-1797495751` | 08:22 | 2 steps, exit 0 | 0.5 min | 5.4 GB |
  | `win-dev-1797495811` | 08:23 | exit 1: sign-compare | 0.2 min | 4.7 GB |
  | `win-dev-1797521223` | 15:27 | 2362 steps, exit 0 | 16.5 min | 31.5 GB |
  | `linux-dev-1797523167` | 15:59 | 2238 steps, exit 0, with the fix taken out to prove the new test | 14.3 min | 32.9 GB |
  | `linux-dev-1797524065` | 16:14 | 3 steps, exit 0, the fix back | 0.3 min | 8.8 GB |
  | `win-dev-1797524129` | 16:15 | exit 1: target names given as labels | 0.1 min | 3.3 GB |
  | `win-dev-1797524191` | 16:16 | 9 steps, exit 0 | 1.1 min | 11.1 GB |

- **Into the VM:**
  - Staging took 21.4 s, then 19 s: 5235 files, 3.16 GB.
  - Unpacking took 126 s.
  - During the second unpack, at 16:19, QEMU stopped with exit code 139. It was not out of memory, and the host had 31 GB free; the cause was not found. Restarting took 145 s and unpacking again 98 s.
- **Tests after the fixes:**

  | Run | Result | Time |
  |---|---|---|
  | Windows `vietbrowser_unittests` | 155 of 155 passed. The 156th, `VietBrowserStoredKeyNamesTest.LinuxSecretStoreNames`, is Linux-only. | 33 s |
  | Windows `vietbrowser_browser_tests`, all, 1 job, no retries | 280 passed, and 8 `PRE_` steps; none failed, skipped or disabled | 659 s |
  | Linux, the 6 changed tests, 3 times | 18 of 18 passed | 10.8 s |
  | Linux `vietbrowser_unittests` | 156 of 156 passed | 0.5 s |
  | Linux `vietbrowser_browser_tests`, all, headless, 4 jobs | 284 passed, and 8 `PRE_` steps; none failed, skipped or disabled | 160.5 s |

  - Windows runs the Linux tests except four that are Linux-only: `AboutPageTest.LinuxBuildSaysItIsNotForGeneralUse`, `BrowserFrameTest.GtkThemeOnLinux`, `IdentityTest.LinuxIdentifiersAreVietBrowsers` and `VietnameseInputTest.CompositionTools`.
  - 59 of the tests are Health tests, in 28 fixtures, on both systems.
- **No battery (`#desktop-without-a-battery`):** on Windows, `HealthMetricsTest.BatteryAsThisComputerReportsIt` logged "the system reports 0 batteries, external power on" and "battery value absent". The Energy Saver switch is not shown.
- **Traffic, panel and page open for 60 s:**
  - `HealthTrafficTest.TrafficWhileOpen` passed on Windows in 61.6 s. The browser's own request log shows no request.
  - Watch from outside (`tools/windows-vm/guest/health-traffic.ps1`): 99 looks in 61.7 s, over 9 processes.
    - No TCP connection of any kind.
    - One UDP endpoint, bound to all addresses on port 5353 (mDNS). The browser process opened it 1.2 s after it started, before the panel opened.
  - The same watch over 21 tests that do not use Health (20.9 s, 34 looks, 109 processes) also saw that endpoint.
  - So Health opens no new connection. The mDNS endpoint belongs to the browser itself: probably Chromium's local discovery or WebRTC's mDNS responder, to be identified under `add-privacy-center`.
- **Real memory pressure** (`tools/windows-vm/guest/health_memory_pressure.py`, the built `chrome.exe` in a new profile, `--lang=vi`; 16,344 MB of memory, 13,508 MB free before; job 63 s):

  | Phase | Free memory | Status read | After |
  |---|---|---|---|
  | Before | 13,508 MB | "Ổn định" | |
  | Moderate (Windows: 1000 MB or less) | 809 to 848 MB | "Hơi chậm", "Máy đang thiếu bộ nhớ" | 3.2 s |
  | Critical (Windows: 400 MB or less) | 300 to 1070 MB, moved by Windows' paging | "Đang quá tải", "Máy đang thiếu bộ nhớ" | 20.2 s |
  | Given back | 14,964 MB | "Ổn định" | 3.1 s |

  - The first run of this check stopped its critical phase at the first reading, still "Hơi chậm". Each phase now waits for its own status.

### 2026-12-17: every test of the Linux build after the Health work, and the Health user page (add-health-center, tasks 5.1 and 6.1)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No code or patch changed since the task 4.2 record; task 5.1 changed documents only.
- **Kinds of verification:** Linux headless runs. Windows (tasks 6.2, 6.3) and macOS (task 6.5) are not run yet.
- **Task 5.1, documents:**
  - roadmap row 33, `add-health-center`, V1 [P], and node `HC` in the dependency graph;
  - a capability-map row in area D, "Browser health", New development, V1 [P]. The counts are now 78 rows (MVP 56, V1 13, Future 9) and New development 6;
  - a user page in English and Vietnamese, `docs/help/health.en.md` and `health.vi.md`: how to open the panel, what it shows and leaves out, the actions, and that it measures only while open and keeps and sends nothing. Its wording follows the panel's own strings.
  - Every relative link in the four files resolves (checked by a script). `openspec validate add-health-center --strict`: valid, 0.9 s.
- **Build:** `-1797495245`, started 08:14 UTC, both test targets, 0 steps ("no work to do"), exit 0, 0.2 min, peak memory 3.4 GB.
- **Tests:**

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests` | 156 of 156 passed | 0.9 s |
  | `vietbrowser_browser_tests`, all, headless, 4 jobs, no retries | 291 results: 283 passed and 8 `PRE_` steps; none failed, none skipped, none disabled | 160.7 s |

  - 58 of the 283 are Health tests, in 28 fixtures. The slowest test is `HealthTrafficTest.TrafficWhileOpen`, 61.1 s, which keeps the panel and the page open for 60 s.
  - None is newly skipped. The last full run before the Health work (the page summary record of 2026-12-16 below) had 12 tests skipped for want of a window system; no run since task 1.1 has skipped any.

### 2026-12-16: the Health panel and page with a keyboard and a screen reader, on Linux (add-health-center, task 4.2)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:**
  - Linux headless runs only, with Chromium's accessibility in its complete mode, which is what a screen reader is given.
  - No screen reader was run. The trees below are what NVDA, VoiceOver or Orca would read from.
  - Contrast is computed from the drawn colours, by WCAG 2.2's formula.
- **Not verified yet:**
  - A real screen reader: NVDA on Windows (task 6.2) and VoiceOver on macOS (task 6.5).
  - The 200% display scale on a real screen. Here it is a headless screen of 2560 x 1720 pixels at scale 2 (`--screen-info`).
  - Windows' "Text size" setting, and Windows' contrast themes.
  - Settings' font size, which Chromium does not apply to chrome:// pages (design D5).
  - The owner's review of the wording (task 6.4).
- **What the check found, and what changed** (design D5, "[V, task 4.2]"):
  - **The panel ran off the screen.** At 200% display scale, on a screen of 1280 x 860 dip, it ran 86 dip past the bottom, and "Xem chi tiết" was out of sight. The same happens at 100% on a 1366 x 768 screen.
    - The browser now gives the panel the room under its button: new `getMaxHeight`, in `health_ui.cc`.
    - The panel's middle scrolls between its header and its footer, which stay in view.
  - **The page's sort buttons read their arrow:** "Bộ nhớ ↓". The arrow is now drawn only; `aria-sort` gives the order.
  - **The close button was read twice,** as its name and again as its description. It now has a title only.
  - **Smaller fixes:** the page's three tables are named by their headings. A card's empty second line, and an empty list of incognito and other-profile rows, are hidden.
  - **A timer can fire early.** Two announcements came 9999.1 to 9999.8 ms apart. The status line now waits out the rest of the 10 s.
  - **Settings' font size does not reach either surface:** Chromium keeps chrome:// pages at their default font size.
    - The page grows with page zoom, and was checked at 200%.
    - The panel, like the toolbar, grows with the display scale, and was checked at 200%.
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797440024` | 16:53 | exit 1: `profile()` is `GetProfile()` on a window; a criteria struct copied | 0.3 min | 5.1 GB |
  | `-1797440058` | 16:54 | `vietbrowser_browser_tests`, 2 steps, exit 0 | 0.5 min | 6.2 GB |
  | `-1797440237` | 16:57 | `chrome` and the tests, 15 steps, exit 0 | 0.5 min | 5.6 GB |
  | `-1797440438` | 17:00 | the same, 15 steps, exit 0 | 0.5 min | 5.6 GB |
  | `-1797440660` | 17:04 | `chrome` and both test targets, with `getMaxHeight`, 17 steps, exit 0 | 0.5 min | 6.6 GB |
  | `-1797440847` | 17:07 | the tests, 2 steps, exit 0 (a diagnostic, since removed) | 0.5 min | 5.9 GB |
  | `-1797440914` | 17:08 | the tests, 2 steps, exit 0 | 0.5 min | 5.7 GB |
  | `-1797441225` | 17:13 | `chrome` and the tests, with the 10 s guard, 15 steps, exit 0 | 0.5 min | 5.6 GB |
  | `-1797441492` | 17:18 | the tests, 2 steps, exit 0 | 0.5 min | 5.8 GB |

- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `gn gen` and `gn check //vietbrowser/*` | passed. The tests depend on `//ui/accessibility`, `//ui/accessibility:ax_base` and `//ui/display`; `//ui/accessibility/platform` is not visible to them, and comes through `//ui/accessibility`. | 3.6 s |
  | `apply.py --check` | every patch already applied; 40 patches, 524 Chromium files touched | 15.9 s |
  | `xtb_ids.py` | 157 messages, all translated; no string added | 0.1 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 9.3 s |
  | `openspec validate add-health-center --strict` | valid | 0.9 s |

- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | The new tests, first run | 3 of 5. Failed: the text did not double at Settings' font size of 32 px (Chromium keeps chrome:// pages at 16 px); the page's tree had a control without a name (below), and the test took an action's result region for a second status region | 22.3 s |
  | The 6 new tests, 3 times, before the 10 s guard | 18 of 18 | 30.7 s |
  | Health tests, 3 times, with the guard and a 10 000 ms bound | 173 of 174: `AtMostOnceEveryTenSeconds` measured 9999.8 ms once (below) | 201.9 s |
  | Health tests, 3 times (58 tests) | 174 of 174 | 201.7 s |
  | `vietbrowser_browser_tests`, all | 283 passed (and 8 `PRE_` steps), none skipped, none disabled, none failed | 159.9 s |
  | `vietbrowser_unittests` | 156 of 156 | 0.5 s |

  - **The unnamed control** was a snapshot taken before the renderer had sent its last updates. Taken again after the next update, it had every name ("Cho 3 tab không dùng ngủ khoảng 174 MB"). The test now takes the tree once it has settled, up to 5 times.
  - **The 9999.8 ms:** the test's observer notes each change a fraction of a millisecond after it. The bound is now 9999 ms, 1 ms of tolerance. With the guard, the status line counts at least 10 000 ms by its own clock.
- **What the tests check** (Vietnamese interface; the times are over the 3 runs):
  - `KeyboardOnly` (covers `language-and-accessibility#keyboard-only`), 1.6 s.
    - The panel is opened with the keyboard: the toolbar, then Enter on the Health button. Tab then goes through every control once, in document and reading order, each with its focus ring and in view, until the focus comes back.
    - No control is left unreached. Each stop is announced with its name and its state:

      ```
      button "Đóng"
      toggleButton "Bộ nhớ" pressed
      toggleButton "CPU" not-pressed
      button "Cho ngủ Heavy"
      button "Cho ngủ Same"
      button "Cho 2 tab không dùng ngủ khoảng 149 MB"
      button "Đóng 1 tab trùng"
      button "Xóa tệp lưu tạm khoảng 2 KB" collapsed
      switch "Tiết kiệm bộ nhớ" not-checked
      button "Xem chi tiết"
      ```

    - Enter on "Cho ngủ Heavy" puts the tab to sleep. Space on the switch turns Memory Saver on, and the screen reader is told it is checked. Enter on "Xem chi tiết" opens the page.
    - On the page, Tab goes through its 12 controls the same way: the three sort buttons ("Bộ nhớ", "CPU", "Mạng"), the row and action buttons, the switch, "Trình quản lý tác vụ", "Cài đặt hiệu suất" and "Xóa dữ liệu duyệt web".
  - `WhatAScreenReaderIsGiven`, 3.1 s: every control in the panel and the page has a name. No picture is met: the trend lines are hidden from screen readers, with their values in text. Each surface has one polite live region for its status (`#live`), and the page's tables have column headers. The panel's tree, without the nodes that only group others:

    ```
    rootWebArea "Sức khỏe trình duyệt"
      header
        heading "Sức khỏe trình duyệt" level 1
        button "Đóng"
      main
        strong "Ổn định"
        "VietBrowser dùng 348 MB, 0,5% bộ nhớ"
        status #live live:polite
        descriptionList
          term "CPU"; definition "17%"; definition "Máy tính", "Trình duyệt 0,2%"
          term "Bộ nhớ"; definition "24,3 GB / 62,7 GB"; definition "Máy tính", "Trình duyệt 348 MB"
          term "Ổ đĩa"; definition "Còn trống 327,9 GB"
        region "Tab và tiện ích dùng nhiều nhất"
          heading "Tab và tiện ích dùng nhiều nhất" level 2
          group "Sắp xếp theo"
            toggleButton "Bộ nhớ" pressed
            toggleButton "CPU" not-pressed
          list
            "Heavy", "Bộ nhớ" "125 MB", "CPU" "0%", button "Cho ngủ Heavy"
            "Same", "Bộ nhớ" "25 MB", "CPU" "0%", "Tab đang xem"
            "Same", "Bộ nhớ" "24 MB", "CPU" "0%", button "Cho ngủ Same"
        button "Cho 2 tab không dùng ngủ khoảng 149 MB"
        button "Đóng 1 tab trùng"
        status #duplicates-result live:polite
        button "Xóa tệp lưu tạm khoảng 2 KB" collapsed
        "Tiết kiệm bộ nhớ"
        switch "Tiết kiệm bộ nhớ" not-checked
      footer
        button "Xem chi tiết"
    ```

    The lines joined with ";" and "," are on separate lines in the dump. "Bộ nhớ" and "CPU" before each row's values are the hidden labels a screen reader reads.
  - `ColoursInLightAndDarkMode`, 1.3 to 2.1 s, with the system's colour scheme set to light, then to dark.
    - Every text is at least 4.5:1 against what is behind it, or 3:1 when large. The focus ring and each switch are at least 3:1.
    - 47 checks on the panel, 102 on the page.
    - The lowest, light: 6.07:1 on the panel (the Memory Saver switch, off), and 5.57:1 on the page (the summary line).
    - The lowest, dark: 6.61:1 on the panel (the close cross), and 6.14:1 on the page ("Cho ngủ").
  - `AtMostOnceEveryTenSeconds`, 20.7 to 21.0 s.
    - Two status changes within 2 s give one announcement, "Hơi chậm. Máy đang thiếu bộ nhớ", inside the polite live region. It comes 9 994 to 10 006 ms after the panel's first status. That is a lower bound, as the first status is drawn before the panel is shown.
    - A change just after it, back to "Ổn định", is announced 10 000.0 to 10 003.8 ms later.
  - `PageAtTwoHundredPercent`, 1.3 to 1.6 s: the page at 200% zoom, 632 CSS px across the 1280 dip window. There is no sideways scrolling and no text cut, every control is within the width, and Tab reaches all 12 in reading order, in view.
  - `PanelAtTwiceTheDisplayScale`, 1.0 to 1.8 s: `devicePixelRatio` is 2.
    - The bubble, 394 x 788 at 796,72, now fits the 1280 x 860 work area. Before the fix it was 394 x 874.
    - The header and the footer are in view, and the middle scrolls.
    - Nothing is cut, and Tab reaches all 10 controls, each scrolled into view.

### 2026-12-16: the Health panel and page drawn, in Vietnamese and English, on Linux (add-health-center, task 4.1)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:** Linux build and local runs only. No paid call, no network use: the pages come from a local test server, and the traffic test refuses every other request. The panel and the page were also captured headless, light and dark, and looked at; the captures are not kept.
- **Not verified yet:**
  - Keyboard order, screen-reader names, dark mode and 200% text in the real bubble (task 4.2).
  - The D5 mockup's "Close" on a tab row and "Off" on an extension row are not built: no scenario covers them, and the owner decides (design D5).
  - "2,5 GB" is checked on the panel's formatter for 2.5 GiB. The browser in the test used about 190 MB, so the drawn values checked against the formatter read "VietBrowser dùng 193 MB, 0,3% bộ nhớ" and "Trình duyệt 193 MB".
  - "khoảng 1,2 GB" reads "khoảng 1,3 GB" here: seven tabs of 160 MB.
  - The traffic test records HTTP and HTTPS requests, through Chromium's URL loader interceptor. The panel's and the page's CSP (`connect-src 'none'`) also blocks other connections; they are not recorded.
  - The restart test lists the profile folder's names, not the contents of Chromium's own files.
  - Windows and macOS (task 6.2), and the owner's review of the wording (task 6.4).
- **What was added:**
  - The panel and the page as drawn: `format.js`, `shared.js`, `panel.html` and `panel.js`, `page.html` and `page.js`, `health.css` (design D2, D5).
  - 64 strings in English and Vietnamese, 8 of them with a count; the Vietnamese catalog now has 157 translations, one for each message.
  - The page receives each tab's window and the browser's other parts by kind, and answers `openTaskManager` and `openPerformanceSettings`.
  - Undo reopens each tab at its place without selecting it, so the panel stays open and the tab in front stays in front (design D8). Found by `CloseDuplicatesThenUndo`; task 3.3's test now checks the tab in front too.
  - `vietbrowser_browser_tests` has its own main, a copy of Chromium's with one change: 90 s a test unless `--test-launcher-timeout` says otherwise, for the 60-second traffic scenario.
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797436675` | 15:57 | `chrome` and both test targets, 43 steps, exit 0 | 0.6 min | 9.4 GB |
  | `-1797437602` | 16:13 | exit 1: `GURL::host()` gives a `string_view`, not a `string` | 0.3 min | 4.8 GB |
  | `-1797437632` | 16:13 | the three targets, exit 0 | 0.5 min | 6.0 GB |
  | `-1797437777` | 16:16 | `vietbrowser_browser_tests`, exit 0 | 0.5 min | 5.8 GB |
  | `-1797437918` | 16:18 | the three targets, with the Undo fix, exit 0 | 0.5 min | 6.6 GB |
  | `-1797438202` | 16:23 | `vietbrowser_browser_tests`, exit 0 | 0.5 min | 5.6 GB |
  | `-1797438615` | 16:30 | the three targets, 34 steps, exit 0 | 0.6 min | 9.4 GB |
  | `-1797438801` | 16:33 | `chrome`, 13 steps, exit 0 | 0.1 min | 3.4 GB |
  | `-1797438833` | 16:33 | the three targets, nothing left to build, exit 0 | 0.1 min | 3.2 GB |

- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `gn gen out/linux-dev` | passed | 3.6 s, with `gn check` |
  | `gn check //vietbrowser/*` | passed | 1.0 s |
  | `apply.py --check` | every patch already applied; nothing to write; 40 patches, 524 Chromium files touched | 16.2 s |
  | `xtb_ids.py` against the Vietnamese catalog | 157 messages, 157 translations, none missing | 0.1 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 9.9 s |
  | `openspec validate add-health-center --strict` | valid | 0.9 s |

- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | Health tests, before the new tests | 38 of 38 | 21.8 s |
  | The 14 new tests, first run | 12 of 14. `CloseDuplicatesThenUndo` crashed: the panel had closed after Undo, a fault in Undo, now fixed. `SleepInactiveTabsPreviewAndResult` read the button before the next update; the test now waits for it. | 66.8 s |
  | The drawn and duplicate tests, after the fixes | 10 of 10 | 17.9 s |
  | Health tests, 3 times (`--gtest_repeat=3`) | 156 of 156 | 186.2 s |
  | `vietbrowser_browser_tests`, all | 277 passed (and 8 `PRE_` steps), none skipped, none disabled, none failed | 147.8 s |
  | `vietbrowser_unittests` | 156 of 156 | 0.5 s |

- **What the tests check** (Vietnamese interface unless said; times over the 3 runs):
  - `OpeningThePage` (covers `full-health-page#opening-the-page`), 3.1 s: "Xem chi tiết" opens the page in a new tab of the panel's window. It lists the four tabs of the profile, in two windows, each with "Cửa sổ 1" or "Cửa sổ 2", memory in MB, CPU in %, network per second and a state; a tab in the background reads "Đang hoạt động" with "Cho ngủ". With no extension the page reads "Không có tiện ích nào"; the main process reads "1 tiến trình".
  - `VietnameseNumberFormat` (covers `language-and-accessibility#vietnamese-number-format`), 2.9 s: the panel's language is `vi`; its formatter gives "2,5 GB" for 2.5 GiB and "3,5%"; the summary and the browser's memory drawn from an update equal the formatter's text for that update's values.
  - `ValuesAndTheCpuOrder` (tasks 2.1 and 2.2 on the panel), 2.9 to 3.2 s: CPU, memory and disk cards with values (in one run: CPU "16%", "Trình duyệt 4,5%"; memory "24,5 GB / 62,7 GB", "Trình duyệt 347 MB"; disk "Còn trống 327,9 GB"), and no battery card on this computer. The heavy tab leads by memory; "CPU" puts the busy tab first, with the toggle pressed.
  - `IncognitoTabsRow` (covers `incognito-tabs-open`), 0.9 to 1.0 s: one row "2 tab ẩn danh" with its memory; no incognito title in the panel.
  - `SleepButtonAndAReasonInItsPlace` (task 3.1 on the panel), 5.0 s: the heavy tab's row has "Cho ngủ", named "Cho ngủ Heavy" for screen readers; the tab playing sound reads "Đang phát âm thanh" with no button. "Cho ngủ" puts the tab to sleep, and its row then gives the asleep state; the sound plays on.
  - `SleepInactiveTabsPreviewAndResult` (covers `preview-and-result`), 3.4 to 3.7 s: "Cho 7 tab không dùng ngủ", "khoảng 1,3 GB"; then "Đã giải phóng khoảng 1,3 GB", the seven tabs asleep, and the button reads that no tab can sleep.
  - `CloseDuplicatesThenUndo` (covers `same-page-open-three-times` and `#undo`), 12.8 s: "Đóng 2 tab trùng", then "Đã đóng 2 tab. Hoàn tác"; "Hoàn tác" gives "Đã mở lại 2 tab", the tabs at their places, the tab in front still in front and the panel open. Closed again, "Hoàn tác" shows for 10.02 s, and the tabs stay closed.
  - `ClearWithItsSizeAndAConfirmation` (task 3.4 on the panel), 0.9 to 1.3 s: "Xóa tệp lưu tạm" with "khoảng 4 MB"; the confirmation reads "Xóa ảnh và tệp đã lưu tạm? Thông tin đăng nhập, lịch sử, mật khẩu và dữ liệu trang web vẫn được giữ lại." with the focus on "Xóa"; then "Đã xóa tệp lưu tạm", "khoảng 0 B", and the site's sign-in cookie kept.
  - `MemorySaverSwitch`, 0.8 to 0.9 s, and `EnergySaverSwitch`, 0.8 to 1.4 s (`switch-and-settings-agree`): "Tiết kiệm bộ nhớ" turns on and off with the setting; no Energy Saver without a battery; with the test battery, "Tiết kiệm pin" turns the other way with its setting.
  - `ManagedSwitch` (covers `#managed-by-policy`), 1.8 to 2.1 s: "Do tổ chức của bạn quản lý" under the switch; the switch is described by it and marked unavailable, and a click changes nothing.
  - `TrafficWhileOpen` (covers `traffic-while-open`), English interface, 60.8 s: the page in front and the panel over it for 60.0 s, 30 updates; no request at all. A request made afterwards is recorded, so the recorder works.
  - `PRE_ReopeningAfterARestart` and `ReopeningAfterARestart` (covers `nothing-kept-nothing-sent#reopening-after-a-restart`), English interface, 11.3 to 11.6 s and 0.3 to 0.4 s: the page viewed until its CPU and memory trends hold 3 points or more (3 to 5 in the runs), then closed. No new file in the profile folder is named for Health; the six new ones are Chromium's (`Network Persistent State`, `Preferences`, `Secure Preferences`, `WebStorage`, its `QuotaManager` and journal). After the restart, at the first update, no trend holds more points than the page has had updates.
  - `AWebPageCannotReachThem` (covers the requirement's "web pages cannot open, embed or script them"), English interface, 2.6 to 2.9 s: a web page fetches, embeds in a frame and opens in a window both `chrome://vietbrowser-health/` and the panel's address, then navigates to the page. Each fetch is refused, no frame in any window shows either, the web page stays where it was and has no `chrome.send`.

### 2026-12-16: clearing cached files, and the Memory Saver and Energy Saver switches, on Linux (add-health-center, task 3.4)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:** Linux build and local runs only. No paid call, no network use: the pages come from a local test server.
- **Not verified yet:**
  - The panel draws no "Clear cached files" button, confirmation or switches yet. The tests send the requests they will send. Task 4.1 draws them and checks the scenarios again.
  - The cache in the test held 4 MiB, not the scenario's 840 MB.
  - "Settings > Performance shows Memory Saver on" is checked through the setting Settings reads, with its own `chrome.settingsPrivate`, not on its drawn switch.
  - The policy for Energy Saver, `BatterySaverModeAvailability`, is not tested; the scenario's policy, for Memory Saver, is.
  - "No action on other applications" is checked on two other applications' folders that the test creates, and on one process it starts. The whole disk is not listed.
  - Windows and macOS (task 6.2).
- **What was added:**
  - `cache_files`: the size of the cached images and files, and clearing them through the call Delete browsing data makes for "Cached images and files" alone (design D9).
  - `savers`: the two switches, read and written through Chromium's managers and the Local State settings of Settings > Performance (D10).
  - The panel and the page answer `getCachedFiles`, `clearCachedFiles`, `openDeleteBrowsingData`, `getSavers`, `setMemorySaver` and `setEnergySaver`, and receive `savers-changed`.
  - One string, "Managed by your organization" / "Do tổ chức của bạn quản lý" (93 Vietnamese translations).
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797435658` | 15:41 | `chrome` and both test targets, 31 steps, exit 0 | 0.5 min | 9.7 GB |
  | `-1797435749` | 15:42 | `vietbrowser_browser_tests`, exit 0 | 0.5 min | 6.0 GB |

- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `gn gen out/linux-dev` | passed | 2.7 s |
  | `gn check //vietbrowser/*` | passed | 1.0 s |
  | `apply.py --check` | every patch already applied; nothing to write; 40 patches, 524 Chromium files touched | 16.0 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 9.6 s |
  | `openspec validate add-health-center --strict` | valid | 0.9 s |

- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | The 6 new tests, first run | 5 of 6. `SwitchAndSettingsAgree` timed out after 30 s: the test's wait for `savers-changed` returned its own promise, which `ExecJs` waited for. It now returns nothing. | 31.3 s |
  | The 6 new tests, after the fix | 6 of 6 | 3.1 s |
  | Health tests, 3 times (`--gtest_repeat=3`) | 114 of 114 | 68.0 s |
  | `vietbrowser_browser_tests`, all | 263 passed (and 7 `PRE_` steps), none skipped, none failed | 120.0 s |
  | `vietbrowser_unittests` | 154 of 154 | 0.5 s |

- **What the tests check** (times over the 3 runs):
  - `ClearingKeepsTheUserSignedIn` (covers `#clearing-keeps-the-user-signed-in`), 0.8 to 1.3 s: signed in to a site with a cookie, with its own data in `localStorage`, in history, and a file of 4 MiB in the cache, fetched twice and asked of the server once. The size before is 4.0 MiB; "clear" answers "cleared" and 0 B. The file then comes from the server again, and the cookie, the history entry and the site's data are still there.
  - `DeleteBrowsingDataForAnythingMore`, 0.8 s: the request opens `chrome://settings/clearBrowserData` in the window.
  - `SwitchAndSettingsAgree` (covers `#switch-and-settings-agree`), 0.8 to 0.9 s: the panel turns Memory Saver on, and Settings reads it on, at the level it had. Settings turns it off, and the open panel hears it. With no battery, as on this computer, there is no Energy Saver switch, and a request does not change the setting.
  - `EnergySaverAndSettingsAgree` (covers `#switch-and-settings-agree`), 0.8 to 0.9 s: on a laptop on battery, simulated with Chromium's test battery, the switch appears. Off, then on, are read by Settings as "off" and "on at 20%". "On whenever unplugged", chosen in Settings, reads on, and the panel's "on" keeps it.
  - `ManagedByPolicy` (covers `#managed-by-policy`), 0.9 s: with the policy `HighEfficiencyModeEnabled` set to false, the switch is off and managed, Settings shows it enforced, the string reads "Managed by your organization", and a request to turn it on leaves it off.
  - `NoActionOnOtherApplications` (covers `#no-action-on-other-applications`), 2.4 to 3.1 s: two other applications' folders, a profile with cookies, history and a cache, one next to the browser's folder and one elsewhere, and one other process. Every action is used: put a tab to sleep, put inactive tabs to sleep, close duplicates and undo, count and clear the cache from the panel and from the page, both switches, and Delete browsing data. Afterwards, every file and folder of the two other applications has the same size and time, none is added or gone, and the process still runs.

### 2026-12-16: closing duplicate tabs, with Undo, on Linux (add-health-center, task 3.3)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:** Linux build and local runs only. No paid call, no network use: the pages come from a local test server.
- **Not verified yet:**
  - The panel and the page draw no "Close duplicate tabs" button or Undo notice yet. The tests send the requests their buttons will send. Task 4.1 draws them and checks the scenarios again, with the 10 seconds of Undo.
  - Of the states that keep a duplicate open, the tests produce one: a page asking "leave site?". The others come from task 3.1's states.
  - Windows (task 6.2).
- **What was added:**
  - `close_duplicates`: the duplicate finder over the profile's normal windows, with the window of the panel or the page as the window in use; closing through the tab strip's normal close path, which runs the page's own steps and records the tab in Recently closed; Undo through those tab-restore entries (design D8).
  - The finder (task 3.2) now leaves tabs in use open and counts them.
  - The panel and the page receive how many tabs would close and how many stay in use, and answer `closeDuplicateTabs` and `undoCloseDuplicateTabs`.
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797434560` | 15:22 | `chrome` and both test targets, exit 0 | 0.5 min | 6.5 GB |
  | `-1797434658` | 15:24 | `vietbrowser_browser_tests`, with step logs in one test, exit 0 | 0.5 min | 5.6 GB |
  | `-1797434751` | 15:25 | `vietbrowser_browser_tests`, exit 0 | 0.5 min | 6.0 GB |

- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `gn gen out/linux-dev` | passed | 2.6 s |
  | `gn check //vietbrowser/*` | passed | 1.0 s |
  | `apply.py --check` | every patch already applied; nothing to write; 40 patches, 524 Chromium files touched | 16.1 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 10.7 s |
  | `openspec validate add-health-center --strict` | valid | 0.9 s |

- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | `DuplicateTabsTest.*` | 6 of 6, of which 1 is new: a tab in use stays and is counted | under 1 ms each |
  | `vietbrowser_unittests` | 154 of 154 | 0.5 s |
  | `HealthDuplicatesTest.*`, first run | 2 of 3. `ALeaveSitePromptStopsItsClose` timed out after 30 s: the step logs showed that the close and the prompt worked, and that the test's end could not close the window, as the two pages asked again. The test now removes their prompt before it ends. | 32.3 s |
  | `HealthDuplicatesTest.*`, after the fix | 3 of 3 | 3.4 s |
  | Health tests, 3 times (`--gtest_repeat=3`) | 96 of 96 | 61.1 s |
  | `vietbrowser_browser_tests`, all | 257 passed (and 7 `PRE_` steps), none skipped, none failed | 122.9 s |

- **What the tests check:**
  - `SamePageOpenThreeTimesThenUndo` (covers `#same-page-open-three-times` and `undo-closing-duplicates#undo`), 2.9 to 3.1 s: one page in three tabs across two windows. The panel of the window in use counts 2 to close and 0 in use; after "close", the active tab stays, the two others are gone, and Recently closed has 2 more tabs. After "undo", both are back in the second window at their places, the tab order is as before, and Recently closed is as before.
  - `DifferentFragmentsAreNotDuplicates` (covers `#different-fragments-are-not-duplicates`), 2.9 to 3.1 s: `#inbox` and `#sent` count 0, and "close" closes nothing.
  - `ALeaveSitePromptStopsItsClose`, 1.8 to 2.1 s: of two tabs of a page with a "leave site?" prompt, the one to close asks; the answer reads 0 closed, 1 waiting, nothing to undo; the user stays, and both tabs are still open.

### 2026-12-16: the duplicate tab finder, on Linux (add-health-center, task 3.2)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:** unit tests only, on lists of tabs written in the tests. No browser runs: the finder is a pure function that nothing in the browser calls yet.
- **Not verified yet:** reading the real tab strips into the finder, closing the tabs, the "leave site?" prompt and Undo are task 3.3.
- **What was added:** `health/duplicate_tabs` (design D8): tabs whose addresses are identical, "#" part included, make a group; web pages and local files only; in each group the tab that stays is the active tab of the window in use, otherwise a pinned tab, otherwise the one used most recently; pinned tabs are never closed.
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797434217` | 15:17 | `vietbrowser_unittests`, exit 0 | 0.2 min | 4.7 GB |

- **Checks:** `gn gen` and `gn check //vietbrowser/*` passed (2.6 s and 1.0 s); `openspec validate add-health-center --strict` valid (under 1 s).
- **Tests:**

  | Run | Result | Time |
  |---|---|---|
  | `DuplicateTabsTest.*` | 5 of 5, all new | under 1 ms each |
  | `vietbrowser_unittests` | 153 of 153 | 0.5 s |

- **What the tests check:**
  - `TheSamePageThreeTimesKeepsTheActiveTab` (covers `#same-page-open-three-times`): three tabs of one address across two windows; the active tab of the window in use stays, though not the most recent, and the two others are to close.
  - `OnlyIdenticalAddressesIncludingTheFragment` (covers `#different-fragments-are-not-duplicates`): `#inbox` and `#sent`, two queries, and `http` and `https` are not duplicates; the same `#inbox` twice is, and so are `https://Example.vn` and `https://example.vn/`.
  - `APinnedTabStaysAndIsNeverClosed`: a pinned tab stays when the active tab is not in the group, is kept when it is, and two pinned tabs leave nothing to close.
  - `OtherwiseTheMostRecentlyUsedStays`.
  - `TheBrowsersOwnPagesNeverCount`: `chrome://`, `about:blank`, extension pages, `data:` and empty addresses never count; `file://` does.

### 2026-12-16: putting tabs to sleep, one or all inactive ones, on Linux (add-health-center, task 3.1)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:** Linux build and local runs only. No paid call, no network use: the pages come from a local test server.
- **Not verified yet:**
  - The panel and the page draw no buttons, reasons or results yet. The tests read the rows they receive and send the requests their buttons will send. Task 4.1 draws them and checks these scenarios again.
  - Of the 16 states a tab can have besides "can sleep", the tests produce four: current tab, asleep, playing audio and unsaved input. The others (camera or microphone, screen sharing, PDF, pinned, notifications and so on) come from the same mapping of Chromium's reasons, untested one by one.
  - Reloading when the tab is selected: Chromium reloads a tab selected in the window in use. The tests run several windows at once, so the test sets its window as that one with Chromium's own test hook.
  - Windows (task 6.2).
- **What was added:**
  - `tab_sleep`: whether each tab can sleep, from Chromium's Memory Saver rules without their 10 minutes after a tab was last seen; Chromium's 30 reasons grouped into 16 states with words; "sleep this tab" and "sleep inactive tabs", through Chromium's discard, only for the viewer's own profile and never for incognito windows (design D7).
  - Each tab row carries its state; the panel and the page receive the preview: how many tabs would sleep and the sum of their memory.
  - The adapter adds each tab asleep, which Chromium no longer measures, with 0 memory and 0% CPU.
  - Two requests the panel and the page answer, `sleepTab` and `sleepInactiveTabs`, each with the number of tabs and the memory freed.
  - 16 state texts, with their Vietnamese translations.
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797433387` | 15:03 | stopped: a test used `profile()`, which `BrowserWindowInterface` does not have | 0.4 min | 9.7 GB |
  | `-1797433438` | 15:04 | `chrome` and both test targets, exit 0 | 0.5 min | 6.5 GB |
  | `-1797433587` | 15:06 | the same, after the fixes below, exit 0 | 0.5 min | 6.9 GB |
  | `-1797433691` | 15:08 | `vietbrowser_browser_tests`, exit 0 | 0.4 min | 6.1 GB |
  | `-1797433820` | 15:10 | `vietbrowser_browser_tests`, exit 0 | 0.5 min | 5.5 GB |

- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `gn gen out/linux-dev` | passed | 2.6 s |
  | `gn check //vietbrowser/*` | passed; once refused an include of `resource_coordinator/utils.h`, then passed with the test's two new deps | 1.0 to 1.1 s |
  | `apply.py --check` | every patch already applied; nothing to write; 40 patches, 524 Chromium files touched | 16.1 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 11.7 s |
  | `openspec validate add-health-center --strict` | valid | 0.9 s |

- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | Health unit tests (`HealthValuesTest`, `MetricsHubTest`, `HealthLevelTest`) | 39 of 39, of which 4 are new | 0.2 s |
  | `vietbrowser_unittests` | 148 of 148 | 0.8 s |
  | `HealthSleepTest.*`, first run | 2 of 4. `SleepingAHeavyTab`: the tab asleep had no row, as Chromium measures nothing for it; the adapter now adds it. `SleepingAllInactiveTabsSkipsAForm`: the key press did not reach the field of a newly opened tab; the test now types in the first tab, as Chromium's own test does. | 31.3 s |
  | `HealthSleepTest.*`, second run | 3 of 4. The tab did not reload when selected: the test's window was not the window in use (see above). | 5.3 s |
  | `HealthSleepTest.*`, third run | 4 of 4 | 5.0 s |
  | Health tests, 3 times (`--gtest_repeat=3`), first | 84 of 87: `ValuesWhileOpen` failed 3 times, as the panel's new key `sleepInactive` was not in its list of allowed keys. It is now. | 54.9 s |
  | Health tests, 3 times, after the fix | 87 of 87 | 59.3 s |
  | `vietbrowser_browser_tests`, all | 254 passed (and 7 `PRE_` steps), none skipped, none failed | 115.1 s |

- **Measured in the tests:**
  - `SleepingAHeavyTab` (covers `#sleeping-a-heavy-tab`), 4.9 to 5.2 s: a background tab holding 100 MB measured 125.0 to 125.1 MiB. After "Sleep" it stayed in the tab strip with its title, and its row read "asleep" with 0 MiB at the next update; Chromium's estimate of the memory freed was 125.0 MiB. Selected, it reloaded, with `document.wasDiscarded` true. The current tab's row read "current tab", and a request to put it to sleep did nothing.
  - `TabPlayingAudio` (covers `#tab-playing-audio`), 5.0 to 5.2 s: a background tab playing a tone has the state "playing audio", whose English text is "Playing audio" (Vietnamese "Đang phát âm thanh"), is not counted in the preview, and a request to put it to sleep did nothing: it kept playing.
  - `SleepingAllInactiveTabsSkipsAForm` (covers `#sleeping-all-inactive-tabs-skips-a-form`), 2.9 to 3.1 s: of five background tabs, the one with a typed, unsent field has the state "unsaved input"; the preview counts 4; "sleep inactive tabs" put the 4 to sleep, and the form kept its text.
  - `PreviewAndResult` (covers `#preview-and-result`), 5.0 s: seven background tabs, a preview of 7 tabs and 168.5 to 168.6 MiB, equal to the sum of their rows; all 7 asleep after the action, with an estimate freed equal to the preview; then a preview of 0.

### 2026-12-16: the status line from its four inputs, on Linux (add-health-center, task 2.3)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. One new patch: 0042.
- **Kinds of verification:** Linux build and local runs only. No paid call, no network use. The memory pressure is simulated with `MemoryPressureListener::SimulatePressureNotification`, as Chromium's own tests do; the free disk space is set by the test; the battery comes from a test battery sampler.
- **Not verified yet:**
  - The real memory-pressure signal and the real battery: Linux has no memory-pressure evaluator in Chromium, and this computer has no battery. Both are checked on Windows in task 6.2; the macOS battery in task 6.5.
  - The full page does not yet show the status line (it still reads "Đang kiểm tra…"); the panel does, and the tests read the words drawn in the panel. Task 4.1 draws the page.
- **What was added:**
  - `health_level`: the status from the four inputs of design D6. Memory pressure moderate gives "Hơi chậm" and critical "Đang quá tải"; the heavy-tab check as before; free disk space under 5 GiB gives "Hơi chậm" and under 1 GiB "Đang quá tải"; on battery power, 20% or less gives "Đang quá tải". The worst input is named; on a tie, the first in that order.
  - `health_status`: one `SystemStatus` shared by the button and the panel. It listens to memory pressure and the battery only while something is subscribed, and reads the free disk space every 5 minutes and when the panel opens, on a background thread. It tells its subscribers only when the status or the cause changes.
  - Patch 0042 (`base/memory/memory_pressure_listener.h`): a listener tag for the Health Center, numbered 1000 so that a new Chromium tag does not take the same number.
  - Three cause texts, with their Vietnamese translations: "Máy đang thiếu bộ nhớ", "Ổ đĩa sắp đầy", "Pin sắp hết".
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797431712` | 14:35 | `base` rebuilt after patch 0042, 3,664 steps; stopped at the link: `gn gen` had not run after the new `:level` target | 9.7 min | 28.6 GB |
  | `-1797432330` | 14:45 | stopped: `size_t` used without `<cstddef>` | 0.1 min | not recorded |
  | `-1797432359` | 14:46 | `chrome` and both test targets, exit 0, 12 steps | 0.6 min | 8.7 GB |
  | `-1797432437` | 14:47 | `vietbrowser_browser_tests` after the test fix, exit 0 | 0.5 min | 5.8 GB |

- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `gn gen out/linux-dev` | passed | 6.1 s |
  | `gn check //vietbrowser/*` | passed | 1.0 s |
  | `apply.py --check` | every patch already applied; nothing to write; 40 patches, 524 Chromium files touched | 16.5 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 10.3 s |
  | `openspec validate add-health-center --strict` | valid | 1.0 s |

- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | `HealthLevelTest.*`, `HealthValuesTest.*` and `MetricsHubTest.*` | all passed; `HealthLevelTest` is new, with 7 tests | 0.1 s |
  | `vietbrowser_unittests` | 144 of 144 | 0.6 s |
  | Health tests, first run | 22 passed, 3 crashed: the new tests set the heavy-tab check to healthy, and Chromium's test hook refuses to report a level the check already has. The tests no longer set it; it starts healthy. | 14.6 s |
  | Health tests, after the fix | 25 of 25 | 14.7 s |
  | Health tests, 3 times (`--gtest_repeat=3`) | 75 of 75 | 41.8 s |
  | `vietbrowser_browser_tests`, all | 250 passed (and 7 `PRE_` steps), none skipped, none failed | 111.7 s |

- **Measured in the tests:**
  - `LowMemoryOnTheComputer` (covers `#low-memory-on-the-computer`), 0.8 to 1.0 s: critical pressure gives "Đang quá tải" with "Máy đang thiếu bộ nhớ"; moderate gives "Hơi chậm"; back to none gives "Ổn định" with no cause.
  - `NothingWrong` (covers `#nothing-wrong`), 0.8 to 0.9 s: every input normal gives "Ổn định" and no cause.
  - `DiskAlmostFull`, 0.8 to 0.9 s: 3 GiB free gives "Hơi chậm" with "Ổ đĩa sắp đầy".
  - `BatteryLowOnBatteryPower`, 0.8 s (4 runs): 15% and not plugged in shows the alert mark on the button, with "Pin sắp hết" in its tooltip.

### 2026-12-16: the heaviest tabs and extensions, and incognito kept private, on Linux (add-health-center, task 2.2)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:** Linux build and local runs only. No paid call, no network use: the pages come from a local test server, and the extension is written by the test.
- **Not verified yet:**
  - The panel and the page draw no rows yet. The tests read the rows they receive. Task 4.1 draws them, with the order toggle and the words "2 tab ẩn danh", and checks these scenarios again.
  - Other profiles are checked by unit tests only; no browser test opens a second profile.
  - Windows (task 6.2).
- **What was added:**
  - `health_values`: the rows of the viewer's profile (tabs with their titles, and extensions the user installed), incognito tabs as one row of counts and totals, other profiles as one row each, and the heaviest five by memory and by CPU (design D5, D12).
  - `metrics_source`: each tab's profile and title; an incognito tab's title is never read. Each renderer process without a tab is matched to the extension it runs through `ProcessMap`; Chromium's own extensions count as the browser.
  - The panel receives the heaviest rows in both orders, and the page every row. Each receives only its own profile's titles.
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797431184` | 14:26 | stopped: a test joined a `string_view` to a C string; every other file built | 0.3 min | 6.7 GB |
  | `-1797431213` | 14:26 | `chrome` and both test targets, exit 0 | 0.4 min | 5.6 GB |
  | `-1797431292` | 14:28 | `vietbrowser_browser_tests`, exit 0 | 0.4 min | 6.1 GB |

- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `gn gen out/linux-dev` | passed | 2.7 s |
  | `gn check //vietbrowser/*` | passed | 1.0 s |
  | `apply.py --check` | every patch already applied; nothing to write; 39 patches, 523 Chromium files touched | 17.9 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 11.6 s |
  | `openspec validate add-health-center --strict` | valid | under 1 s |

- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | `HealthValuesTest.*` and `MetricsHubTest.*` | 28 of 28, of which 7 are new and one was replaced | 0.1 s |
  | `vietbrowser_unittests` | 137 of 137 | 1.1 s |
  | Health tests, first run | 20 of 21. `ValuesWhileOpen` failed: it allowed only the 2.1 keys. It now allows the rows' keys and checks that no address is sent. | 15.0 s |
  | Health tests, 3 times (`--gtest_repeat=3`) | 63 of 63 | 40.4 s |
  | `vietbrowser_browser_tests`, all | 246 passed (and 7 `PRE_` steps), none skipped, none failed | 112 s |

- **Measured in the tests:**
  - `ACpuHeavyPage` (covers `#a-cpu-heavy-page`), 2.9 s: the busy tab, in the background, is first in CPU order, at 4.16 to 4.17% of the 24-core computer (3 runs), which is one core.
  - `AnExtensionWithABackgroundWorker` (covers `#an-extension-with-a-background-page`), 2.6 to 3.1 s: an unpacked Manifest V3 extension with a service worker is the page's only extension row, with its name, memory and CPU.
  - `IncognitoTabsOpen` (covers `#incognito-tabs-open`), 2.9 to 5.0 s: two incognito tabs are one row with `tabs` 2 and their memory. The panel's values contain neither tab's title, address, test server address or tab id; the normal window's tab title is there.

### 2026-12-16: the measurements and patch 0041, on Linux (add-health-center, task 2.1)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. Patch 0041 is new.
- **Kinds of verification:** Linux build and local runs only. No paid call, no network use: the download test uses a local test server. The battery tests install a test battery sampler; this machine has no battery.
- **Not verified yet:**
  - Windows: patch 0041's Windows socket lines and the time-left code, which is built on Windows and macOS only (task 6.2).
  - A Mac laptop's battery (task 6.5).
  - The panel and the page draw no values yet: the tests read the values the page receives. Drawing them is task 4.1.
  - The cost budgets of D4 (task 6.3).
- **What was added:**
  - `health/health_values`: the values as plain structs, and the functions that build them (each process once, CPU as a share of the whole computer, the network speed from two readings, the battery level, the page's dictionary).
  - `health/metrics_hub`: starts measuring for the first viewer, stops when the last one leaves, reads every 2 s, one reading at a time.
  - `health/metrics_source`: the one adapter over Chromium's sources (Task Manager observer, resource attribution, `CpuProbe`, `SysInfo`, battery sampler, the network service's counters, the device's battery monitor).
  - The panel and the page subscribe while they are visible, through the message `observeMetrics` and the event `metrics-changed`.
  - Patch 0041 (10 files, +38 lines): the network service counts the bytes its sockets send, as it already counts the bytes received, and `NetworkService.GetNetworkActivity` returns both. A first patch that split the Task Manager's network use was dropped: the Task Manager counts a request's bytes only when it completes (design D3).
  - A fix to task 1.1: a panel reopened within 30 s did not appear. The bubble reuses the closed panel's page, and the page asked to be shown only when it loaded. It now asks each time it becomes visible, as Tab Search does (design D3).
- **Builds:**

  | Build | Start (UTC) | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797429182` | 13:53 | stopped: `base/containers/contains.h` no longer exists (now `std::ranges::contains`) | 0.1 min | 4.7 GB |
  | `-1797429600` | 14:00 | stopped: a missing include for `base::DoNothing` in a unit test | 0.1 min | 4.5 GB |
  | `-1797429752` | 14:02 | `vietbrowser_unittests`, 276 steps, exit 0 | 2.5 min | 27.3 GB |
  | `-1797429932` | 14:05 | stopped: two test calls to older APIs (`JSONReader::Read`, `profile()`) | 1.1 min | 21.5 GB |
  | `-1797430019` | 14:07 | `chrome` and both test targets, exit 0 | 0.7 min | 8.3 GB |
  | `-1797430304` | 14:11 | the reopening fix, 13 steps, exit 0 | 0.1 min | 3.7 GB |
  | `-1797430504` | 14:15 | `vietbrowser_browser_tests`, the timing taken at the hub, exit 0 | 0.4 min | 5.6 GB |

- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `gn gen out/linux-dev` | passed | 2.7 s |
  | `gn check` on `//vietbrowser/browser/health/*`, `//services/network:network_service` and `//vietbrowser/*` | passed | about 1 s each |
  | `apply.py --check` | every patch already applied; nothing to write; 39 patches, 523 Chromium files touched | 18.2 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 12.5 s |
  | `openspec validate add-health-center --strict` | valid | under 1 s |

- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests` | 131 of 131, of which 22 are new: 13 for the values and 9 for the hub on a fake source | 1.9 s |
  | Health tests, first run | 17 of 18. `PanelClosed` failed: the reopened panel did not appear (the bug fixed above) | 39.4 s |
  | Health tests, after the fix | 18 of 18 | 11.1 s |
  | `vietbrowser_browser_tests`, all | 243 passed (and 7 `PRE_` steps), none skipped, none failed | 116 s |
  | Health tests, after the timing change | 18 of 18 | 12.5 s |
  | The 10 Health metric and panel tests, 3 times (`--gtest_repeat=3`) | 30 of 30 | 26.8 s |

- **Measured in the tests:**
  - First values 0.34 s after the click (332 to 346 ms over 4 runs), all values 2.34 s after it (2,332 to 2,344 ms), with the Task Manager's first refresh.
  - A download from the local test server, started in a background tab before the panel opened: 320 KB/s, then 525 KB/s at the next update (4 runs: 320 to 331, then 524 to 534 KB/s).
  - After the panel closes, the measuring stops within 2 s, and no reading comes in the next 4 s.
  - New tests: `ValuesWhileOpen` 2.9 s; `PanelClosed` 8.9 s (covers `#panel-closed`); `PageInABackgroundTab` 2.6 s; `DownloadInProgress` 5.2 s (covers `#download-in-progress`); `NoBatteryOnThisPlatform` 2.9 s; `BatteryValueIsAbsent` 2.9 s (covers `#a-value-the-platform-cannot-provide`); `BatteryLevelNotCharging` 2.9 s.

### 2026-12-16: the Health icon and toolbar captures, on Linux (add-health-center, task 1.3)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:** Linux build and local runs only. No paid call. One network use: the Lucide icon and its metadata were read from GitHub (two public files and the latest-release record).
- **Not verified yet:** Windows (task 6.2). The design owner has not chosen the icon (task 0.1): Lucide's `activity` is the proposed one.
- **What was added:**
  - The Health icon: Lucide's `activity.svg`, unchanged, in `fork/branding/icons/` with its origin and licence (ISC) in `manifest.json` (design D11). `brand.py` writes it as `vietbrowser_frame_health.icon`.
  - `brand.py`: a manifest entry may have `"replaces": null`, for VietBrowser's own icon. It is then written to the overlay only, and the header of the file says so. Two new script tests cover the Lucide source and an icon written to the overlay only.
  - The Health button and its app menu item use the icon. The alert mark of task 1.2 is unchanged.
- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `brand.py generate` | 1 output written (`vietbrowser_frame_health.icon`) and the manifest; 101 outputs | 0.7 s |
  | `brand.py check` | passed, no findings | under 1 s |
  | `apply.py --check` | every patch already applied; nothing to write; 38 patches, 513 Chromium files touched | 16.2 s |
  | `gn check //vietbrowser/*` | passed | about 1 s |
  | `fork/scripts` tests | 294 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before). First run: `test_verify` expected 100 brand files; it now expects 101. | 10.7 s |
  | `test_brand.py` with the brand tools (`~/.venvs/vietbrowser-brand`) | 65 run, OK, none skipped | 0.4 s |

- **Build** `-1797427986` (13:33 UTC): `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests`, exit 0, 0.5 min, peak 8.1 GB.
- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | Health tests, with `--vb-capture-dir` | 11 of 11. `OpeningFromTheToolbar` and `UnpinnedButton` now also check the icon of the button and of the menu item. `HealthCaptureTest.ToolbarWithAndWithoutTheMark/Light` 1.1 s and `/Dark` 1.0 s check that the mark's centre pixel is vs-danger. | 5.3 s |
  | `vietbrowser_unittests` | 109 of 109 | 0.4 s |
  | `vietbrowser_browser_tests`, all | 236 passed (and 7 `PRE_` steps), none skipped, none failed | 103 s |

- **Captures:**
  - Location: `openspec/changes/add-health-center/review/`. There are 8 files: `health-toolbar-<mode>[-alert].png` (the whole toolbar) and `health-button-<mode>[-alert].png` (its right end), for light and dark.
  - How they were made: the browser test above, headless, with pixel output at scale 2, a new profile and `--force-dark-mode` for dark.
  - What they show: the pulse icon after the download button, and the red dot at its bottom right, ringed in the toolbar's colour, in both modes. The address bar shows `about:blank`; there is no IP address or personal data.

### 2026-12-16: the Health button's alert mark and patch 0040, on Linux (add-health-center, task 1.2)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. Patch 0040 is new.
- **Kinds of verification:** Linux build and local runs only. No network use, no paid call. The tests drive the browser's heavy-tab check through its test hooks; a real CPU load, which the check measures over a minute, was not used.
- **Not verified yet:**
  - Windows (task 6.2).
  - The look of the mark in captures, light and dark, with the Health icon (task 1.3). The button still uses Chromium's Performance icon.
  - The other three inputs of the status line (task 2.3).
  - Several windows at once. Each window keeps its own mark, but no test opens a second window.
- **What was added:**
  - `health/health_status.{h,cc}` (target `:status`): it follows `PerformanceDetectionManager` for CPU, memory and network, the first input of design D6. It gives the level and the cause in words.
  - The alert mark: a dot in the token vs-danger, ringed in the toolbar's colour, with the tooltip "Sức khỏe trình duyệt: <cause>". It is shown only for "Đang quá tải" ("Overloaded"). It goes when the status recovers or the user opens the panel. An unpinned button is shown while it has the mark.
  - The panel's status line: "Ổn định", "Hơi chậm" or "Đang quá tải", and the cause. It is sent by the handler (`getStatus`, then `status-changed` while the panel is open).
  - 8 strings in Vietnamese and English; `kVietSoftDanger` in `vietsoft_colors.h`, written by `brand.py`.
  - Chromium's own alert is off by default while the feature is on. The overlay changes the Local State default with `PrefService::SetDefaultPrefValue` when a window's Health action is made, with no patch (design D6).
  - Patch 0040 (2 files, +14 lines): `PerformanceDetectionManager::NotifyStatusObserversForTesting`, beside Chromium's hook for the heavy-tab list. Only the tests call it.
- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `brand.py generate` | 1 output written (`vietsoft_colors.h`) and the manifest | 0.9 s |
  | `brand.py check` | passed, no findings | 0.1 s |
  | `apply.py --check` | every patch already applied and checked on its own; nothing to write; 38 patches, 128 patched files, +1,363 −129 lines, 513 Chromium files touched | 16.3 s |
  | `gn check` on `//vietbrowser/*`, `//chrome/browser/ui:browser_actions_impl`, `//chrome/browser/ui/toolbar:impl`, `//chrome/browser/ui/webui:configs`, both `user_tuning` targets of `//chrome/browser/performance_manager` | first run: the test target lacked `performance_controls` (fix 2); then all passed | about 1 s each |

- **Builds** (`build.py linux-dev --detach`; start times in UTC, 2026-12-16):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797427109` (13:18) | `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 1: fix 1 below | 0.4 min | 13.7 GB |
  | `-1797427164` (13:19) | the same | exit 0 | 0.6 min | 10.2 GB |
  | `-1797427234` (13:20) | `vietbrowser_browser_tests` | exit 0, with the pin and unpin checks | 0.4 min | 5.5 GB |
  | `-1797427375` (13:22) | both | exit 0, after fix 2 | 0.2 min | 5.6 GB |

- **Found and fixed during this run:**
  1. Test: `ui_test_utils::BringBrowserWindowToFront` does not exist in Chromium 156. The test waits with `WaitForBrowserSetLastActive` instead, because Chromium shows its alert only in the last active window.
  2. The test includes Chromium's alert button header, so its target now depends on `//chrome/browser/ui/views/performance_controls`.
- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | `HealthCenter*:HealthAlert*` | 9 of 9: `ABackgroundTabBecomesHeavy` 0.9 s, `TheUserLooks` 0.9 s, `UnpinnedButtonWithTheMark` 2.4 s, `ChromiumAlertIsOffByDefault` 0.9 s, `TheHeavyTabCheckStillRuns` 0.7 s, `ChromiumAlertKeepsItsDefault` 0.7 s, and the 3 tests of task 1.1 | 3.3 s |
  | `UnpinnedButtonWithTheMark`, with pinning and unpinning while the mark shows | 1 of 1, the mark stays | 2.9 s |
  | `vietbrowser_unittests` | 109 of 109 | 0.3 s |
  | `vietbrowser_browser_tests`, all | 234 passed (and 7 `PRE_` steps), none skipped, none failed | 100 s |
  | `fork/scripts` tests | 292 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 10.7 s |

  Scenarios covered on Linux:
  - `health-center/alert-on-the-button#a-background-tab-becomes-heavy`: the mark and the tooltip appear, "Hơi chậm" gives no mark, and Chromium's alert button stays hidden.
  - `#the-user-looks`: opening the panel clears the mark, and the status line reads "Overloaded" with "A tab is using a lot of CPU". The line follows the check while the panel is open. The mark comes back only when the status becomes overloaded again.
  - Chromium's own alert does not appear: tested with its demonstration mode, where only the setting decides. It is hidden by default, and it appears once the user turns the setting on. With the feature off, the default stays true.
  - The heavy-tab check still reports with the setting off.

### 2026-12-16: the Health button, its panel shell and patch 0039, on Linux (add-health-center, task 1.1)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. Patch 0039 is new; patch 0003 has one more resource ID range, and VietBrowser's string range grows from 100 to 200 IDs.
- **Kinds of verification:** Linux build and local runs only. No network use, no paid call.
- **Not verified yet:** Windows (task 6.2); the Health icon (task 1.3: the button uses Chromium's Performance icon until then); captures and wording (task 6.4). The panel shows only its title, a close button, "Đang kiểm tra…" ("Checking…") and "Xem chi tiết" ("See details"); its values come with tasks 2.1 to 4.1.
- **What was added:**
  - `//vietbrowser/browser/health`: the feature `kVietBrowserHealthCenter` (on), the action and its panel controller, the panel `chrome://vietbrowser-health.top-chrome/` in a WebUI bubble, the page `chrome://vietbrowser-health/`, their resources, and 4 strings in Vietnamese and English.
  - The button is pinned by default after the download button (`frame/frame_defaults.cc`).
  - Patch 0039 (9 files, +61 lines): the command `IDC_VIETBROWSER_HEALTH` (40901), the action `kActionShowVietBrowserHealth`, the item under "Công cụ khác" ("More tools") above Performance, the two WebUI configs and 3 `BUILD.gn` dependencies. No line of patches 0022 or 0036 is touched, nor any line next to one.
  - The panel's WebUI name is not added to Chromium's histograms: the overlay has its own `WebUIContentsWrapperT` for the panel (design D2).
- **Patch and dependency checks:**

  | Check | Result | Time |
  |---|---|---|
  | `rebase.py refresh` of patch 0003 | 2 files rewritten from the checkout | under 1 s |
  | `apply.py --check` | every patch already applied and checked on its own; nothing to write; 37 patches, 126 patched files, +1,349 −129 lines, 511 Chromium files touched | 16.5 s |
  | `gn check` on `//vietbrowser/*`, `//chrome/browser/ui:browser_actions_impl`, `:browser_command_controller_impl`, `//chrome/browser/ui/toolbar:impl`, `//chrome/browser/ui/webui:configs` | first run: `toolbar:impl` lacked `health:features` (fix 4); then all passed | about 1 s each |

- **Builds** (`build.py linux-dev --detach`; start times in UTC, 2026-12-16):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797425186` (12:46) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 1: fix 1 below | 2.4 min | 22.9 GB |
  | `-1797425360` (12:49) | the same | exit 0 | 2.0 min | 23.4 GB |
  | `-1797425567` (12:52) | `vietbrowser_browser_tests` | exit 0 (test with debug output) | 0.4 min | 5.7 GB |
  | `-1797425705` (12:55) | the same | exit 0: fix 2 | 0.4 min | 5.6 GB |
  | `-1797425839` (12:57) | the same | exit 0 (debug output) | 0.4 min | 5.5 GB |
  | `-1797425911` (12:58) | the same | exit 0: fix 3 | 0.4 min | 5.8 GB |
  | `-1797425962` (12:59) | the same | exit 0, includes sorted | 0.4 min | 5.6 GB |
  | `-1797426136` (13:02) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 0, after fix 4 | 0.1 min | 3.4 GB |

- **Found and fixed during this run:**
  1. `GetBubbleWidget()` was `const` but returned the observed widget, which is not. It is no longer `const`.
  2. Test: a toolbar button takes the keyboard focus only while the toolbar has it. The test now enters the toolbar with the button focused, as Alt+Shift+T and the arrow keys do.
  3. Test: content's `SimulateKeyPress` did not reach the panel's page. The test sends Esc to the panel's page directly, as Chromium's own test of the bubble's contents does (`webui_contents_wrapper_unittest`).
  4. `app_menu_model.cc` includes `health/features.h`: `:features` is now a public dependency of `health:entry`.
- **Tests** (headless, 4 jobs, no retries):

  | Run | Result | Time |
  |---|---|---|
  | `HealthCenterTest.*`, first run | 2 passed; `ClosingWithTheKeyboard` failed at the start (fix 2) | 31 s |
  | `HealthCenterTest.*` and `BrowserFrame*` | 32 of 32: `OpeningFromTheToolbar` 0.9 s, `UnpinnedButton` 2.1 s, `ClosingWithTheKeyboard` 0.8 s | 8 s |
  | `vietbrowser_unittests` | 109 of 109 | under 1 s |
  | `vietbrowser_browser_tests`, all | 228 passed (and 7 `PRE_` steps), none skipped, none failed | 106 s |
  | `fork/scripts` tests | 292 run, OK, 3 skipped (CairoSVG and Pillow not installed, as before) | 10.9 s |

  Scenarios covered on Linux: `health-center/health-button-in-the-toolbar#opening-from-the-toolbar`, `#unpinned-button` and `#closing-with-the-keyboard`. In the last one the focus was on the Health button once the panel closed. The headless platform has no window manager, so the return of the focus after a real window activation is checked on Windows (task 6.2).

### 2026-12-16: the page summary panel in the VietSoft pack's style (add-ai-page-summary task 3.5)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` and `win-dev`, and the Windows 11 virtual machine of 2026-12-13. No patch changed.
- **Change, at the owner's request:** the panel used the pack's tokens only; it now uses its Card, Button, Message and Badge too, at the pack's compact density (design D9). Only `summary.css` and `summary.js` changed, with `SummaryPanelContrastTest`. No paid call: the Windows run used the test-mode gateway.
- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `SummaryPanelContrastTest` and the other contrast tests | 21 colour pairs of the panel, light and dark, all at or above their minimum | |
  | `fork/scripts` tests | 292, OK, 3 skipped (the brand artwork tests, CairoSVG is not installed) | 13.3 s |
  | `apply.py --check` | OK: 36 patches, 126 patched files, 511 Chromium files touched | |
  | `linux-dev` build `-1797391472` | exit 0, peak 3.5 GB | 0.2 min |
  | `vietbrowser_unittests`, Linux | 109 of 109 | 0.4 s |
  | `AiPageSummary*:AiSummary*`, Linux, headless | 39 of 39 | 10.0 s |
  | `vietbrowser_browser_tests`, Linux, headless, 4 jobs | 225 results: 213 passed, 12 skipped (they need a window system) | 104.5 s |
  | `win-dev` build `-1797391672` (`chrome`, `mini_installer`, both test targets) | exit 0, peak 4.8 GB | 0.2 min |
  | Staging and unpacking in the virtual machine | 5,237 files, 3.20 GB; unpack exit 0 | 24 s and 123 s |
  | `vietbrowser_unittests.exe`, `--interactive` | 108 of 108 | 2 s of tests |
  | `AiPageSummary*:AiSummary*`, `--interactive --jobs 1` | 39 of 39, none skipped | 41 s of tests |

- **Screenshots** in `.vb-results/ai-page-summary/2026-12-16/vietsoft-style/`, which is not committed:
  - every step (idle, consent, working, summary, declined, unavailable, failed) in light and dark mode, from a static copy of the page with the built stylesheet and sample text, in the built browser, headless, 380 px wide;
  - the consent and a summary in the browser in Windows 11, against the test-mode gateway (a Vietnamese Wikipedia page; the fake model's points);
  - `so-sanh-truoc-sau.png`: the Amazon run of 2026-12-15 before, and the same text in the new style.
- **Development installer:** `windows/VietBrowser-0.1.0-dev-Setup-x64.exe`, 163,011,072 bytes, SHA-256 `6305cfe89a772a2eab0150c2cdda0bfb384f1c11f191b7092476ebbc4eb1ae8e`, not signed, not committed, and not installed in this run (the tests ran on the staged build). The one of 2026-12-15 20:39 is in `windows/2026-12-15-2039/`.
- **Not changed:** the side panel's own header ("Bản tóm tắt trang" and its close button), which Chromium draws, and the page summaries section in settings, which follows Chromium's settings pages.

### 2026-12-15: page summaries on a shopping site, amazon.com, in Windows 11 (add-ai-page-summary, after task 5.2)

- **Host:** the installed `win-dev` build with patch 0038, Chromium 156.0.8078.149, in the Windows 11 virtual machine; the gateway on the Linux host. A new profile with `--lang=vi`. No code changed.
- **Run, at the developer's request:** amazon.com, a search for "books about Vietnam", a summary of the results page, then of the page of one book from the results ("Lions of Medina", Kindle edition). No CAPTCHA. Amazon showed a delivery country from the network location, not an address.
- **Paid calls**, model `claude-opus-5-5`, "Gateway" being the gateway's own time:

  | Page | Gateway | Bytes sent | Tokens in / out | Cost |
  |---|---|---|---|---|
  | Search results | 5.71 s | 21,440 | 12,798 / 590 | 0.063 USD |
  | One book | 7.47 s | 19,552 | 11,057 / 682 | 0.058 USD |

  - **Budget:** about 0.61 USD of the 1 USD used in all.
  - **Gateway log:** one line per call, with sizes, tokens and times. "amazon", "medina", "vietnam" and "http" appear in none of them.
- **Summaries:** both in Vietnamese and true to the pages: the results page as a list of books on the Vietnam War and Vietnamese history, with titles and authors; the book page with its subject, its 494 pages and publication date, its price and its rating.
- **Sources** (7 clicked):

  | Page | Source | Result |
  |---|---|---|
  | Search results | point 1: starts with "EN Hello, sign in" | no highlight, no scroll |
  | Search results | point 2: ends with "Price, product page SGD 12.95 SGD 12." | no highlight, no scroll |
  | Search results | point 3: starts with "92 List: SGD 26.00" | no highlight, no scroll |
  | Book | point 2, first: a sentence of the description | scrolled, and exactly that sentence highlighted |
  | Book | point 2, second: a sentence in the part of the description that "Read more" hides | found, but mostly under the fold, and the page's own layout overlapped afterwards |
  | Book | point 3, first: from a review quote through the product details | scrolled, the whole run highlighted |
  | Book | point 3, second: "… with 88 percent savings -88%S$2." | no highlight |

- **Likely causes, not yet confirmed in the page's markup:**
  - **Text that is not on the screen.** The page text has words the page does not show, such as "Price, product page", "List: SGD 26.00" and "with 88 percent savings": probably Amazon's text for screen readers. Claude quotes them, and Chromium's search of the visible page cannot find them.
  - **Small boxes on one line.** "EN" (the language menu) and "Hello, sign in" are separate boxes in Amazon's header, but the page text puts them on one line, so the start text spans two boxes and does not match.
  - **Product listings** come out as one long line each, so a source is a long run of prices and labels rather than a sentence.
- **Video and screenshots** in `.vb-results/ai-page-summary/2026-12-15/amazon/`, which is not committed: `ai-page-summary-amazon-2026-12-15.mp4`, 199 s with Vietnamese captions; the full recording, `…-full.mp4`, 370.8 s; screenshots `01` to `13`.

### 2026-12-15: the VietBrowser icon on Windows, patch 0038, and five feature screenshots in Windows 11 (add-vietsoft-visual-identity task 2.2, in progress)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `win-dev`, and the Windows 11 virtual machine of 2026-12-13.
- **Found:** on the installed development package, `chrome.exe`, its desktop shortcut and the taskbar showed Chromium's blue icon, although `fork/branding` puts VietBrowser's `.ico` files in `chrome/app/theme/vietbrowser/win/`. The reason: `chrome_exe.rc` and `chrome_dll.rc` name `theme\chromium\win` for every build that is not Google Chrome's, and ignore `branding_path_component`.
- **Fix, patch 0038** (`win-app-icon-from-vietbrowser-theme`): the Chromium-branding lines of both files now name `theme\vietbrowser\win`. The app, app-list, document and PDF icons are VietBrowser's. `rebrand.py` copies the incognito, isolated and omnibox icons there from Chromium's folder. The resource IDs do not change. The installer's own icons (`mini_installer.ico`, `setup.ico`) are generic and not changed.
- **Checks:**

  | Check | Result | Time |
  |---|---|---|
  | `apply.py --check` | OK: 36 patches, 126 patched files, 511 Chromium files touched | 17.1 s |
  | `win-dev` build `-1797337750` (`chrome`, `mini_installer`, both test targets) | exit 0, peak 9.8 GB | 0.9 min |
  | Icon images in the built files (a byte search) | all 8 images of VietBrowser's app icon in `chrome.exe` and in `chrome.dll`; none of Chromium's 7 | |
  | Staging and unpacking in the virtual machine | 5,237 files, 3.20 GB; unpack exit 0 | 26 s and 132 s |
  | Installer (`mini_installer.exe --do-not-launch-chrome`) | exit 0; `chrome.exe` in `%LOCALAPPDATA%\Chromium\Application` and a "VietBrowser" desktop shortcut | 69 s |
  | Desktop shortcut, taskbar while running, `chrome.exe` in File Explorer (large icons) | the VietBrowser icon in all three | |
  | `vietbrowser_unittests.exe`, `--interactive` | 108 of 108 | 2 s of tests, 5 s in all |
  | `vietbrowser_browser_tests.exe`, `--interactive --jobs 1` | 221 of 221 passed, none skipped or disabled | 411 s of tests, 460 s for the job |
  | `fork/scripts` tests | 292, OK, 3 skipped (the brand artwork tests, CairoSVG is not installed) | 9.8 s |
  | `openspec validate add-vietsoft-visual-identity` | valid | |

  - **Not run:** Linux builds and tests. Resource (`.rc`) files are compiled only for Windows, so the Linux build does not change.
  - **Not done:** macOS (task 2.2 stays open). The install folder is still `Chromium` and the Windows identifiers are Chromium's until decision 0.4(b).
- **Development installer:** `windows/VietBrowser-0.1.0-dev-Setup-x64.exe`, 163,009,536 bytes, SHA-256 `352bd41dbf7e4524e2ad8f60143c8617fc24d0c1ee7fbddd4ad6758d8d583f38`, not signed and not committed. The installer of 10:37 that day, without the fix, is in `windows/2026-12-15-1037/`.
- **Five feature screenshots, at the developer's request,** in a new profile with `--lang=vi`. They are in `.vb-results/features/2026-12-15/`, which is not committed. The logo checks are in its `logo/` folder.
  1. The new tab page: VietBrowser's logo, the search box, the VietSoft app shortcuts.
  2. A page summary of the Vietnamese Wikipedia article "Tập đoàn FPT", after consent, with the passage of the second point's source highlighted on the page. One paid call: gateway 6.02 s, 16,804 tokens in and 789 out, about 0.083 USD, so about 0.49 USD of the 1 USD budget in all. Only that source was clicked. The first point's source quotes the article's information box as one long run of text.
  3. The app menu in Vietnamese, with "Tóm tắt trang" and "Giới thiệu về VietBrowser".
  4. Settings, "Bạn và Google": "Tính năng đồng bộ hoá không có trong phiên bản này".
  5. History, the menu of an entry, with "Xoá mọi lượt truy cập trang web này".
  - **Gateway log:** three lines (start, `info`, `summary`), with sizes, tokens and times. "http", "wikipedia" and "FPT" appear in none of them.

### 2026-12-15: page summaries on a real page, Vietnamese Wikipedia, in Windows 11 (add-ai-page-summary, after task 5.2)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` and `win-dev`, and the Windows 11 virtual machine of 2026-12-13. No patch changed.
- **Kinds of verification:**
  - **Real page, at the developer's request:** in the browser in Windows 11, a search for "công ty FPT" from the new tab page, then the Vietnamese Wikipedia article "Tập đoàn FPT" from the results, summarized from the context menu. This replaces the synthetic pages for this check only.
  - **Paid calls:** four summaries with the developer's key and model `claude-opus-5-5`, within the 1 USD budget. The tests used a fake gateway.
  - **Not verified:** macOS, the installed Windows package, and the 12 tests that need a window system (not rerun under X11 this time).
- **Real runs.** Each run is a new profile, so each asked for consent first. "Gateway" is the gateway's own time for the call to Claude.

  | Run | Build | Gateway | Tokens in / out | Cost | Sources |
  |---|---|---|---|---|---|
  | 1 | before the fix | 5.83 s | 16,877 / 786 | 0.083 USD | 2 highlighted from the page's title and table of contents on |
  | 2 | first fix | 6.81 s | 16,756 / 821 | 0.083 USD | the first right; one that begins with a heading and its "[sửa \| sửa mã nguồn]" links: no highlight |
  | 3 | sentence blocks first | 6.15 s | 16,877 / 836 | 0.084 USD | that one right; the first, which has a date with a no-break space: no highlight |
  | 4 | no-break space as a space | 6.31 s | 16,877 / 809 | 0.084 USD | all 8 different sources of the 5 points within their passages |

  - **Cost:** 0.33 USD for the four runs, so about 0.41 USD of the 1 USD in all, at 4 and 20 USD per million tokens.
  - **Each summary** had 5 points in Vietnamese. The page text sent was about 25,600 bytes.
  - **Gateway logs:** one line per call, with sizes, tokens and times. The words "wikipedia", "FPT", "Tập" and "http" appear in none of them, so they hold no address or page text.
- **Found and fixed** (design D7, `source_link.cc`): the browser now chooses each source's start and end texts with the page text it sent.
  - **Run 1, highlights from too early.** Chromium compares without case and accents, and highlights from the first match of the start text. The start and end texts are now made long enough that nothing earlier in the page can match them.
  - **Run 2, Wikipedia's edit links.** A start text was taken from "[sửa | sửa mã nguồn]", inline blocks that cannot be selected, where Chromium finds no text. Blocks that read like sentences are now tried first.
  - **Run 3, a no-break space.** Wikipedia writes `13<span>&nbsp;</span>tháng 9`, and the page text has "13 \u00a0 tháng". A no-break space now separates words, so the start text is "13 tháng 9 năm", which Chromium finds.
  - **Tests:** 15 unit tests of `SourceLinkTest`; browser tests `PassageWhoseFirstWordsComeEarlier` (a page with a table of contents and Wikipedia-like edit links) and `NoBreakSpaceInThePassage`.
- **Mutation checks**, each on Linux with one fix taken out:

  | Taken out | Build | Result | Time |
  |---|---|---|---|
  | Start and end texts chosen with the page text | `-1797266989` | `PassageWhoseFirstWordsComeEarlier` fails: no scroll, and the highlight begins at the table of contents; the other 4 source tests pass | 6.4 s |
  | Sentence blocks first | `-1797268800` | `PassageWhoseFirstWordsComeEarlier` fails: no highlight, no scroll; the other 5 source tests pass. 3 unit tests fail | 11.4 s |
  | No-break space as a space | `-1797269699` | `NoBreakSpaceInThePassage` fails: no highlight, no scroll. `NoBreakSpaceBetweenWords` fails | 11.8 s |

- **Linux**, on build `-1797269741`, which has both fixes:

  | Check | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests` | 109 of 109 | 0.8 s |
  | `AiPageSummary*:AiSummary*`, headless, 3 times | 117 of 117 (39 tests) | 31.9 s |
  | `vietbrowser_browser_tests`, headless, 4 jobs | 225 results: 213 passed, 12 skipped (they need a window system) | 102.6 s |
  | `fork/scripts` tests | 292, OK, 3 skipped (the brand artwork tests, CairoSVG is not installed) | 9.3 s |
  | `gn check //vietbrowser/*` | passed | 1.0 s |

  - **Builds:** 7 `linux-dev` builds for the last two fixes, 0.3 to 0.6 min each, peak 5.5 to 7.8 GB, all exit 0.
  - **The first fix**, before run 2, took 4 more builds. One failed on `-Wunsafe-buffer-usage` in 0.1 min and was fixed. Its tests passed: 106 of 106 unit tests, 114 of 114 for the summary tests 3 times (29.7 s), and 212 passed and 12 skipped of the full suite (114.0 s).
- **Windows 11**, on build `-1797269915`, with `--interactive` and `--jobs 1`:

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests.exe` | 108 of 108 | 3 s of tests, 31 s for the job |
  | `AiPageSummary*:AiSummary*` | 39 of 39, none skipped | 42 s of tests, 62 s for the job |

  - **Builds:** 3 `win-dev` builds, 1.2, 0.7 and 0.7 min, peak 7.8 to 7.9 GB. The build with the first fix passed 105 of 105 and 38 of 38 (64 s for the job), and the one with the first two fixes 107 of 107 and 38 of 38 (2 s and 47 s of tests).
  - **Staging:** 5,233 files, 2.96 GB, packed in 10 s and 11 s.
  - **The virtual machine stopped** during an unpack (container exit code 139, not out of memory), as it did once earlier the same day. It was restarted in 140 s, and the next unpack took 64 s. Both times the browser had been open for a long time before the unpack.
- **Videos and screenshots** in `.vb-results/ai-page-summary/2026-12-15/real-page/`, which is not committed:
  - `ai-page-summary-real-page-fpt-2026-12-15.mp4`, 88 s: run 1, with the defect.
  - `ai-page-summary-real-page-fpt-after-fix-2026-12-15.mp4`, 162 s with Vietnamese captions: run 4, from the search to the last source. The full recording, `…-after-fix-2026-12-15-full.mp4`, is 251.9 s.
  - Screenshots `01` to `16`, from runs 1 to 4.

### 2026-12-15: page summaries on Windows 11, real summaries with the developer's key, and the integration checks (add-ai-page-summary, tasks 4.1, 5.1 and 5.2)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` and `win-dev`, and the Windows 11 virtual machine of 2026-12-13. No patch changed.
- **Kinds of verification:**
  - **Linux:** the build and the runs are on this machine.
  - **Windows:** the `win-dev` build, cross-compiled on Linux and run from its build folder in the Windows 11 virtual machine. The tests run in the desktop session.
  - **Synthetic data:** two made-up articles on `tin.test`, one in Vietnamese and one in English, served locally.
  - **Paid calls:** four summaries with the developer's own key and model `claude-opus-5-5`. They were run with the developer's go-ahead and a budget of 1 USD. Every other test used a fake gateway.
  - **Not verified:** macOS, and the installed Windows package.
- **Found and fixed: earlier highlights stayed** (design D7).
  - In the real run on Linux, each source chosen added a highlight, so the page ended with every passage chosen so far highlighted.
  - `SummaryController::OpenSource` now removes the page's highlights first, so only the passage chosen last is highlighted. The spec has a new scenario, "Another source moves the highlight", and the browser test `AnotherSourceMovesTheHighlight` covers it.
  - With the removal taken out, the test fails with both passages highlighted.
- **Real summaries** (task 5.2). "Click to summary" is read from screen captures, every 0.2 s on Linux and every 0.125 s on Windows. "Gateway" is the gateway's own time for the call to Claude.

  | Platform | Page | Started from | Click to summary | Gateway | Tokens in / out | Cost |
  |---|---|---|---|---|---|---|
  | Linux | Vietnamese | context menu, consent | 4.8 s | 4.75 s | 1,984 / 614 | 0.020 USD |
  | Linux | English | context menu, consent | 5.7 s | 5.58 s | 1,609 / 617 | 0.019 USD |
  | Windows 11 | Vietnamese | context menu, consent with "Không hỏi lại" | 5.2 s | 4.91 s | 1,984 / 637 | 0.021 USD |
  | Windows 11 | English | app menu, no question (site remembered) | 6.0 s | 5.71 s | 1,609 / 625 | 0.019 USD |

  - **Cost:** 0.079 USD in all, at the list prices of 4 and 20 USD per million tokens. The output counts include the model's thinking.
  - **Latency:** the capability map's proposed budget, p50 ≤ 4 s, is not met with this model; the summaries took 4.8 to 6.0 s.
  - **Points:** each summary had 5 points, in Vietnamese. The English page's sources are quoted in English.
  - **Sources:**
    - On Linux, every source of both pages was chosen: 8 Vietnamese and 1 for each English point. Each scrolled to the right sentence and highlighted it.
    - On Windows, 3 sources of each page were chosen in a row, after the fix: each time, only the chosen sentence was highlighted.
  - **One flaw in the model's text:** one Vietnamese point joined two sentences without a space ("húng quế.Rau muống"). The browser shows the point as the model wrote it.
  - **Gateway log:** 4 summary lines and 7 provider lines (3 of them from the connection checks). It holds no page text, title, address or key.
  - **Key custody:** the gateway ran on the Linux host. The browser on Linux ran in a container with no network, and the browser on Windows ran in the virtual machine. Both reached the gateway only through a unix socket shared with the host. The key file was checked with `stat` only (mode 600, 157 bytes).
  - **Video of the Windows run:** `.vb-results/ai-page-summary/2026-12-15/ai-page-summary-windows-2026-12-15.mp4` is 69 s long, with Vietnamese captions. It cuts the parts where the screen did not change, and keeps the waits for Claude at real speed. The full recording, `…-full.mp4`, is 143.8 s; the screenshots are in the same folder. `.vb-results/` is the repository's ignored folder for build and test outputs, so none of these is committed.
- **Windows 11** (task 4.1). Every run used `--interactive` (the desktop session), `--jobs 1` and no retries.

  | Run | Build | Result | Time |
  |---|---|---|---|
  | `vietbrowser_unittests.exe` | `-1797262997` | 93 of 93 | 31 s for the job |
  | `AiPageSummary*:AiSummary*` | `-1797262997` | 36 of 36, none skipped | 41 s of tests, 62 s for the job |
  | The full `vietbrowser_browser_tests.exe` | `-1797262997` | 218 of 218 | 358 s |
  | `AiPageSummary*:AiSummary*`, with the fix | `-1797264287` | 37 of 37, none skipped | 44 s of tests, 62 s for the job |
  | `vietbrowser_unittests.exe`, with the fix | `-1797264287` | 93 of 93 | 31 s for the job |

  - **Unit test counts:** Windows has 93 and Linux 94. One test is Linux-only, as before.
  - **Staging:** `stage-build` packs 5,233 files, 2.96 GB, in 12 s and then 9 s. The guest unpacks them in 62 s and then 74 s.
- **Linux** (task 5.1), on build `-1797264258`, which has the fix:

  | Check | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests`, headless, 4 jobs | 223 results: 211 passed, 12 skipped (they need a window system) | 98.1 s |
  | The 12 skipped tests and the 37 summary tests under X11 (50 tests with all of `HistorySiteDeletionTest.*`), 3 times, 1 job | 150 of 150 | 154.3 s |
  | `AiPageSummary*:AiSummary*`, headless, 3 times | 111 of 111 | 29.0 s |
  | `AnotherSourceMovesTheHighlight` with the removal taken out (build `-1797264221`) | fails; the other 3 source tests pass | 6.3 s |
  | `vietbrowser_unittests` | 94 of 94 | 0.4 s |
  | `fork/scripts` tests | 292, OK, 2 skipped (the `cryptography` cross-check, as before) | 11.7 s |
  | Gateway tests | 47 of 47 | 10.7 s |
  | `apply.py --check` | 35 patches, 124 files, +1,273 −121 lines, 509 Chromium files touched | 16.0 s |
  | `verify.py keys` | PASS: 13,865 compile files and 24 shipped files, no Google or Anthropic key | 3.1 s |
  | `verify.py strings` | PASS: 28,894 strings | 0.3 s |
  | `gn check //vietbrowser/*` | passed on Windows, then on Linux after the fix | 2.4 s, 5.1 s |

- **Builds** (start times in UTC; 2026-12-14):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `win-dev-1797261628` (15:20) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` | stopped at the developer's request after 35 s, at step 321 of 1,318 | — | — |
  | `win-dev-1797262997` (15:43) | the same | exit 0, 390 steps | 3.8 min | 27.8 GB |
  | `linux-dev-1797263993` (15:59) | the same, with the fix and its test | exit 0, 7 steps | 0.5 min | 7.1 GB |
  | `linux-dev-1797264098` (16:01) | `vietbrowser_browser_tests`: the test waits for the tab to reach the source before it asks for the highlights | exit 0, 2 steps | 0.4 min | 6.0 GB |
  | `linux-dev-1797264185` (16:03) | the removal taken out with `if (true)` | exit 1: `-Wunreachable-code` | 0.1 min | 3.4 GB |
  | `linux-dev-1797264221` (16:03) | the `RemoveFragments` call taken out | exit 0, 2 steps | 0.3 min | 5.7 GB |
  | `linux-dev-1797264258` (16:04) | the fix put back | exit 0, 4 steps | 0.3 min | 7.6 GB |
  | `win-dev-1797264287` (16:04) | the same, for Windows | exit 0, 9 steps | 0.6 min | 7.4 GB |

- **Found while testing:**
  - A page has one connection for its highlights (`TextFragmentReceiver`), and a new one ends the one before. The first version of the new test asked for the highlights while the summary was removing them, and so ended the summary's connection. The test now waits until the tab is at the source.
  - Windows shows Chromium's notice about the unsupported flag `--host-resolver-rules`, as Linux does. It comes from the test setup, not from VietBrowser.
- **Documents:**
  - The capability map's section E and roadmap rows 14 and 16 now say what this change built and what stays in `add-model-gateway` and `add-ai-page-assistant`.
  - The connection list (`fork/connection-list.json`) has no AI entry and needs none: a summary is a request the user makes.

### 2026-12-14: browser tests for every page summary scenario, on Linux (add-ai-page-summary, task 3.4, in progress)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:**
  - **Linux build and local runs:** every result below comes from this machine.
  - **Synthetic data:** made-up pages on `tin-tuc.test`, `khac.test`, `ngan-hang.test`, `news.test` and `lua-dao.test`, served by the test's own server.
  - **No paid call:** every summary came from a fake gateway inside the tests.
  - **Not verified:** Windows (task 4.1) and a real summary (task 5.2).
- **What was added:** `ai_page_summary_browsertest.cc` now has 21 tests:
  - one for each of the 17 scenarios of `ai-page-summary`, each with its `covers:` comment;
  - the page context menu's path through `RenderViewContextMenu::ExecuteCommand`, which stopped the browser before task 3.1;
  - the two extra source tests of task 3.3.

  How the tests are set up:
  - The fake gateway records every request: method, path, query, headers and body.
  - The interface is in Vietnamese, and the panel's messages are compared with the Vietnamese strings.
  - The phishing warning comes from Chromium's fake Safe Browsing database.
  - Settings are driven through the page summaries section of task 3.2.
  - Test dependencies added: `//chrome/browser/renderer_context_menu:test_support`, `//chrome/browser/safe_browsing:test_support`, `//components/safe_browsing/core/browser/db:test_database_manager`, `//vietbrowser/browser/ai_summary:panel` and `:ui`.
- **Checked by the tests, among others:**
  - A request carries only `title`, `text`, `language` and `truncated`. It has no cookie and no referrer, even though the gateway's origin has a cookie, which the test sets first as a positive control.
  - No request holds the page's host, path or query, the search box's text, or the page's cookie.
  - A page three times the limit is cut to the limit, flagged, and the panel says so.
  - On a sign-in page, an incognito window and a phishing warning, neither menu offers the item and the gateway receives nothing.
  - Markup in the answer shows as text: no element, no link and no script.
  - Removing the site in settings makes the panel ask again.
- **Found:** no fault in the browser. The first run's failures were all in the tests:
  - `TestRenderViewContextMenu::Create` already initializes the menu, and a second `Init()` hit Chromium's "Observers can only be added once". This crashed 5 tests.
  - The long page had 5,636 characters, under three times the 2,000 limit. The test's own check of this condition caught it; the page now has more paragraphs.
  - The check for links matched the panel page's own `<link>` and `<script>`. It now looks only at the summary.
  - Opening the gateway's cookie page also asked that server for `/favicon.ico`. The test now asserts that this is the only extra request.
- **Checks and builds** (start times in UTC, 2026-12-14):

  | Step | Result | Time |
  |---|---|---|
  | `gn check //vietbrowser/test:vietbrowser_browser_tests` | failed: the test includes `summary_panel.h` and `summary_ui.h`, whose targets were not dependencies | 4.5 s |
  | The same, with `:panel` and `:ui` added | passed | 4.4 s |
  | Build `-1797261055` (15:10) | exit 1: `CreateIncognitoBrowser()` returns a `BrowserWindowInterface*` | 0.3 min, 4.6 GB |
  | Build `-1797261087` (15:11) | exit 1: `-Wunsafe-buffer-usage` on an array index | 0.3 min, 4.3 GB |
  | Build `-1797261121` (15:12) | exit 0, 2 steps | 0.4 min, 5.5 GB |
  | Build `-1797261204` (15:13) | exit 0, 2 steps: the four test fixes | 0.4 min, 5.7 GB |
  | Build `-1797261272` (15:14) | exit 0, 2 steps: the favicon assertion | 0.4 min, 6.0 GB |

- **Tests:**

  | Run | Result | Time |
  |---|---|---|
  | `AiPageSummary*`, headless, 4 jobs, no retries, first run | 13 passed, 5 crashed, 3 failed: the test faults above | 5.6 s |
  | The same, after build `-1797261204` | 21 of 21 | 5.7 s |
  | The same, after build `-1797261272` | 21 of 21; none skipped | 6.0 s |
  | `AiPageSummary*`, X11 under Xvfb in the build container, 1 job, no retries, run 1 | 21 of 21 | 19.3 s with the container start |
  | The same, run 2 | 21 of 21 | 20.5 s |
  | The same, run 3 | 21 of 21 | 20.2 s |
  | `vietbrowser_browser_tests`, headless, 4 jobs, no retries | 210 passed, 12 skipped: the tests that run only on X11, as before | 99.3 s |

### 2026-12-14: sources that jump to the passage, tested in the browser, on Linux (add-ai-page-summary, task 3.3, in progress)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No patch changed.
- **Kinds of verification:**
  - **Linux build and local runs:** every result below comes from this machine.
  - **Synthetic data:** a long made-up Vietnamese article on `tin-tuc.test`, served by the test's own server.
  - **No paid call:** the summary came from a fake gateway inside the test.
  - **Not verified:** Windows (task 4.1).
- **Method:** Chromium's own handling of text directives. On the same-document navigation the browser starts, it scrolls to the passage and highlights it, so D7's fallback script was not added (design D7).
- **What was added:** `fork/src/vietbrowser/test/ai_page_summary_browsertest.cc`, with a fake gateway that answers `/v1/info` and `/v1/summary`, and 3 tests. Each test runs the command both menus run, agrees in the panel and chooses the source in the panel:
  - `SourceJumpScrollsAndHighlights`: the spec's example, "Hà Nội có mưa lớn vào chiều nay." (`covers: ai-page-summary/a-source-for-every-point#jump-to-the-source`);
  - `LongSourceFoundByItsEnds`: a passage of 21 words, found by its first and last 4 words;
  - `SourceOverTwoParagraphs`: a passage over two paragraphs.

  Each test checks:
  - **Scroll:** before the jump the page is at the top and the passage is out of view; after it the page has scrolled and the passage is wholly in view.
  - **Highlight:** Blink's `TextFragmentReceiver` reports the highlighted text, and it is the passage.
  - **No new document:** the navigation is same-document with `#:~:text=`, the page's script state is still there, the page's server got one request in all, and the panel still shows the summary.
- **Found:** under the headless platform the tab had a 0 × 0 viewport once the panel opened, so the page could not scroll to the passage in view. The tests now give the window a size first, as the new tab page tests do.
- **Check that the tests can fail:** with the `:~:` left out of the source address, all 3 tests failed on the address, the scroll, the position and the highlight. The code was then restored and the build rerun.
- **Checks and builds** (start times in UTC, 2026-12-14):

  | Step | Result | Time |
  |---|---|---|
  | `gn check //vietbrowser/test:vietbrowser_browser_tests` (new dependencies: `//services/service_manager/public/cpp`, `//third_party/blink/public/mojom:mojom_platform`) | passed, twice | 4.4 s, 4.5 s with the container start |
  | `clang-format` on the test | clean | under 1 s |
  | Build `-1797259772` (14:49), `vietbrowser_browser_tests` | exit 0, 2 steps | 0.4 min, 5.7 GB |
  | Builds `-1797259846`, `-1797259899` (14:50, 14:51) | exit 0, 2 steps each: a failure message that prints the geometry | 0.4 min each, 5.8 and 5.5 GB |
  | Build `-1797259969` (14:52) | exit 1: `BrowserWindowInterface` has `GetWindow()`, not `window()` | 0.2 min, 4.0 GB |
  | Builds `-1797260002`, `-1797260080` (14:53, 14:54) | exit 0, 2 steps each: the window size, then the waits | 0.4 min each, 5.7 and 5.6 GB |
  | Build `-1797260157` (14:56), with the address broken on purpose | exit 0, 2 steps | 0.3 min, 5.9 GB |
  | Build `-1797260200` (14:56), `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests`, code restored | exit 0, 4 steps | 0.3 min, 7.9 GB |
  | Build `-1797260334` (14:58), `vietbrowser_browser_tests` | exit 0, 2 steps: the window header the test uses | 0.4 min, 5.6 GB |

- **Tests:**

  | Run | Result | Time |
  |---|---|---|
  | The 3 tests, headless, before the window size | 3 failed: the passage was not in view, in a 0 × 0 viewport | 1.1 s |
  | The 3 tests, headless, 3 times each | 9 of 9 | 2.7 s |
  | The 3 tests, X11 under Xvfb in the build container, 3 times each, 1 job | 9 of 9 | 7.8 s with the container start |
  | The 3 tests with the address broken on purpose, headless | 3 failed, as expected | 11.3 s |
  | `vietbrowser_browser_tests`, headless, 4 jobs, no retries, after the code was restored | 192 passed, 12 skipped: the tests that run only on X11, as before | 91.2 s |
  | After build `-1797260334`: the 3 tests, headless | 3 of 3 | 1.0 s |
  | After build `-1797260334`: the 3 tests, X11, 3 times each | 9 of 9 | 9.4 s with the container start |

### 2026-12-14: the page summaries section in settings and patch 0037, on Linux (add-ai-page-summary, task 3.2, in progress)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. The tree now has 35 VietBrowser patches: 0037 is new, and 0036's header now also names the context menu recording it skips.
- **Kinds of verification:**
  - **Linux build and local runs:** every result below comes from this machine.
  - **Synthetic data:** the made-up articles `tin.test` (Vietnamese) and `news.test` (English).
  - **No paid call:** the browser used the gateway in test mode, with its fake model.
  - **Not verified:** the "not a regular profile" reason in settings (settings open in the regular profile), browser tests of the section (task 3.4), Windows (task 4.1), and a real summary (task 5.2).
- **What was added:**
  - `//vietbrowser/browser/ai_summary:settings` (`summary_settings.cc`): the section's data and strings for the settings page, whether summaries are available and why not, and a handler that lists and removes remembered sites and follows the pref while the page is open. Site labels: the host for `https`, `scheme://host` otherwise, international domain names in Unicode.
  - English and Vietnamese strings in `vietbrowser_ui_strings`.
  - Patch 0037 (8 files, +197 −2): one call in `settings_ui.cc`; the AI page index shows the section in place of Chromium's card about Google's AI features; three new files for the section; two `BUILD.gn` lines. The choices are in design D8.
- **Patch checks:**

  | Check | Result | Time |
  |---|---|---|
  | `apply.py --check` | every patch already applied and checked on its own; nothing to write; 35 patches, 124 patched files, +1,271 −121 lines, 509 Chromium files touched | 16.0 s |
  | `apply.py --check` again, after the formatting fixes below | the same; 0037 is +197 −2, total +1,273 −121 lines | 16.2 s |
  | `gn check` on `//vietbrowser/browser/ai_summary:*` and `//chrome/browser/ui/webui/settings:impl`, while writing | passed | 6.3 s with the container start |
  | `gn check` on `//vietbrowser/*`, `//chrome/browser/ui/webui/settings:impl`, `//chrome/browser/renderer_context_menu:impl`, after the patches were made | passed | 6.5 s with the container start |
  | `clang-format` on the new C++ and TypeScript files | `summary_settings.cc` had one line over 80 columns, and the section's template was not guarded the way Chromium guards its own (`// clang-format off` and `on`); both fixed, now clean | under 1 s |

- **Builds** (`chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests`; start times in UTC, 2026-12-14):

  | Build | Result | Time | Peak memory |
  |---|---|---|---|
  | `-1797258533` (14:28) | exit 1: the settings lint requires every property a template uses to be declared as a Lit reactive property (`available_` was not) | 0.3 min | 5.6 GB |
  | `-1797258573` (14:29) | exit 0, 17 steps | 0.6 min | 7.9 GB |
  | `-1797258886` (14:34) | exit 0, no work, after patches 0036 and 0037 were made | 0.1 min | 3.5 GB |
  | `-1797259224` (14:40) | exit 0, 4 steps: the C++ formatting fix | 0.3 min | 8.2 GB |
  | `-1797259271` (14:41) | exit 0, 14 steps: the template guard; patch 0037 made again | 0.3 min | 5.8 GB |

- **The section in the built browser:** `chrome` ran in the build container, network off, under Xvfb (1600 × 1000), with or without the test-mode gateway, from build `-1797258573`; the formatting fixes after it change no behaviour. 9 screenshots were kept in the session's scratchpad.
  - **With the gateway, in Vietnamese and English:** after "Don't ask again" in the panel, `chrome://settings/ai` lists the site (`http://tin.test`, `http://news.test`) with a remove button. Removing it empties the list at once ("Chưa có trang web nào"), and the next summary on that site asks again.
  - **Without the gateway, in Vietnamese and English:** the section says that page summaries are unavailable in this version because there is no summary service. Neither the page context menu nor the app menu has the item (checked in English).
  - **Gateway log during the run:** method, endpoint, status, sizes, model, token counts and time only. No address, title or page text. A kept-alive `GET info` logged `in=0`, as the fix from task 3.1 intends.
  - **Seen, not changed:** the AI page still has Chromium's row "Google Search AI Mode and connected apps" (Vietnamese: "Chế độ AI của Google Tìm kiếm…"). It was there before this change and is not part of page summaries.
- **Tests:**

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests` | 94 of 94, with 4 new `SummarySiteLabelTest` tests | 0.4 s |
  | The same, after build `-1797259224` | 94 of 94 | 0.9 s |
  | `vietbrowser_browser_tests`, headless, 4 jobs, no retries | 189 passed, 12 skipped: the tests that run only on X11, as before | 90.9 s |
  | The same, after build `-1797259271` | 189 passed, 12 skipped | 93.9 s |
  | `verify.py keys`, `strings`, `catalogs` | all passed; 0 of 14,080 messages without Vietnamese | 2.8 s, 0.3 s, 43.1 s |
  | `fork/scripts` tests | 292 run, OK, 2 skipped (`cryptography` not installed, as before) | 9.3 s |

  No browser test opens the section yet; that is task 3.4.

### 2026-12-14: the summary panel, its menus and patch 0036, on Linux (add-ai-page-summary, task 3.1, in progress)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. The tree now has 34 VietBrowser patches: 0036 is new, and 0003 has one more resource ID range.
- **Kinds of verification:**
  - **Linux build and local runs:** every result below comes from this machine.
  - **Synthetic data:** two made-up articles (`tin.test`, in Vietnamese, and `news.test`, in English) and a made-up sign-in page.
  - **No paid call:** the browser used the gateway in test mode, with its fake model.
  - **Not verified:** the settings section (task 3.2), a browser test of the source jump (task 3.3; seen in a screenshot only), browser tests of the panel's scenarios (task 3.4), Windows (task 4.1), and a real summary (task 5.2).
- **What was added:**
  - `//vietbrowser/browser/ai_summary`: the page `chrome://vietbrowser-summary` (plain JavaScript, `chrome.send`), its page handler, the per-tab `SummaryController`, the side panel entry and its action.
  - Patch 0036 (14 files, +87 lines): the IDs, the action, the command, the app menu and page context menu items, the WebUI config, the consent preference's registration, and 5 `BUILD.gn` dependencies. The list and the choices are in design D9.
  - Patch 0003, refreshed with `rebase.py refresh` (12.7 s): the resource ID range of the panel's page.
- **Patch checks:**

  | Check | Result | Time |
  |---|---|---|
  | `apply.py --check` before the change | 33 patches, 110 patched files, +982 −119 lines, 495 Chromium files touched | 16.1 s |
  | `apply.py --check` after | every patch already applied and checked on its own; nothing to write; 34 patches, 118 patched files, +1,076 −119 lines, 503 Chromium files touched | 16.1 s |
  | `apply.py` | 34 of 34 already applied, nothing written; the build after it had no work | 17 s |
  | `gn check` on `//vietbrowser/*`, `//chrome/browser/ui:browser_actions_impl`, `:browser_command_controller_impl`, `//chrome/browser/ui/toolbar:impl`, `//chrome/browser/renderer_context_menu:impl`, `//chrome/browser/prefs:impl`, `//chrome/browser/ui/webui:configs` | all passed | 10.9 s with the container start |

- **Builds** (`build.py linux-dev --detach`; start times in UTC, 2026-12-14):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797256694` (13:58) | the panel's targets | exit 1: the page's resource ID is named after its input path (`IDR_VIETBROWSER_AI_SUMMARY_AI_SUMMARY_RESOURCES_SUMMARY_HTML`) | 0.3 min | 5.5 GB |
  | `-1797256837` (14:00) | the same | exit 1: target names given with a leading `//` | 0.1 min | 3.2 GB |
  | `-1797256866` (14:01) | the same | exit 1: `GURL::host()` returns a `std::string_view` | 0.1 min | 4.1 GB |
  | `-1797256894` (14:01) | the same | exit 0, 34 steps | 0.5 min | 8.1 GB |
  | `-1797256943` (14:02) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 0, 381 steps | 3.6 min | 28.7 GB |
  | `-1797257176` (14:06) | the same | exit 0, no work | 0.1 min | 3.8 GB |
  | `-1797257376` (14:09) | `chrome`, `vietbrowser_browser_tests` | exit 0, 3 steps: fix 1 below | 0.6 min | 7.8 GB |
  | `-1797257467` (14:11) | the same | exit 0, 16 steps: fix 2 | 0.3 min | 8.4 GB |
  | `-1797257832` (14:17) | the same | exit 0, 13 steps: fix 4 | 0.1 min | 3.7 GB |
  | `-1797258040` (14:20) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests`, after `apply.py` | exit 0, no work | 0.1 min | 3.3 GB |

- **The panel in the built browser:** `chrome` ran in the build container, network off, under Xvfb (1600 × 1000), with the test-mode gateway and a local server for the made-up pages. The interface language came from `LANGUAGE=vi` or `en`. 16 screenshots were kept in the session's scratchpad.
  - **Seen working, in Vietnamese and English:**
    - "Tóm tắt trang" / "Summarize page" in the page context menu, and in the app menu after "Find and edit".
    - The consent question, naming the site and the provider; "Send" gives three points, each with its sources, and the "made by" note.
    - With "Don't ask again" ticked, the next summary on the site was sent with no question.
    - "Don't send": the panel says nothing was sent, and the gateway received nothing.
    - On the sign-in page the menu item is not shown. The panel's own button says the page has a password field, and the gateway received nothing.
    - With the gateway stopped, the panel says the service can't be reached. "Try again" worked once the gateway was back.
    - A source scrolled the page to its sentence and highlighted it. The address gained `#:~:text=…`, and the page server received no new request.
    - Dark mode (`--force-dark-mode`).
  - **Found and fixed during this run:**
    1. Choosing the context menu item stopped the browser. `RenderViewContextMenu::RecordUsedItem` hits `NOTREACHED` for a command that has no value in Chromium's histogram enum, in every build type. Patch 0036 skips the recording for this command.
    2. The panel was empty. Chromium 156's `cr.js` exports `addWebUiListener`, not `addWebUIListener`. Its content security policy also blocked the brand fonts; it now allows `font-src 'self'`.
    3. The gateway's log gave a request on a kept-alive connection the size of the request before it (`GET info … in=725`). Each request now starts its own count. New test: `test_each_request_on_a_kept_connection_logs_its_own_size`.
    4. In dark mode the sources' colour was 3.36:1 on a card, under 4.5:1. They now use `vs-secondary` in dark mode, as the brand's token file says. New test: `SummaryPanelContrastTest` in `test_brand.py`, which checks every colour pair of `summary.css` in light and dark mode.
  - **Gateway log during the run:** method, endpoint, status, sizes, model, token counts and time only. No address, title or page text.
- **Tests:**

  | Run | Result | Time |
  |---|---|---|
  | `vietbrowser_unittests` | 90 of 90 | 1 s |
  | `vietbrowser_browser_tests`, headless, 4 jobs, no retries, before fixes 1 to 4 | 189 passed, 12 skipped: the tests that run only on X11, as before | 94 s |
  | The same, after the fixes | 189 passed, 12 skipped | 97 s |
  | `fork/scripts` tests | 292 run, OK, 2 skipped (`cryptography` not installed, as before) | 9.7 s |
  | Gateway tests, in `~/.venvs/vietbrowser-ai` | 47 of 47 | 10.7 s |

  None of these tests opens the panel yet; that is task 3.4. Fix 1 needs a test there that runs the context menu command.

### 2026-12-14: page summaries, the development gateway, the page text, the gateway client and the strings, on Linux (add-ai-page-summary, tasks 1.1 to 2.3, in progress)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. No new patch yet.
- **Kinds of verification:**
  - **Linux build and local runs:** every result below comes from this machine.
  - **Synthetic data:** made-up `.test` sites and Vietnamese text.
  - **No paid call:** no test called Anthropic. The gateway's tests inject a fake model or a fake SDK client. The developer's key file was checked only for its permissions (`-rw-------`, owner only, in a `drwx------` folder); its content was not read.
  - **Not verified:** the panel, the menus and the consent (tasks 2.2 to 3.4), Windows (task 4.1), and a real summary (task 5.2).
- **Gateway** `services/ai-gateway` (package `vbai`, tasks 1.1 to 1.3):
  - Python virtual environment `~/.venvs/vietbrowser-ai` with `anthropic` 2.20.0 and its dependencies, pinned in `requirements.txt`: 8 s to create and install.

  | Run | Result | Time |
  |---|---|---|
  | System Python, 3 runs in a row | 28 of 28 each; the 18 tests of `vbai.claude` skip with their reason, because the SDK is not installed there | 7.2 s each |
  | System Python, in a network namespace with only the loopback interface (`unshare -rn`) | 28 of 28 | 6.7 s |
  | The virtual environment, with no network | 46 of 46 | 9.3 s |
  | Every test-mode command of `docs/development/ai-gateway.md`, as written | all answered as the guide says; the log holds no page text, title or address | 17.7 s |

- **Key check** (task 1.4): `verify.py` also looks for Anthropic keys (`sk-ant-` followed by a lowercase kind, two digits, a dash and at least 32 key characters).
  - `fork/scripts` tests: 290 run, OK, 2 skipped (as before), 9.1 s. They include a planted synthetic key, found and named, three near-misses that are not reported, and a scan of the repository's tracked files that finds no Anthropic key.
  - `verify.py keys --target linux-dev`: PASS, 13,859 compile files and 24 shipped files (35,678 pack resources), 0 Google or Anthropic keys, 11.5 s.
- **Page text** (task 2.1): Chromium's open-source page content extraction, `optimization_guide::GetAIPageContent()`, works in this non-branded build. It needs no Google library and no feature switch, so D6's fallback script is not needed. `//vietbrowser/browser/ai_summary` (new) turns the extraction into lines of text, leaves out form controls, finds password fields and cuts the text at a line or sentence end.
  - `gn check` passed on `//vietbrowser/browser/ai_summary/*` and `//vietbrowser/test:*`, 9 s with the container start.
  - **Builds** (`build.py linux-dev --detach`; start times in UTC, 2026-12-14):

    | Build | Targets | Result | Time | Peak memory |
    |---|---|---|---|---|
    | `-1797254155` (13:16) | `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 1: `GURL::path()` returns a `std::string_view` in Chromium 156 | 0.3 min | 6.3 GB |
    | `-1797254198` (13:16) | the same | exit 0, 4 steps | 0.8 min | 8.5 GB |

  - **Unit tests** `PageTextTest` (9) and `CutTextTest` (9), on extraction results written by hand: 18 of 18. The whole `vietbrowser_unittests`: 61 of 61, 0.5 s.
  - **Browser tests `ai_summary_page_text_browsertest.cc`** (9), headless, 4 jobs, no retries: 9 of 9, then 27 of 27 in 3 runs in a row, 3 s each run. None skipped, counted from each test's output.

    | Test | Result |
    |---|---|
    | `TextInDocumentOrder` | The heading, the paragraph, two list items, two table rows with a tab between cells, a form label, two plain `<div>`s joined with a space, a link's text and a same-origin frame's paragraph, each on its own line, in page order |
    | `NoFieldValueNoAddress` | No value of the text field, text area or list, no button label, and no part of the address or of the link and frame addresses |
    | `NoTitleIsNotTheAddress` | A page with no `<title>` gives an empty title |
    | `EmptyPasswordField`, `FilledPasswordField`, `PasswordFieldShownAsText` | Found; the typed password is not in the text |
    | `PasswordFieldInASameOriginFrame`, `PasswordFieldInACrossSiteFrame` | Found, the cross-site frame in its own renderer process |
    | `CutAtTheLimit` | A page of 3,299 characters cut at 1,000 gives 30 whole sentences (989 characters) and says it was cut |

- **Configuration, availability, gateway client and consent** (task 2.2), in `//vietbrowser/browser/ai_summary`:
  - The GN argument `vietbrowser_ai_gateway_url` (empty by default) and the switch `--vietbrowser-ai-gateway-url`, which release builds ignore. In C++, a release build also accepts only an `https` address.
  - The availability rule: a gateway address, a regular profile, an `http` or `https` page, not an error or warning page. The password check comes from the page text.
  - The gateway client: no cookies, no referrer, not cached, 15 s for `/v1/info` and 150 s for a summary, answers of at most 256 KiB, every gateway error code, and `unreachable` when no answer comes. It keeps at most 5 points, and only the sources that are passages of the text it sent.
  - The consent store: the profile preference `vietbrowser.ai_summary.allowed_sites`, keyed by schemeful site. Its registration in Chromium's profile preferences comes with patch 0036 (task 3.1).
  - **`gn gen` of a Windows release configuration** (`win-dev.gn` with `vietbrowser_release_build = true`), in the build container with the network off:

    | `vietbrowser_ai_gateway_url` | Result | Time |
    |---|---|---|
    | `"http://ai.example.vn"` | fails: "Release builds reach the model gateway over HTTPS only: http://ai.example.vn" | 1.3 s |
    | `"https://ai.example.vn"` (control) | passes: 37,225 targets | 5.7 s |
    | `"http://ai.example.vn/https://x"` (an `https://` that is not at the start) | fails with the same message | 1.4 s |

    A Linux configuration cannot show this: Linux release builds already fail on their own assertion. The security server's assertion only checks that `https://` appears somewhere in the address, so the third address would pass it. That assertion belongs to `add-scam-and-login-protection` and was not changed.
  - `gn check` passed on `//vietbrowser/browser/ai_summary/*`, `//vietbrowser/test:*` and `//vietbrowser/common:*`, 4 s.
  - **Builds** (UTC, 2026-12-14): `-1797254755` (13:25) exit 1, `base/containers/contains.h` is gone in Chromium 156 (`std::ranges::contains` instead); `-1797254786` (13:26) exit 1, a raw string in a test ended early at `(Claude)"`; `-1797254853` (13:27) exit 1, a missing include in a test; `-1797254882` (13:28) exit 0, 0.4 min, 5.9 GB; `-1797255014` (13:30) exit 0, 0.4 min, 5.6 GB; `-1797255077` (13:31) exit 0, 0.3 min, 5.7 GB.
  - **Unit tests** (29 new): `GatewayUrlTest` (5), `ConsentStoreTest` (5), `SummaryRequestBodyTest` (2), `ParseInfoAnswerTest` (3), `ParseSummaryAnswerTest` (8) and `GatewayClientTest` (6), on a `TestURLLoaderFactory`. The whole `vietbrowser_unittests`: 90 of 90, 0.4 s.
  - **Browser tests `ai_summary_availability_browsertest.cc`** (6): a web page is available; an incognito window, `chrome://version`, `about:blank`, a `data:` page, a network error page and a certificate warning page are not, each with its reason; a build with no address gives `kNoGateway`. The first run had 2 failures in the test's own wait (`WaitForLoadStop` is false on error pages), not in the rule. After the fix, the 15 `AiSummary*` tests, headless with 4 jobs and no retries: 45 of 45 in 3 runs in a row, 3 to 4 s each. None skipped.
- **Strings** (task 2.3): 34 messages in `vietbrowser_ui_strings.grd`, with Vietnamese in `vietbrowser_ui_strings_vi.xtb` and IDs from `xtb_ids.py`. They cover the menu item ("Summarize page", "Tóm tắt trang"), the panel's title, the consent question with its site and provider, working, the summary's note and sources, the cut-text notice, 5 reasons for "unavailable", 7 reasons for "no summary", "Try again", and the settings section.
  - Build `-1797255271` (13:34 UTC): `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests`, exit 0, 21 steps, 0.5 min, 6.9 GB.
  - All 34 are in `locales/vi.pak` and `locales/en-US.pak`.
  - `verify.py strings`: PASS, 28,894 strings in en-US and vi (68 new), none names the product as Chrome, 0.3 s. `verify.py catalogs`: PASS, 0 of 14,080 messages without Vietnamese (34 new), 44 s.


### 2026-12-13: Windows x64 build cross-compiled on Linux and tested in a Windows 11 virtual machine (establish-chromium-fork task 7.1, in progress; gate F6 pending)

- **Host:** the Linux build server (Ubuntu 22.04.5, Linux 6.8), Chromium 156.0.8078.149. Configurations `win-dev` (new, [`fork/config/win-dev.gn`](../../fork/config/win-dev.gn): x64, release, no symbols, open codecs only, no Widevine) and `linux-dev`. The tree now has 33 VietBrowser patches: 0034 and 0035 are new (0032 and 0033 are reserved for `add-vietnamese-text-matching`, not written yet).
- **Decisions recorded:** 0.4(a) for Windows (a Windows 11 evaluation virtual machine on the build server) and the publisher in 0.4(b) ("FPT"; the exact legal entity is still to come), both on 2026-12-13 in [`fork-decisions.md`](fork-decisions.md). The rest of 0.4(b) and the Mac in 0.4(a) stay open.
- **Kinds of verification:**
  - **Windows 11 virtual machine:** Windows 11 Enterprise Evaluation 25H2 (x64) in QEMU 8.2.2 with KVM, UEFI Secure Boot and a software TPM, 8 processors and 16 GB, no GPU (`tools/windows-vm`, `fork/scripts/winvm.py`). Jobs run over WinRM as scheduled tasks; the browser tests run in the desktop session of the test account (`--interactive`). The evaluation licence expires on 2027-03-13.
  - **Synthetic data:** local test servers and made-up `.test` sites; no real account or service.
  - **Not verified:** Windows 10, Windows on ARM64 (`win-arm64` not built), default-browser registration and the separate application identity (the install folder and publisher are still Chromium's until 0.4(b)), signing (F8), GPU paths and performance.
- **Machine set-up, once** (times from the guest's logs):
  - Visual Studio 2026 Build Tools with the C++ and ATL components, Windows SDK 10.0.28000.2270 (435 s) and Python 3.13.1 (18 s). The Build Tools install time was not kept in a log.
  - Toolchain package for the Linux cross build: packed in the guest in 626 s, 2.11 GB (`ce0237ab4c.zip`), uploaded in 25 s; installed on Linux with `toolchain-install` in 117 s. It stays outside the repository.
  - Vietnamese language pack (vi-VN, with the Telex keyboard): `install-vietnamese.ps1`, 1,015 s. Windows keeps vi out of a program's preferred UI languages until the pack is installed (French and German are kept without one).
  - Account lockout turned off for the test account (`net accounts /lockoutthreshold:0`, now also in `firstlogon.ps1`). Each browser test starts a fresh profile, and Chromium's check for a blank Windows password (`CheckBlankPasswordWithPrefs`, through `LogonUser` with an empty password) makes one failed logon per test (event 4625). Windows' default policy, 10 failures in 10 minutes, locked the account three times during the test runs (event 4740), and WinRM then refused the jobs.
- **Builds** (`build.py --detach`; start times in UTC, 2026-12-13):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `win-dev-1797154945` (09:42) | `chrome`, `mini_installer`, `vietbrowser_unittests`, `vietbrowser_browser_tests` | exit 1: the installer archive packs `snapshot_blob.bin` without a dependency on the target that writes it → patch 0034 | 0.1 min | 1.5 GB |
  | `win-dev-1797155065` (09:44) | the same | exit 1, 12 failed steps: "Too many open files" when reading the Windows SDK through the case-insensitive mount → `build.py` raises the open-file limit | 15.4 min | 27.5 GB |
  | `win-dev-1797156056` (10:01) | the same, and `chromedriver` | exit 1 after the full build (50,128 steps): `protected_domains_unittest.cc` built a `base::FilePath` from a `std::string` → `FilePath::FromUTF8Unsafe` | 128.1 min | 29.9 GB |
  | `win-dev-1797163787` (12:10) | the same | exit 1: `carry_over_browsertest.cc` compared a wide string with a narrow one | 0.6 min | 22.2 GB |
  | `win-dev-1797163862` (12:11) | the same | exit 0 | 0.9 min | 6.8 GB |
  | `win-dev-1797164331` (12:18) | `vietbrowser_browser_tests`: Chromium's test launcher names its Windows firewall rules with the installer's strings, so the target depends on `//chrome/installer/util:strings`, as `browser_tests` does | exit 0 | 0.4 min | 5.7 GB |
  | `win-dev-1797165829` (12:43) | `vietbrowser_browser_tests`: the system-language helper, and the test pages listed as data | exit 0 | 1.4 min | 11.5 GB |
  | `win-dev-1797166913` (13:02) | `vietbrowser_browser_tests` | exit 1: `switches::kNoErrorDialogs` is in `base/base_switches.h` | 0.5 min | 6.3 GB |
  | `win-dev-1797167049` (13:04) | `vietbrowser_browser_tests` | exit 0 | 0.7 min | 5.6 GB |
  | `win-dev-1797174678` (15:11) | `vietbrowser_browser_tests`, `vietbrowser_unittests`, final sources | exit 0, 5 steps | 1.2 min | 9.0 GB |
  | `linux-dev-1797167738` (13:15) | `chrome`, `vietbrowser_unittests`, `vietbrowser_browser_tests` | exit 1 after 51,718 steps: the Linux branch of the new helper passed a `std::string_view` to `Environment::SetVar` | 110.5 min | 31.6 GB |
  | `linux-dev-1797174405` (15:06) | the same | exit 0, 34 steps | 0.7 min | 20.9 GB |

  - The Linux build was a full rebuild: adding `win` to the checkout's target systems re-extracted clang at 15:52 (UTC+8) on 2026-12-13, which made every object out of date. This is a one-time cost.
  - `gn check` passed on `//vietbrowser/test:*` for Windows (3 s, then 2 s) and on `//vietbrowser/*` for Linux (5 s, then 3 s).
- **What changed:**
  - **Patch 0034** (`chrome/installer/mini_installer/BUILD.gn`, +3): the installer archive depends on `//v8:run_mksnapshot_default` when it packs `snapshot_blob.bin`, as a build made on Linux does.
  - **Patch 0035** (2 files, +28): `vietbrowser_behaviors.cc` for setup, a copy of Chromium's, and VietBrowser's entries in the installer's string table.
  - **Tests set the system's languages the way each system reads them:** `vietbrowser/test/system_ui_languages.{h,cc}` (`ScopedSystemUiLanguages`) sets `LANGUAGE` on Linux and the thread's preferred UI languages on Windows (`SetThreadPreferredUILanguages`, which Chromium reads first), and checks that Windows kept them. Nine test files use it in place of `LANGUAGE`. The `covers:` lines of the first-run and interface-language tests now name the Windows form.
  - **Windows-only test changes:**
    - the test pages under `chrome/test/data` that the tests load are listed as the target's data, so that they are staged;
    - `CarryOverCorruptPreferencesTest` adds `--noerrdialogs`: with no browser window yet, Windows shows the unreadable-profile message as a native message box, which waits for a click;
    - `CarryOverUnknownPreferenceTest.UnknownKeyIsKept` writes the content languages instead of the homepage, which Windows keeps in "Secure Preferences" as a protected setting;
    - `VietnameseInputTest.CompositionTools` does not run on Windows: the field's input method there is always TSF (`InputMethodWinTSF`), which commits a composition set straight on the field. The same steps passed with a neutral input method (`ui::ScopedTestInputMethodFactory`, a temporary diagnostic test, since removed). Composition through Windows' own Telex keyboard is part of task 7.4.
- **Staging:** `winvm.py stage-build` packs 5,235 files, 3.09 GB, in 10 to 16 s (19 to 26 s for the command); the guest unpacks them in 66 to 97 s.
- **Smoke test on Windows 11** (`winvm.py smoke`, `smoke_test.py` against an HTTPS test server, the browser installed by `mini_installer.exe` for the test account): 14 of 14 checks, 33.0 s. Start 21.3 s; the page over TLS 1.3 with the brands "Chromium" and "VietBrowser"; a second tab and a second window; on quit, both browser processes exited within 1.1 s; the page opened 1.68 s before quitting is in history; no crash.
- **Unit tests on Windows** (`vietbrowser_unittests.exe`): 42 of 42, as SYSTEM and again in the desktop session (`--interactive`, 2 s of tests, 33 s for the job). Linux has 43: one test is Linux-only.
- **Browser tests on Windows** (`vietbrowser_browser_tests.exe --interactive --jobs 1`, no retries; counts exclude the 7 `PRE_` steps):

  | Run | Build | Result | Time |
  |---|---|---|---|
  | First full run | `-1797164331` | 142 of 179 passed, 30 failed, 4 timed out, 3 crashed. The interface stayed English (`LANGUAGE` has no effect on Windows), test pages were not staged (404), and the Windows-only issues above | 684 s |
  | Subset of the failed areas | `-1797165829` | 57 of 60: the corrupt-profile test timed out on the message box; `UnknownKeyIsKept`; `CompositionTools` | 294 s |
  | Second full run | `-1797167049` | 182 of 184: `CompositionTools` failed (TSF), and `SecurityServerTest.BreachedPasswordWarned` timed out at 45 s after the password form loaded | 457 s |
  | **Final run** | `-1797174678` | **182 of 182 passed, 0 skipped** | 393 s (404 s for the job) |
  | `SecurityServer*` again, 3 runs | `-1797174678` | 16 of 16 each time, 48 of 48 | 156, 150 and 155 s |

  - The one time-out of `BreachedPasswordWarned` was not seen again in 5 later runs (the subset, the final run and the 3 runs above). It is noted, not explained.
  - The final run includes, on Windows: `FirstRunLanguageTest/0` to `/6`, `VietnameseUiTest`, `FrenchUiTest`, `ContentLanguagesTest`, `ChangeInterfaceLanguageTest.SwitchToEnglish` (with its relaunch), the 8 `HistorySiteDeletion*` tests, `CarryOverVietnameseTest`, `BrowserFrameVietnameseTest`, `NewTabPageVietnameseTest` and `VietnameseSettingsSearchTest.CompositionInSearch`.
- **The installed browser follows Windows' display language** (installed VietBrowser, fresh profile, ChromeDriver, `ui-language-check.ps1`; no `--lang` in the launch line each time):

  | Windows display language | Page `lang` | `navigator.languages` | chrome://version title | Time |
  |---|---|---|---|---|
  | English | en | en-US, en, vi-VN, vi | "About Version" | 40 s |
  | Vietnamese (`Set-WinUserLanguageList vi-VN,en-US`, `Set-WinUILanguageOverride vi-VN`, restart 178 s) | vi | vi-VN, vi, en-US, en | "Giới thiệu Phiên bản" | 42 s |
  | English again (restart 162 s) | en | en-US, en, vi-VN, vi | "About Version" | 40 s |

- **Linux, re-checked after the shared test changes** (build `-1797174405`):
  - browser tests, headless, 4 jobs: 186 results, 174 passed and 12 skipped (they need a window system), 94 s;
  - the 12 under X11 (Xvfb in the container, 1 job, with the two other `HistorySiteDeletion` tests): 14 of 14, 14.7 s;
  - `vietbrowser_unittests`: 43 of 43, 0.5 s;
  - Python tests: 288, OK with 2 skipped (the `cryptography` cross-check, as before), 10.7 s.
- **Gate F6:** still `PENDING`. `win-x64` builds and passes the smoke test on Windows 11. `win-arm64` is not built, and Windows 10 and ARM64 machines are missing.

### 2026-12-12: "Delete all from this site" on the history page, on Linux (add-history-site-deletion, tasks 1.1 to 4.1; 4.2 not done)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. The tree now has 31 VietBrowser patches: patch 0031 is new.
- **Kinds of verification:**
  - **Linux build:** every result below comes from the built browser and from VietBrowser's and Chromium's test binaries, on this machine.
  - **Synthetic data:** made-up `.test` sites and titles. The screenshots load local HTTPS pages in the build container, with the network off.
  - **Not verified:** Windows 11 and macOS (task 4.2).
- **What was built:**
  - `//vietbrowser/browser/history` (new): a history database task that finds every URL row of a domain and its subdomains, hidden rows included, and deletes them with `HistoryBackend::DeleteURLs`. A `chrome.send` handler, `vietbrowserRemoveSiteHistory`, refuses when `AllowDeletingBrowserHistory` is false, when the domain is not a plain host name (empty, or with `:`, `/`, `@`, a space and so on), and while a removal is running.
  - **Patch 0031** (4 files, +90): `history_ui.cc` adds the strings and the handler, and the page gets the menu item, the dialog and the call (`history_list.html.ts`, `history_list.ts`).
  - Four strings in English and Vietnamese. The English follows Chromium's own words on the page, "Delete from history" and "Delete": "Delete all from this site". The first draft said "Remove"; the screenshots showed the mismatch, and the strings, the spec and the design were changed before the runs below. Vietnamese: "Xoá mọi lượt truy cập trang web này", with "nhật ký" for history, as Chromium's Vietnamese has it.
- **Builds** (`build.py linux-dev --detach`; start times in UTC, 2026-12-11):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1797006819` (16:33) | `vietbrowser_unittests` | exit 0, 8 steps | 0.2 min | 3.7 GB |
  | `-1797007081` (16:38) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` with patch 0031 | exit 0, 32 steps, with the history page's TypeScript check, lint and bundle | 0.6 min | 6.9 GB |
  | `-1797007436` (16:44) | `vietbrowser_browser_tests` | exit 1: a Chromium 156 name in the new test (`omnibox::AutocompleteMatchType::kHistoryUrl`) | 0.3 min | 4.4 GB |
  | `-1797007474` (16:44) | the same | exit 0, 2 steps | 0.4 min | 5.6 GB |
  | `-1797007812` (16:50) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` with the "Delete" wording | exit 0, 28 steps | 0.5 min | 6.8 GB |
  | `-1797007916` (16:52) and `-1797008360` (16:59) | `vietbrowser_browser_tests` (a test expectation, then a comment) | exit 0, 2 steps each | 0.4 and 0.5 min | 5.5 and 5.8 GB |
  | `-1797008075` (16:54) | `browser_tests`, `components_unittests`, `unit_tests` | exit 0, 5 steps | 0.3 min | 9.4 GB |

  - `gn check` passed on `//vietbrowser/browser/history/*` (1.6 s), `//chrome/browser/ui/webui/history:history` (1.7 s) and `//vietbrowser/test:vietbrowser_browser_tests` (1.6 s).
  - `apply.py --check`: 31 of 31 "already applied", in 16.5 s. Footprint: 31 patches, 107 patched files, +943 −119 lines, 12 branding files.
  - With a temporary git index on Chromium's HEAD, the 30 patches for the main repository apply in series order, in 21.4 s. 0007 is for the DevTools submodule.
- **Unit tests** `SiteDomainForDeletionTest` (3) and `SiteDeletionTest` (4), on a real history database in a temporary folder: 21 of 21 in 3 runs, 1.9 s. They cover upper case and Unicode domains (`đànẵng.vn` becomes `xn--nng-8ka8v493n.vn`), a port, a hidden subframe row, a bookmark-only row, a look-alike domain (`vi-du-khac.test`), a subdomain that leaves its parent, and 400 pages.
- **Browser tests `history_site_deletion_browsertest.cc`** (8 tests; each spec scenario has a `covers:` comment):

  | Test | Scenarios | Result |
  |---|---|---|
  | `RemoveAllFromSiteWithMoreVisitsThanLoaded` | more visits than loaded; address bar after removal; history search after removal; the list updates; cookies kept | The page had loaded 150 of 201 entries. After confirming, 0 of 200 pages of `nhieu-trang.test` are left and `khac.test` stays. "Trang số" finds nothing. The address bar suggests no page of the site, and its learned shortcut is gone. The cookie stays. The list shows only `khac.test`, without a reload. Screen readers hear "History of nhieu-trang.test deleted" |
  | `SubdomainsIncludedOtherSitesUntouched` | subdomains included; other sites untouched | The entry for `www.vi-du.test/a` shows `vi-du.test`. Its three pages are gone; `vi-du-khac.test` stays |
  | `CancelledRemovesNothing` | cancelled | 200 of 200 left, nothing announced |
  | `DialogInVietnamese` | dialog in Vietnamese | "Xoá mọi lượt truy cập trang web này", "Xoá toàn bộ nhật ký của nhieu-trang.test?", the text, "Huỷ", "Xoá", and "Đã xoá nhật ký của nhieu-trang.test" |
  | `ActionNotShown` (policy false) | policy forbids deleting history | Not in the menu; "More from this site" is |
  | `RequestRemovesNothing` (policy false) | the same, a request sent anyway | `false`, 200 of 200 left |
  | `EntryWithoutDomainHasNoAction` | entry without a domain | Not shown for a `file:` entry, shown for a web entry |
  | `RequestFromThePage` | (design D2) | Six bad domains refused; `VI-DU.test` deletes `vi-du.test` and its subdomain |

  - Under X11 (Xvfb in the container), one job, no retries: 8 of 8, then 24 of 24 in 3 runs in a row, 29.4 s.
  - Headless: 2 passed, 6 skipped with the printed reason (the history page's list needs a window system), 2.3 s. The test launcher reports a skipped test as passed; the skips were counted from each test's output.
- **Screenshots:** the menu, the dialog and the list after confirming, in English and Vietnamese, from the built browser under Xvfb, 18.5 s for both. They are review material only, kept outside the repository.
- **Chromium's tests (task 3.2):**

  | Binary | Filter | Result | Time |
  |---|---|---|---|
  | `browser_tests`, X11, 4 jobs | `HistoryTest.*:HistoryListTest.*:HistoryWithHistoryEmbeddingsTest.*:HistorySupervisedUser*` (the history page's WebUI tests, and other tests with these names) | 203 of 203 | 18.5 s |
  | `components_unittests` | `HistoryBackendTest.*` | 97 of 97 | 9.1 s |
  | `components_unittests` | `ShortcutsBackendTest.*` (it is not in `unit_tests`) | 14 of 14 | 3.1 s |

- **Regression runs (task 4.1):**

  | Binary | Filter | Result | Time |
  |---|---|---|---|
  | `vietbrowser_browser_tests`, headless, 4 jobs | all | 186 results: 174 passed, 12 skipped. The skipped tests are the 6 new history-page tests, the 5 carry-over tests and `BrowserFrameTest.GtkThemeOnLinux`, each with its reason | 89.3 s |
  | `vietbrowser_browser_tests`, X11, 1 job | those 12, with the 2 other new tests | 14 of 14 | 14.8 s |
  | `vietbrowser_unittests` | all | 43 of 43 | 0.5 s |
  | Python, `fork/scripts/tests` | all | 265 run, OK, 2 skipped (as before) | 11.3 s |

  - `CarryOverTest.SiteDeletionFromHistoryPageLeavesVisits` still passes: Chromium's own steps (select all, delete) delete the 150 loaded entries and leave 50 of 200. VietBrowser keeps those steps as they are. The test's comment now names the new action and its tests.
  - `verify.py strings`: PASS, 28,826 strings in en-US and vi (8 new), 0.3 s. `verify.py catalogs`: PASS, 0 of 14,046 messages without Vietnamese (4 new), 42.5 s.
- **Updated:** roadmap row 32, the capability map's "Browsing history and search" row, and the carry-over row "Delete history" with its verification line. `add-vietnamese-text-matching` now plans its patches as 0032 and 0033.

### 2026-12-11: interface language changed in settings with a relaunch, and Vietnamese input in the address bar, on Linux: gate F9 passed on Linux (establish-chromium-fork, tasks 4.3 and 4.5)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. The tree now has 30 VietBrowser patches: two new ones, 0029 and 0030, on top of the uncommitted work of the records below.
- **Kinds of verification:**
  - **Linux build:** every result below comes from the built browser and from VietBrowser's and Chromium's test binaries, on this machine.
  - **Real input stack, X11:** IBus 1.5.26 with the Unikey engine (ibus-unikey 0.7.0~beta1) and IBus's GTK 3 input module, under Xvfb with openbox, in the build container with the network off. xdotool types real X11 key events. The build image gained these packages: `tools/chromium-build/Dockerfile`, image `vietbrowser-chromium-build:e3c3a50edd41`, built in 213 s.
  - **Local pages:** history and pages come from local test servers. In the input test, Enter opens a search whose address carries the typed words; nothing leaves the container.
  - **Not verified:**
    - Unikey and EVKey on Windows, and macOS input sources (task 7.4). Their procedures are in `docs/quality/manual-tests.md`.
    - ibus-bamboo: it is not in Ubuntu 22.04's archive. The `retype-address-bar` scenario sends what Unikey and EVKey send on Windows.
- **What was found:**
  - **Interface language (task 4.3).**
    - On Linux, Chromium takes the interface language only from the environment (`LANGUAGE`, `LC_ALL`, `LC_MESSAGES`, `LANG`), and ignores the language preference `intl.app_locale`.
    - Its settings offer "Display in this language" and the Relaunch button only on Windows.
    - **Patch 0029** (14 files, +46 −37) makes the preference win over the environment, as on Windows. It also builds the settings control, its handler and its two strings for Linux. Three Chromium settings test files are changed, so that they build against the page's Linux interface.
    - An empty preference, the default, changes nothing: the first-run tests of task 4.2 still pass.
  - **Telex in the address bar (task 4.5).** Reproduced before the fix, with three kinds of input tools:
    - **Tools that compose** (IBus Unikey): no corruption. Chromium already handled them.
    - **Tools that retype** (Backspace, then the changed letter: Unikey and EVKey on Windows): the first Backspace deletes only the suggestion. With real X11 key events, "vieetj nam" became `vieệt nam`. In the browser test: `vieệt nam`, `hoaà bình`, `hoòa` and `dđà nẵng`.
    - **Tools that edit the text around the caret:** `vieệt namn`. Chromium's text field extended a backwards selection (the suggestion) from its start and end, not from its first and last characters.
    - **Patch 0030** (4 files, +49 −1) is the fix, with `//vietbrowser/browser/omnibox`. The address bar notes a Backspace that deletes only the suggestion. If the next letter is the letter before the caret with other Vietnamese marks, it replaces that letter. The text field's surrounding-text deletion now works as Blink's does. Design D6 records the approach, the rejected alternative and the remaining case ("goòng").
- **Builds** (`build.py linux-dev --detach`; start times in UTC):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `-1796997631`, `-1796997752`, `-1796998038`, `-1796998215` | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 1, fixed in turn: <br>• a missing out-of-line constructor<br>• a Windows-only method in the settings test proxy (TS2739)<br>• two Chromium 156 names in the new test<br>• the rebranded settings strings needed regenerating (`apply.py`, 16.1 s) | 0.1 to 0.4 min each | 3.0 to 7.7 GB |
  | `-1796998381` (14:13) | the same | exit 0, 236 steps | 1.8 min | 22.3 GB |
  | `-1796998543` (14:15) | the same | exit 0; the settings language handler is registered on Linux too | 0.5 min | 7.8 GB |
  | 8 builds, 14:17 to 14:31 | `vietbrowser_browser_tests` (test fixes) | exit 0, 2 steps each | 0.3 to 0.4 min each | 5.5 to 5.7 GB |
  | `-1796999686` (14:34) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` with patch 0030 | exit 0, 27 steps | 0.7 min | 19.3 GB |
  | 14:36 and 14:38 | `chrome` without patch 0030, for the real-key reproduction, then with it again | exit 0 | 0.4 and 0.7 min | 5.5 and 20.5 GB |
  | `-1797000014` (14:40) | `unit_tests`, `browser_tests`, `views_unittests`, `ui_base_unittests` | exit 0, 327 steps | 2.2 min | 29.8 GB |
  | 14:43 and 14:58 | `ui_base_unittests` without patch 0029's `l10n_util.cc` change, then everything with it again | exit 0 | 0.3 and 0.4 min | 4.7 and 8.0 GB |

  - `gn check` passed on `//vietbrowser/browser/omnibox/*`, `//chrome/browser/ui/views/omnibox:impl` and `//vietbrowser/test:vietbrowser_browser_tests`, in 3.8 s.
  - `apply.py --check`: 30 of 30 "already applied", in 33.7 s. Footprint: 30 patches, 103 patched files, +853 −119 lines, 12 branding files.
  - With a temporary git index on Chromium's HEAD (the working tree untouched), the 29 patches for the main repository apply in series order. 0007 is for the DevTools submodule.
- **`localization/changing-the-interface-language#switch-to-english` (task 4.3):**
  - **Browser test `ChangeInterfaceLanguageTest`.** The interface starts in Vietnamese (`LANGUAGE=vi`), with two windows: `/title1.html`, `/title2.html` and settings > Languages; and `/title3.html`.
    - English's menu shows "Hiển thị VietBrowser bằng ngôn ngữ này | Chạy lại". The test ticks it and presses Relaunch.
    - After the relaunch: locale `en-US`, the same windows and tabs, and the restored settings page says "This language is used to display menus, settings, alerts, and other text in VietBrowser".
    - Results: headless 2 of 2, 2.3 s; under X11, 2 of 2.
    - The test launcher replaces only the start of the new process. The test checks that Chromium asked for it.
  - **Real relaunch, `fork/scripts/relaunch_test.py` (new).** The browser starts in Vietnamese under Xvfb with openbox, with two windows. English is chosen in settings and Relaunch is pressed. The browser starts its new process itself. The script then reads, over DevTools on a fixed port, the new process's windows, tabs and interface language.
    - The final script passed 30 runs out of 30, about 4.5 s each. Each time: Vietnamese before, English after, the same two windows with their three and one tabs, and exactly one new browser process.
    - Earlier versions of the script ran 12 times. In 11, the windows, tabs and language were right; only the script's own process count was wrong (fixed).
    - **Once, the relaunched browser had only the settings tab.** That was 1 run of 42 in all, and it did not happen again in the 41 later runs. The cause is not known. It stays open: if testers see a relaunch lose tabs, this is where to look.
  - The chosen language moves to the top of the content-language list ("English (United States), Vietnamese, English"). That is Chromium's behavior on Windows too.
- **`localization/vietnamese-input-in-browser-fields#*` (task 4.5), gate F9 on Linux:**
  - **`fork/scripts/input_test.py` (new),** with real X11 key events through IBus:

    | Scenario | Before patch 0030 | After |
    |---|---|---|
    | `ibus-unikey-address-bar`: Telex "vieetj nam" with IBus Unikey, `vietnamnet.vn` in history | PASS, `việt nam` | PASS, `việt nam` |
    | `retype-address-bar`: the keys Unikey and EVKey send (v i e ⌫ ê ⌫ ệ t, space, n a m) | **FAIL, `vieệt nam`** | PASS, `việt nam` |
    | `ibus-unikey-settings-search`: "tifm kieesm" with IBus Unikey | PASS, `tìm kiếm`, 9 matches | PASS, `tìm kiếm`, 9 matches |
    | `ibus-unikey-settings-search-narrow`: the same in a 700-pixel window | not run | PASS, `tìm kiếm`, 9 matches |

    - The last full run took 19.2 s; the report and screenshots are in `logs/input-20261211-223919`.
    - Script fixes found by running it:
      - `ibus engine` exits 1 until an engine is set, and when `setxkbmap` fails under Xvfb.
      - xdotool's window search can fail with BadWindow, so it is tried again.
  - **Browser tests:**
    - `VietnameseInputTest` (4 tests) and `VietnameseSettingsSearchTest.CompositionInSearch` (1 test).
    - Headless: 5 of 5 after the fix, in 7.1 s. Before the fix, the retype and surrounding-text tests failed as listed above.
    - Under X11, with one job: 7 of 7, together with the language test, in 18.3 s.
    - With two jobs on one display, two input tests failed: the two browsers took each other's keyboard focus. They pass with one job, as `manual-tests.md` says.
  - **Settings search in a narrow window:** sent as raw IME messages, the committed word left the caret at the start ("kiếm tìm"). With real IBus in a narrow window (the table above), the field is right. The browser test therefore uses a desktop-sized window.
  - **Unit tests `VietnameseRetypeTest`:** 8 of 8.
- **Regression runs:**

  | Binary | Filter | Result | Time |
  |---|---|---|---|
  | `vietbrowser_browser_tests`, headless, 4 jobs | all | 185 runs with the `PRE_` parts; launcher summary: 178 results, 172 passed, 6 skipped. The skipped tests are the 5 carry-over tests and `BrowserFrameTest.GtkThemeOnLinux`, which skip headless with a reason; none failed. Run twice | 88.9 s and 93.1 s |
  | `vietbrowser_unittests` | all | 36 of 36 | 0.3 s |
  | `views_unittests` | `TextfieldTest.*:*Textfield*` | all passed | 3.0 s |
  | `unit_tests` | `OmniboxViewViews*:*OmniboxView*:*Textfield*` | 75 of 75 | 6.3 s |
  | `browser_tests` | `SettingsTest.Languages:SettingsLanguagePageTest.*:*OmniboxView*` | 4 of 5 | 4.1 s |
  | `ui_base_unittests` | `L10nUtil*` | 16 of 22 | 0.05 s |
  | Python, `fork/scripts/tests` | all | 265 passed, 2 skipped | 11.7 s |

  - **`SettingsLanguagePageTest.LanguageMenu` fails.** Its case "translate target language is labelled" finds no translate-target label. Patch 0011 hides that label because VietBrowser has no translation service. Not re-run without patch 0029.
  - **`L10nUtilTest`: the same 6 tests fail with and without patch 0029's change** (checked with a build of `ui_base_unittests` without it). They expect Chromium's full locale list; VietBrowser ships `vi` and `en-US` only (task 4.1). The tests are:
    - `GetAppLocale_HasDefaultLocale_UseLocaleFromEnvironment`
    - `GetAppLocale_NoSupportsLocalePreference_Nb`
    - `GetAppLocale_PlatformHasDefaultLocale`
    - `GetAppLocale_PlatformHasDefaultLocalePtBr`
    - `GetAppLocale_UseLocaleFromEnvironment_FirstEntryWinsOverExactFallback`
    - `GetUserFacingUILocaleList`
  - **`verify.py`:**
    - `strings`: PASS, 28,818 strings, 0.3 s.
    - `catalogs`: PASS, 0 of 14,042 messages without Vietnamese, 43.2 s.
    - `brand`: PASS, 0.08 s.
    - `keys`: PASS, 2.7 s.
    - `features`: FAIL, 25 features set by a command-line switch. That check belongs to `add-scam-and-login-protection` task 2.3, which is not done; this work does not touch it.
- **Gate F9:** `PASSED` on Linux. Its Windows and macOS runs are task 7.4, with the procedures in `docs/quality/manual-tests.md`.

### 2026-12-11: carry-over claims checked on the Linux branded build, and the product documents updated (establish-chromium-fork, tasks 6.2 and 6.3; 6.4 not done)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`, 28 VietBrowser patches.
- **Kinds of verification:**
  - **Linux build:** every result below. It comes from the built browser, VietBrowser's test binaries and Chromium's own test binaries, on this machine.
  - **Local test servers:** VietBrowser's checks load pages from embedded test servers under made-up host names, with host-resolver rules. The X11 runs use Xvfb in the build container, with the network off.
  - **Not verified:** Windows 11 and macOS (tasks 7.1, 7.2).
- **Builds** (`build.py linux-dev --detach`; start times in UTC):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `vb-build-linux-dev-1796990352` (11:59) | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 0, 0 steps | 0.1 min | 3.2 GB |
  | `vb-build-linux-dev-1796990622` (12:03) | `browser_tests`, `unit_tests`, `components_unittests`, `base_unittests` | exit 0, 3,938 steps | 8.5 min | 28.1 GB |
  | `-1796992136`, `-1796992213`, `-1796992286`, `-1796992369`, `-1796992403`, `-1796992468` | `vietbrowser_browser_tests` (the new test file) | exit 1, compile errors in the new file: headers missing from its include list, Chromium 156 names (`BrowserWindowInterface`, the omnibox scheme classifier, the permission prompt's arguments), an unused function. Fixed | 0.2 to 0.3 min each | 3.3 to 4.9 GB |
  | `-1796992517`, `-1796993235`, `-1796993448`, `-1796993661`, `-1796993803` | `vietbrowser_browser_tests` (test fixes) | exit 0, 2 steps each | 0.5 min each | 5.5 to 5.7 GB |

  `gn check out/linux-dev //vietbrowser/test:vietbrowser_browser_tests`: OK in 4.2 s. The test target now also depends on `//components/input`, `//third_party/blink/public/common` and `//ui/ozone`.
- **Task 6.2, the 34 "met by Chromium" claims.** The row-by-row table, and how the checks ran, are in `docs/product/requirements-carry-over.md`, section "Checks on the Linux branded build (task 6.2)". Every claim has a VietBrowser check, a cited Chromium test, or both. **33 of 34 hold.** "Delete history" fails and is now customize.
  - **VietBrowser's checks:** the new `fork/src/vietbrowser/test/carry_over_browsertest.cc` has 33 tests, counting the two `PRE_` parts. Each names the rows and scenarios it runs.
    - Under X11, three runs in a row: 99 of 99 passed, in 29.5 s. Once more with the test output shown: all passed, 10.9 s.
    - Headless, three runs: 28 passed in each run, 22.6 s. 5 are skipped there, with the reason printed: under the headless platform a tab brought to the front stays hidden to its page. The 5 are `TabOwnsItsWebContents`, `ScriptDialogs`, `PageCannotClickThePermissionPrompt`, `SiteDeletionFromHistoryPageLeavesVisits` and `CarryOverVietnameseTest.HistoryGroupedByDayInVietnamese`. They pass under X11 and are counted only there.
    - The first headless run failed 15 tests. 14 were test bugs, fixed:
      - Chromium's simulated key presses skip the browser's own shortcuts, so a test helper sends keys the way a real keyboard does. Shortcuts also need an active window, which Xvfb without a window manager does not give by itself.
      - New windows open at once, so the tests no longer wait for one to open.
      - "Leave site?" needs the test set-up Chromium's own tests use.
      - A leftover user gesture let a popup through.
      - The address-bar test expected Chromium's exact search URL and the wrong punycode.
      - The mixed-content image went to the HTTP server's port.
      - The arrow keys in the tab strip also stop on each tab's close button.
      - Some failures came from the headless platform, as above.
    - The 15th failure is a real gap. On the history page, "remove from history" for a site deletes only the visits the page has loaded: 150 of 200, leaving 50. The test now records that behavior. The row is customize, with a new follow-up change `add-history-site-deletion` (roadmap row 32).
    - Values the tests logged:
      - the full-screen notice "http://fullscreen.test:… – To exit full screen, press Esc";
      - in the container with no network, the offline error page;
      - a script dialog titled "hop-thoai.test:… says";
      - the history page with 150 loaded and 150 selected;
      - "Not secure" on an HTTP page; security level 6 (warning) with an HTTP image allowed on an HTTPS page;
      - F6 order: toolbar, tab strip, web content;
      - the right arrow from tab 0: close button of tab 0, then tab 1;
      - Vietnamese history headings "Hôm nay - Thứ Sáu, 11 tháng 12, 2026" and "Hôm qua - Thứ Năm, 10 tháng 12, 2026".
  - **Smoke test:**
    - `smoke_test.py` step 5 (quit) now finds the browser's processes before quitting, children included, by walking `/proc`. It then checks that all of them exit. A process that has exited but not yet been collected by its parent (a zombie) does not count as running.
    - `smoke_test.py --target linux-dev`: 14 of 14 checks in 1.8 s, with 13 browser processes found before quitting.
    - `test_smoke.py`: 5 of 5 in 0.97 s, including a new test for a child process that does not carry the profile marker.
  - **Chromium's own tests cited by the rows,** on the same build, no retries:

    | Binary | Filter | Result | Time |
    |---|---|---|---|
    | `base_unittests` | `TimeFormattingTest.*` | 17 of 17 | 0.13 s |
    | `components_unittests` | `PrefServiceTest.*:JsonPrefStore*:AutocompleteInputTest.*:IDNSpoofChecker*:TemplateURLTest.*:HistoryBackendTest.*:PermissionRequestManager*:SecurityStateTest.*` | 374 of 374 | 9 s |
    | `unit_tests` | `TabStripModelTest.*:AcceleratorTableTest.*:GetAcceleratorListTest.*:OmniboxViewTest.*:OmniboxViewViewsTest.*` | 321 of 321 | 18 s |
    | `browser_tests`, headless, 8 jobs | `ChromeSecurityExploitBrowserTest*:ChromeURLDataManager*:BrowserCommandControllerBrowserTest.*:BrowserCommandsTest.*:BrowserTest.*:ExclusiveAccessBubbleViewsTest.*:UnloadTest.*:PopupBlockerBrowserTest.*:DNSErrorPageTest.*:ErrorPageOfflineTest*:DownloadTest.*:JavaScriptDialogTest.*:BrowsingDataRemoverBrowserTest.*:ProfileErrorBrowserTest.*:SecurityStateTabHelperTest.*:PageInfoBubbleViewBrowserTest.*:CertificateViewerUITest.*:GeolocationBrowserTest.*:PermissionRequestManagerBrowserTest.*:HistoryTest.*:HistoryListTest.*` | 823 tests: 781 passed, 32 failed, 7 crashed, 3 timed out | 190.6 s |
    | `browser_tests` under X11 | the 42 that did not pass headless | 37 passed, 1 failed, 4 crashed | 11 s |
    | `browser_tests` under X11 | `ErrorPageAutoReloadTest.AutoReload` | 1 of 1 | 2.6 s |

    - The first `components_unittests` and `unit_tests` runs were started without `--ozone-platform=headless`. They crashed in set-up: 7 crashed and 58 did not run in 8.1 s, and 33 crashed and 284 did not run in 2.6 s. Both were run again with that switch, with the results above.
    - The test launcher reports a skipped test as passed. 818 of the 823 browser tests are reported as passed.
    - The 5 that did not pass test no carry-over claim:
      - `DownloadTest.DownloadHistoryCheck` expects a "maybe dangerous" download verdict; download reputation checks are off until a provider exists (D4).
      - Four password-reuse tests crash in their own set-up, before they check anything: `PageInfoBubbleViewBrowserTest.VerifyEnterprisePasswordReusePageInfoBubble`, `PageInfoBubbleViewBrowserTest.VerifySavedPasswordReusePageInfoBubble`, `SecurityStateTabHelperTest.VerifyEnterprisePasswordReuseMaliciousContentAndSecurityLevel` and `SecurityStateTabHelperTest.VerifySignInPasswordReuseMaliciousContentAndSecurityLevel`. VietBrowser changes password-reuse warnings (add-scam-and-login-protection, patch 0018). The cause was not investigated in this task; it is left for that change.
  - **Classification check:** `tools/check_carry_over.py`: OK, 33 met by Chromium, 39 customize, 10 drop, in 0.08 s.
  - **Row notes added:**
    - Keyboard shortcuts: Ctrl+L is not reserved, so a page that cancels keys keeps it; shortcuts need an active window.
    - Navigation error pages: the offline page has no Reload button and reloads by itself.
    - Keyboard operability: the arrow keys also stop on each tab's close button.
- **Task 6.3, product documents:**
  - `docs/product/capability-map.md`:
    - The class legend says what delivers each row: Chromium, our own code, or a service.
    - Rows checked by 6.2 are marked as checked: keyboard shortcuts, error pages, downloads, trust boundaries, site permissions and the settings framework.
    - Rows documented in Chromium but not checked yet stay marked [K]. A proposed change, `add-baseline-specs`, would check them.
    - Browsing history now names `add-history-site-deletion`.
  - `docs/product/roadmap.md`:
    - A new "M1-F progress on 2026-12-11" block lists the gates and the done and open tasks.
    - Row 32 `add-history-site-deletion` is added, with a node in the graph.
    - The M1-F Linux criterion now points to the carry-over checks.
  - `README.md`: rewritten with the status (M1-F), the stack, how to build and test the fork on Linux, the layout, and a note on the paused Tauri version in `../wb_old`.
  - **Links:** every relative link resolves, anchors included: 12 in the README, 6 in the roadmap, 7 in the capability map, 1 in the carry-over document.
  - **The README's commands, run as written on the host** with `VB_CHROMIUM_ROOT=~/vb-chromium`:

    | Command | Result | Time |
    |---|---|---|
    | `python3 fork/scripts/build_env.py image` | exit 0, image present | 0.1 s |
    | `python3 fork/scripts/sync.py --check-only` | exit 0: pinned 156.0.8078.149 matches the checkout; 45.9 GB; 444.8 GB free | 4.8 s |
    | `python3 fork/scripts/apply.py` | exit 0, nothing written; 28 patches | 16.3 s |
    | `python3 fork/scripts/build.py linux-dev chrome chromedriver` | exit 0, 2 steps | 11.8 s |
    | `python3 fork/scripts/smoke_test.py --target linux-dev` | exit 0, 14 of 14 checks | 2.2 s |
    | `python3 fork/scripts/build.py linux-dev vietbrowser_browser_tests vietbrowser_unittests` | exit 0, 0 steps | 9.3 s |
    | the test block (`vietbrowser_unittests` and `vietbrowser_browser_tests`, headless) | exit 0, "SUCCESS: all tests passed" for both, 178 runs in the browser tests | 52.5 s |
    | `python3 fork/scripts/verify.py strings` | PASS, 28,814 strings | 0.36 s |
    | `python3 -m unittest discover -s fork/scripts/tests` | 265 run, OK, 3 skipped: they need CairoSVG and Pillow (in the brand environment, where they run and pass) | 10.6 s |

    The README's first-time `python3 fork/scripts/sync.py` was not run, because it would sync the already patched checkout again. Its `--check-only` form ran.
- **Not done: task 6.4.**
  - No comparison sheet was found in this repository, in `../wb_old` or in the git history.
  - `docs/so-sanh-bao-mat-vietbrowser.docx` compares security features and has no engine row.
  - The Google Drive connector was not authorized in this session.
  - The proposed text for the engine row, waiting for the sheet: "Engine: a fork of Chromium 156 (decision 2026-12-09), the same engine on Windows and macOS. Today: Linux development builds. Plan: M1-F, then MVP."
- **Open:**
  - Task 6.4, as above.
  - The capability map's [K] rows, which nothing has checked yet.
  - The 4 crashing password-reuse tests, left for add-scam-and-login-protection.
  - Windows and macOS (tasks 7.1 to 7.3, deferred to 0.4(a) and 0.4(b)).

### 2026-12-11: full checks for the browser frame, the new-tab page and the VietSoft identity, on Linux (add-vietbrowser-frame task 7.1, add-new-tab-page task 5.1, add-vietsoft-visual-identity task 5.1)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`.
- **What was run:** the three tasks ask for the same checks on the same tree, so one run covers all three.
  - The tree has 28 patches. It includes the uncommitted add-scam-and-login-protection work (patches 0026 to 0028) and the carry-over tests of the record above.
  - The traffic test ran on the last build of that record. Later changes touched only test code and documents.
- **Kinds of verification:**
  - **Linux build:** every result below, on this machine.
  - **Local test pages:** the browser tests use embedded test servers and host-resolver rules. The server tests use `services/security-server` in test mode.
  - **Real network:** the traffic test runs the browser on this machine's network for 10 minutes and records every host it contacts.
  - **Not verified:** Windows 11 and macOS, deferred to 0.4(a): frame task 7.4, new-tab page task 5.2, identity task 2.2.
- **Results:**

  | Check | Asked by | Result | Time |
  |---|---|---|---|
  | Full `vietbrowser_browser_tests`, headless, 4 jobs, no retries | all three | 178 runs: 172 tests and 6 `PRE_` parts. 172 passed, 0 failed, 0 disabled; 6 skipped with a printed reason | 88.5 s |
  | The 6 skipped tests, under X11 (Xvfb in the build container) | | 6 of 6 passed, none skipped | 3.5 s |
  | `vietbrowser_unittests` | frame, new-tab page | 28 of 28 | 0.09 s |
  | `fork/scripts` tests, brand environment | all three | 265 run, OK; 2 skipped: the two device-bound session cross-checks against the `cryptography` package, which is not installed | 10.9 s |
  | `fork/scripts` tests, system Python | | 265 run, OK; 3 skipped: they need CairoSVG and Pillow, and pass in the brand environment | 10.6 s |
  | `test_brand.py`, brand environment | frame, new-tab page | 61 of 61 | 0.58 s |
  | Server tests, `services/security-server/tests` | identity, new-tab page | 42 of 42 | 16.1 s |
  | `apply.py --check --json` | all three | exit 0: 28 of 28 "already applied", nothing would be written, overlay link unchanged | 15.9 s |
  | `verify.py brand --target linux-dev` | all three | PASS: 100 brand files match the design source; 55 copies in the checkout and the build output compared | 0.11 s |
  | `verify.py strings` | all three | PASS: 28,814 strings in en-US and vi | 0.36 s |
  | `traffic_test.py --target linux-dev --scenario first-run-idle` | frame, new-tab page | exit 1, as on every run while hosts wait on decisions: 4 hosts, 0 unlisted, 4 `pending` | 605.5 s |

  - **The 6 skipped tests:**
    - `BrowserFrameTest.GtkThemeOnLinux`: the GTK theme does not load under the headless platform.
    - The 5 carry-over tests skipped headless in the record above.
  - **The 5 known failures** of add-scam-and-login-protection, which blocked these three tasks on 2026-12-10, now pass. That change fixed its tests on 2026-12-11 (record below).
  - **An earlier full run the same day,** before the carry-over tests were added: 145 of 145 in 80.5 s.
- **Traffic:**
  - Report: `~/vb-chromium/logs/traffic-20261211-200002/report.json`.
  - Hosts: `clients2.google.com`, `update.googleapis.com`, `redirector.gvt1.com` and `edgedl.me.gvt1.com`. They wait for decisions 0.4(d) and 0.4(i).
  - The last recorded run (`traffic-20261210-235737`) matched the same three list entries, with the same decisions: `clients2.google.com`, `update.googleapis.com` and `*.gvt1.com`.
  - Its fifth host, `rr4---sn-nu5gi0c-npoe7.gvt1.com`, was not contacted this time. It is a download mirror under `*.gvt1.com` that the redirector picks on each run.
  - No host is new, and the list is shorter than the last run's.
- **Patch footprint** (`apply.py --check --json`):
  - 28 patches, 89 patched files, +758 −81 lines, 12 branding files.
  - 474 Chromium files touched, 238 generated files, 373 rebranded in place.
  - Frame task 7.1 was written for 25 patches; patches 0026 to 0028 come from add-scam-and-login-protection.
  - add-vietsoft-visual-identity adds no Chromium patch, so the footprint is unchanged by that change.
- **Per change:**
  - **add-vietbrowser-frame, task 7.1: met.** Every test passes: headless, with the 6 skipped tests passing under X11. The traffic test has no unlisted host and the same pending entries as its last recorded run, as above. Open: task 7.4 (Windows and macOS).
  - **add-new-tab-page, task 5.1: met.** The host list (4) is no longer than in the last recorded run (5). Roadmap item 21 and the capability map's "New tab page customization" row were already updated in the 2026-12-10 record. Open: task 4.3 (owner review) and task 5.2 (Windows and macOS).
  - **add-vietsoft-visual-identity, task 5.1: met.** Nothing failed; every skip has its reason above. Open: task 2.2 (Windows and macOS).

### 2026-12-11: HTTPS by default, Vietnamese lookalike warnings and phishing-list freshness, on Linux against local test servers (add-scam-and-login-protection, tasks 2.4, 3.2 and 4.3; 3.2 and 4.3 not met)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`.
- **Kinds of verification:**
  - **Linux build:** every result below. It comes from the built browser and its test binaries, on this machine.
  - **Local test servers and synthetic data:**
    - The browser tests use embedded test servers, host-resolver rules and a mock certificate verifier.
    - `security_test.py` uses `services/security-server` in test mode, with synthetic lists, and a page server for made-up `*.test` sites. Its report is labelled "mock".
    - No bank site, threat feed or Google service was contacted.
  - **Not verified:**
    - Windows 11 and macOS.
    - A browser that has downloaded the Safety Tips configuration from Google. That path was read in the code, not run.
  - **Human review:** no person has reviewed `fork/lookalike/vn-domains.json` (task 3.1) or the new Vietnamese strings.
- **Builds** (`build.py linux-dev --detach`):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `vb-build-linux-dev-1796987598` | `vietbrowser_browser_tests` (HTTPS test fixes) | exit 0 | 0.4 min | 5.5 GB |
  | `vb-build-linux-dev-1796987794` | `make_top_domain_skeletons` | exit 0 | 0.1 min | 3.2 GB |
  | `vb-build-linux-dev-1796987918` | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 1: wrong include path for the navigation parameters (fixed) | 0.2 min | 4.2 GB |
  | `vb-build-linux-dev-1796987963` | the same three | exit 0, 52 steps | 0.4 min | 7.4 GB |
  | `vb-build-linux-dev-1796988071`, `-1796988163`, `-1796988328` | test binaries only | exit 0 | 0.1 to 0.4 min each | 3.5 to 5.6 GB |
  | `vb-build-linux-dev-1796988934` | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` (patch 0028, first placement) | exit 0, 108 steps | 1.2 min | 17.2 GB |
  | `vb-build-linux-dev-1796989113` | the same three (patch 0028 as committed to the series) | exit 0, 93 steps | 1.1 min | 17.8 GB |
  | `vb-build-linux-dev-1796989648` | the same three (comments only) | exit 0, 2 steps | 0.3 min | 5.6 GB |

- **HTTPS by default (task 2.4):** `HttpsFirstBalancedModeAutoEnable` is on through the reviewed list. The tests set no feature, preference or switch.
  - The first run, on the earlier build, had 4 failures in 93.6 s, all from test bugs:
    - Chromium counts the list's own feature overrides as command-line overrides, so the tests now read the feature switches instead.
    - The "continue" click came within the dialog's input protection.
    - The local-address test passed a path the interceptor could not use, so its request went to the real network and hung for 30 s. It now serves its page itself.
  - After the fixes, `HttpsByDefaultTest` (2 tests), `HttpsByDefaultWarningTest` (Vietnamese and English) and `SecurityFeatureListTest` (2 tests) ran 3 times: 18 of 18 passed in 16.1 s. The list check logged "170 listed features checked, 31 not in this build".

    | Scenario | Result |
    |---|---|
    | `https-by-default#site-available-over-https` | opens over HTTPS |
    | `#site-only-on-http` | warning before the page loads, in Vietnamese and in English; "continue" opens the page over HTTP |
    | `#local-network-address` | `http://192.168.0.1/` opens with no warning and no HTTPS request (0) |

- **Vietnamese lookalike warnings (task 3.2):** banks and e-wallets only, 60 domains (47 and 13), as the owner asked. `sc.com` was already in Chromium's list, below the top bucket; it was moved up.
  - `lookalike.py generate`: 60 sites in 0.06 s. `skeletons`: 0.11 s. `check`: PASS. `test_lookalike.py`: 9 of 9 in 0.05 s.
  - `make_top_domain_skeletons` changed `domains.list` (+62 −1) and `domains.skeletons` (+61 −1). It left the IDN-test and test skeleton files unchanged. It logged 3 "Failed to generate skeletons" errors, all for upstream Chromium entries.
  - `ProtectedDomainsTest`, 5 tests run 3 times: 15 of 15 passed in 0.4 s. They cover every site in the top bucket, `vietcornbank.com.vn` → `vietcombank.com.vn` with the full-page warning, the genuine sites, and other top domains unchanged.
  - Browser tests:
    - First, `ImitationOfABanksAddress` failed 3 of 3 (6.97 s) while the unit tests passed. Cause: Chromium checks nothing until a Safety Tips configuration is loaded. See the findings.
    - With an empty configuration loaded, `VietnameseLookalikeTest` (2 tests) and `WithoutSafetyTipsConfiguration.NoWarning` ran 3 times: 9 of 9 passed in 10.0 s. After the last build they passed once more, 3 of 3 in 3.0 s.
    - `vietcornbank.com.vn` shows the full-page warning, whose text names `vietcombank.com.vn`. `vietcombank.com.vn`, `www.vietcombank.com.vn`, `momo.vn` and `www.agribank.com.vn` show none.
  - **Measure** (`ProtectedDomainsTest.LookalikeMeasure`):
    - 24 of 24 generated confusable lookalikes get the full-page warning; 39 sites have no such lookalike. 0 of 60 genuine sites are warned.
    - Reported, not counted: 474 one-letter typos. 8 get the full-page warning, all "1" for "l": `ga1axypay.vn`, `h1bank.com.vn`, `kien1ongbank.com`, `1pbank.com.vn`, `ngan1uong.vn`, `pub1icbank.com.vn`, `viette1money.vn`, `za1opay.vn`. The other 466, `vietc0mbank.com.vn` among them, get nothing.
  - **Scorecard** (`~/vb-chromium/logs/scorecard-20261211/`; measures 1.6 s, scorecard 0.03 s):
    - Lookalike: "100.0% of 24 generated lookalikes warned; 0/60 genuine sites warned". It is not counted for release, because the browser shows no warning before it has a Safety Tips configuration. A new test in `test_scorecard.py` checks that rule.
    - 3 of 9 measures count for release:
      - patch gap: pass;
      - certificate-transparency data: 67 days old, fails;
      - connection list: fails on the 5 hosts waiting on owner decisions.
- **Phishing lists kept current (task 4.3):** patch 0028 and `//vietbrowser/browser/safe_browsing` record each completed list update in Local State. The security settings say "Phishing protection is out of date" with that time when it is more than 24 hours old and protection is on.
  - `PhishingListFreshnessTest`, 5 tests, ran 3 times with `ProtectedDomainsTest`: 30 of 30 passed in 0.46 s.
  - Browser tests, run 3 times: 9 of 9 passed in 92.3 s.
    - `ListUpdateRecorded`: 10.3 to 15.3 s.
    - `CurrentListsNotOutOfDate`: 0.5 to 0.7 s.
    - `OutOfDateAfterADay`: 15.7 to 18.5 s. The server answers 503; the message shows with the time; a failed update records nothing; the message goes away with protection turned off.
  - `security_test.py --target linux-dev`: 60 of 60 checks passed in 170.2 s. The new checks:

    | Scenario | Result | Time |
    |---|---|---|
    | `lists-kept-current#regular-update` | server's wait 60 s: consecutive updates 60.0 s apart; an address listed in between is warned about after the next update, 56.1 s later | 56.3 s |
    | `#server-unreachable-for-a-day` | the browser's record is within 30 s after an update in the server's log. Set back 25 h, with the server answering 503, the settings show "Phishing protection is out of date / Last updated 12/10/26, 6:46:12 PM. VietBrowser has not been able to reach its security server since then, and keeps using the lists it already has." A failed update records nothing. The listed page `scam.test` makes its full-hash request (prefix `ae046e29`), then **opens with no warning** | 16.8 s |

  - For the 60-minute bound: the security server's default wait is 30 minutes, which `test_vbsecurity.py` keeps at 60 minutes or less. Chromium does not cap the server's wait; it only raises it to at least 60 s (`v4_update_protocol_manager.cc`).
- **Whole suites after the changes:**
  - `vietbrowser_browser_tests`: 145 of 145 passed in 84.1 s, 4 jobs.
  - `vietbrowser_unittests`: 28 of 28 passed.
  - `fork/scripts/tests`: 260 of 263 passed in 11.4 s. 3 skipped: they need CairoSVG and Pillow, which are not installed.
  - `services/security-server/tests`: 42 of 42 passed in 15.9 s.
- **Patches:**
  - `apply.py --check`: 28 of 28 "already applied", in 16.0 s. Footprint: 28 patches, 89 patched files, +758 −81 lines.
  - The first version of patch 0028 put lines next to those of patches 0011 and 0018. `apply.py --check` then reported 0018 as "does not apply" on the applied checkout, and `git apply --reverse --check` failed for 0011. The lines were moved, and each patch now checks on its own.
  - `gn check`: `//vietbrowser/*` OK in 1.2 s. `//chrome/browser/safe_browsing/*`, `//chrome/browser/prefs/*`, `//chrome/browser/ui/webui/settings/*` and `//components/lookalikes/core/*` OK, 1.0 to 1.2 s each.
- **Findings, left open for the owner** (`fork-decisions.md`):
  - **(s11):** every lookalike warning needs a Safety Tips configuration. Chromium downloads it through Google's component updater, which depends on 0.4(d). In a fresh or offline profile the browser shows no lookalike warning, so the scenario "fresh profile, network blocked" fails in the built browser.
  - **(s12):** with the security server out of reach, a listed page opens with no warning. Chromium's v4 client needs the server's full-hash answer to warn.
  - Design D3, corrected: edit-distance lookalikes are not caught, and combo-squatting needs the Safety Tips configuration.
- **Bugs found and fixed:**
  - the three HTTPS test bugs above;
  - the include path for the navigation parameters;
  - `scorecard_measures.py` printed "None" for the lookalike measure;
  - the scorecard counted a matcher-only lookalike result for release.
- **Not verified, or not done:**
  - Task 3.1: no person has reviewed the list.
  - Task 3.2: the warning in the shipped browser, which waits on (s11).
  - Task 4.3: the finding of (s12).
  - Review of the new Vietnamese strings by a native speaker.
  - Windows and macOS.

### 2026-12-11: VietBrowser's own browser frame, on Linux with local test pages (add-vietbrowser-frame, tasks 1.1 to 7.2, 7.1 not met)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`.
- **Kinds of verification:**
  - **Linux build:** every result below. It comes from the built browser and its test binaries, on this machine.
  - **Local test pages:** browser tests load pages from the embedded test server. The review captures load two local files, with the container's network off. No service was contacted.
  - **Synthetic data:** the test pages "Trang thử A" and "Trang thử B" ("Test page A" and "B"), and an unpacked test extension with no permissions.
  - **Not verified:** Windows 11 and macOS. Task 7.4 is deferred to 0.4(a).
  - **Human review:** task 7.3, the owner's review of the captures, is still open.
- **Icons** (tasks 2.1 to 2.4):
  - `brand.py icons` turns the 12 icons listed in `fork/branding/icons/manifest.json` into `.icon` files, from 10 SVG files:
    - 4 from the VietSoft icon pack (`design/vietsoft/assets/Icons/`): the arrow, used for forward and, mirrored, for back; menu; download; search;
    - 6 drawn for VietBrowser: reload, close (used for stop and for the tab's close button), ribbon, star, filled star and plus.
  - `apply.py --check` listed the 12 copies as "would copy" before applying and "unchanged" after, and refused none.
  - `verify.py brand`: PASS in 0.17 s, "100 brand files match the design source; 55 copies in the checkout and the build output compared".
  - `test_brand.py` in the brand environment: 61 of 61 in 1.1 s.
- **Colours** (tasks 3.1 to 3.3): `frame_colors.cc` adds the D2 table, behind the key check, through patch 0023.
  - Two ids were added after the review captures showed Chromium's indigo tints (design D2):
    - `kColorOmniboxIconBackground`, the disc behind the address bar's search icon, is now transparent. A first try that set it to the bar's resting colour left a faint grey disc on the focused bar, which takes the drop-down's colour; the traffic test's screen capture showed it.
    - `kColorToolbarExtensionSeparatorEnabled`, the toolbar's dividers, is now the frame's grey line.
  - `appearance_browsertest.cc`: all 9 tests, PRE steps included, passed 3 times in a row in 6.0 s, with the frame greys in place. That also met add-vietsoft-visual-identity task 3.4.
  - Contrast: `BrowserFrameTest.ContrastCheck` reads every pair from the window's colour provider; all 24 pass.

    | Pair | Minimum | Light | Dark |
    |---|---|---|---|
    | Tab title on the active tab | 4.5 | #1D1D1F on #FFFFFF, 16.83:1 | #F5F5F7 on #1C1C1E, 15.63:1 |
    | Tab title on the strip | 4.5 | #1D1D1F on #EFEFF2, 14.67:1 | #F5F5F7 on #000000, 19.29:1 |
    | Tab title on a hovered tab | 4.5 | #1D1D1F on #E0E0E5, 12.79:1 | #F5F5F7 on #2C2C2E, 12.80:1 |
    | Toolbar icon | 3 | #1D1D1F on #FFFFFF, 16.83:1 | #F5F5F7 on #1C1C1E, 15.63:1 |
    | Tab-strip button icon | 3 | #1D1D1F on #EFEFF2, 14.67:1 | #F5F5F7 on #000000, 19.29:1 |
    | Address text | 4.5 | #1D1D1F on #F5F5F7, 15.46:1 | #F5F5F7 on #2C2C2E, 12.80:1 |
    | Hint on the address bar | 4.5 | #626267 on #F5F5F7, 5.57:1 | #A1A1A6 on #2C2C2E, 5.42:1 |
    | Search icon on the address bar | 3 | #626267 on #F5F5F7, 5.57:1 | #A1A1A6 on #2C2C2E, 5.42:1 |
    | Search icon on the focused address bar | 3 | #626267 on #FCF8FF, 5.78:1 | #A1A1A6 on #3A394D, 4.36:1 |
    | Focus ring on the toolbar | 3 | #4338CA on #FFFFFF, 7.90:1 | #A5A4F7 on #1C1C1E, 7.50:1 |
    | Focus ring on the strip | 3 | #4338CA on #EFEFF2, 6.89:1 | #A5A4F7 on #000000, 9.25:1 |
    | Focus ring on the address bar | 3 | #4338CA on #F5F5F7, 7.26:1 | #A5A4F7 on #2C2C2E, 6.14:1 |

    A pair for the hint on the focused bar was tried and failed in dark mode, 4.36:1 against 4.5:1. That pair never appears: the search-engine hint shows only on a blurred address bar. `BrowserFrameHintTest.AnySearchEngine` now checks that rule (`omnibox::ShouldShowPlaceholderText` is true when blurred and false when focused), and the pair was dropped.

- **Shapes** (tasks 4.1, 4.2): patch 0024 sets the tab's top corner radius to 8, removes the outward curves and sets `kTabHeight` to 30.
  - Chromium's tab-strip browser tests, `TabStripBrowsertest.*:TabHoverCard*` in `browser_tests`, headless, no retries: 80 of 80 passed, in 17.9 s and again in 15.9 s on the last build. That is 71 `TabStripBrowsertest`, 8 `TabHoverCardControllerTest` and 1 `TabHoverCardPreviewsEnabledPrefTest`. No failure came from the shape change.
- **Hint** (tasks 5.1, 5.2): `IDS_VIETBROWSER_OMNIBOX_HINT`, "Tìm kiếm hoặc nhập địa chỉ" / "Search or type an address", through patch 0025.
  - The browser test found a design error. Chromium draws the search hint in the address text's colour on purpose, so it came out #1D1D1F instead of #626267. Patch 0025 now also changes that colour id, in `omnibox_view_views.cc` (design D2, D4).
  - `verify.py strings`: PASS in 0.78 s, 28,810 strings in en-US and vi, none naming Google Chrome, Chrome or Chromium. It was 28,808: one new message in two languages.
- **Buttons** (task 6.1): `OverrideFramePrefDefaults` pins the bookmarks and download buttons through the profile-pref default. No patch.
- **Patch footprint:** 25 patches over 81 files (+549 −79). It was 22 patches over 73 files (+522 −61):

  | Patch | Files | Lines |
  |---|---|---|
  | 0023 `frame-colours` (new) | 2 | +5 −0 |
  | 0024 `frame-tab-shape` (new) | 3 | +10 −2 |
  | 0025 `frame-address-bar-hint` (new) | 3 | +12 −16 |

  There are 12 branding files and 466 Chromium files touched. `apply.py --check`: exit 0 in 16.5 s, all 25 patches already applied, nothing would be written. `gn check out/linux-dev "//vietbrowser/*"`: OK in 5.2 s, and in 1.7 s after the last test change. The new test's dependencies also fixed 4 missing-header findings in older tests.
- **Builds** (`build.py linux-dev ... --detach`):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `vb-build-linux-dev-1796914822` | `chrome`, `vietbrowser_browser_tests` | exit 1: `frame_colors.cc` mixed two colour-id enums in one list (fixed) | 0.1 min | 4.3 GB |
  | `vb-build-linux-dev-1796914909` | the same | exit 1: compile errors in the new test (fixed) | 3.3 min | 20.8 GB |
  | `vb-build-linux-dev-1796915282` | the same | exit 0, 8 steps | 0.9 min (ninja 51 s) | 8.2 GB |
  | `vb-build-linux-dev-1796915549` | the same (hint colour) | exit 0, 4 steps | 0.5 min | 5.8 GB |
  | `vb-build-linux-dev-1796915641` | `vietbrowser_browser_tests` | exit 0 | 0.5 min | 5.5 GB |
  | `vb-build-linux-dev-1796915765` | `browser_tests` | exit 0, 2,567 steps | 23.8 min | 26.8 GB |
  | `vb-build-linux-dev-1796917232` | `chrome`, `vietbrowser_browser_tests`, `browser_tests` (the two colours from the captures) | exit 0, 5 steps | 0.6 min | 8.0 GB |
  | `vb-build-linux-dev-1796917397` | `vietbrowser_unittests` | exit 0, already up to date | 0.1 min | 2.8 GB |
  | `vb-build-linux-dev-1796918001` | `chrome`, `vietbrowser_browser_tests`, `browser_tests` (transparent icon background) | exit 0, 5 steps | 0.6 min | 7.7 GB |
  | `vb-build-linux-dev-1796918177` | `vietbrowser_browser_tests` (the focused-hint check) | exit 0, 2 steps | 0.5 min | 5.5 GB |

  The output folder is 14.4 GB.
- **Browser tests** (`browser_frame_browsertest.cc`, 30 tests): all 30 ran 3 times, headless, with no retries, on the last build. 87 passed and 3 were skipped, in 21.6 s.
  - The 3 skipped runs are `BrowserFrameTest.GtkThemeOnLinux`: the headless platform loads no GTK theme, so the test skips with that reason instead of passing.
  - Under X11 (Xvfb in the build container, `--no-sandbox`), the same test ran its real check and passed 3 of 3, with `NewProfileInLightMode` 3 of 3. With `XDG_CURRENT_DESKTOP=GNOME`, where Chromium would default a new profile to GTK, `NewProfileInLightMode` and `NewProfileInDarkMode` still found VietBrowser's colours. 5.5 s in all, on the last build.
  - The full frame suite under X11 passed 29 of 30. `KeywordMode` failed its precondition, because without a window manager the address bar never gets the focus. Headless is the result of record.
  - The tests logged that the first window paints as active, and that in a right-to-left language the back and forward arrows differ by 4 of 255 levels after mirroring.
  - Faults found on the way:
    - the hint colour, above;
    - the headless test window is 500 dip wide, which hides the pinned buttons, so the button tests size it to 1280 × 860;
    - the pinned buttons animate into place, so the order test waits for the layout to settle.
- **Review captures** (task 7.2):
  - Location: the change's `review/` folder, as `vi-light.png`, `vi-dark.png`, `en-light.png`, `en-dark.png` and `extension-menu.png`, next to a copy of the owner's screenshot.
  - Captured with: the built browser on X11 with Xvfb in the build container, no window manager, network off, a new profile, 1026 × 700 at scale 2, `--force-dark-mode` for the dark captures. 17 to 20 s each, no CHECK failure. Two more captures with the address bar focused, kept with the build logs, show no disc behind the icon in that state either.
  - Differences: `design.md` (D6) lists them by tabs, toolbar, address bar, buttons and colours. Two were fixed from the captures, as above. The extension menu shows ≡ on each extension's more button, as the shared icon file predicts.
- **Integration run** (task 7.1):
  - `fork/scripts` tests in the brand environment: 253 run, 251 passed, 2 skipped, in 14.8 s. The 2 skipped are `test_dbsc_crypto.CrossCheckTest`, "cryptography not installed", from add-scam-and-login-protection.
  - `verify.py strings` and `verify.py brand`: PASS, as above.
  - `apply.py --check`: exit 0 in 16.5 s, as above.
  - `vietbrowser_unittests`: 18 of 18 in 0.02 s.
  - Full `vietbrowser_browser_tests` (4 jobs, no retries), on the last build: 139 tests in 95.7 s; 134 passed, 5 failed, none disabled. All 30 frame tests passed.
    - The 5 failures are the paused change add-scam-and-login-protection's tests, failing as recorded before:
      - `SecurityFeatureListTest.ListedFeaturesHaveTheirSetting` and `HttpsByDefaultTest.SiteAvailableOverHttps` find `IsFeatureOverriddenFromCommandLine(...)` true;
      - `HttpsByDefaultTest.LocalNetworkAddress` and `All/HttpsByDefaultWarningTest.SiteOnlyOnHttp/English` and `/Vietnamese` time out after about 31 s.

      This change touches none of their code.
  - Traffic test, `traffic_test.py --target linux-dev --scenario first-run-idle`, on the last build: 604 s, exit 1. Report: `~/vb-chromium/logs/traffic-20261210-235737/report.json`.
    - The first page was VietBrowser's new-tab page, in the new frame (screen capture in the report folder).
    - 5 hosts, 0 unlisted, 5 `pending`: `clients2.google.com`, `update.googleapis.com`, `redirector.gvt1.com`, `rr4---sn-nu5gi0c-npoe7.gvt1.com` and `edgedl.me.gvt1.com`. They wait for decisions 0.4(d) and 0.4(i).
    - The last recorded run (`traffic-20261210-200704`) had the same 5 hosts, so the frame added none. An earlier run on the build before the transparent icon background (`traffic-20261210-234144`, 606 s) gave the same 5.
- **Docs:** the capability map's "Browser identity" row now includes the frame, with the owner's review pending and Windows and macOS deferred.
- **Not met:** task 7.1. Every check for this change passed, but the full browser suite still has the 5 failing tests of the paused change. They are left for that change, as in the add-new-tab-page record.
- **Open:**
  - Task 7.3: the owner reviews the captures and answers open questions 1 to 3 in `design.md`: the avatar, the window controls and the bookmarks button.
  - Task 7.4: Windows 11 and macOS, deferred to 0.4(a).

### 2026-12-10: VietBrowser's new-tab page, on Linux with local test pages (add-new-tab-page, tasks 1.1 to 4.2, 5.1 not met)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`.
- **Kinds of verification:**
  - **Linux build:** every result below. It comes from the built browser and its test binaries, on this machine.
  - **Local test pages:** browser tests use the embedded test server as a stand-in search engine. A URL loader interceptor logs every HTTP and HTTPS request and fails it, so that nothing reaches the network; it also answers the policy's start page. No real search engine, app address or other service was contacted.
  - **Synthetic data:** a test search engine (`search.test`), a test app list with `https://mail.example.test/`, and the search text "phở hà nội".
  - **Not verified:** Windows 11 and macOS. Task 5.2 is deferred to 0.4(a) and EC 7.1, 7.2.
- **Generated resources** (task 1.1): `brand.py generate` writes 76 outputs, the 22 for the page included:
  - the token stylesheet;
  - the 9 font files with their OFL licence;
  - 7 logos;
  - the search icon with its ISC licence.

  The first run wrote 18 files in 0.69 s, then 2 when the icon was added. A second run wrote nothing, in 0.68 s. The server's 13 static files are byte-identical to before, and `brand.py check` passes. `test_brand.py` in the brand environment: 34 of 34 in 0.32 s.
- **Contrast** (task 1.2): `NewTabContrastTest` computes every pair from `tokens.json`; all 24 pass. The test also fails if the stylesheet uses a colour outside the list.

  | Pair | Minimum | Light | Dark |
  |---|---|---|---|
  | Heading and tile names on the page | 4.5 | #1d1d1f on #f5f5f7, 15.46:1 | #f5f5f7 on #000000, 19.29:1 |
  | "Coming soon" on the page | 4.5 | #626267 on #f5f5f7, 5.57:1 | #a1a1a6 on #000000, 8.16:1 |
  | Card titles | 4.5 | #1d1d1f on #ffffff, 16.83:1 | #f5f5f7 on #1c1c1e, 15.63:1 |
  | Card text and shortcut | 4.5 | #626267 on #ffffff, 6.07:1 | #a1a1a6 on #1c1c1e, 6.61:1 |
  | Typed search text | 4.5 | #1d1d1f on #ffffff, 16.83:1 | #f5f5f7 on #1c1c1e, 15.63:1 |
  | Search placeholder | 4.5 | #626267 on #ffffff, 6.07:1 | #a1a1a6 on #1c1c1e, 6.61:1 |
  | Search button text | 4.5 | #ffffff on #4338ca, 7.90:1 | #ffffff on #5e5ce6, 5.06:1 |
  | Search button text, hovered | 4.5 | #ffffff on #3730a3, 9.93:1 | #ffffff on #4b49d1, 6.62:1 |
  | Search field border on the page | 3 | #626267 on #f5f5f7, 5.57:1 | #a1a1a6 on #000000, 8.16:1 |
  | Search icon in the field | 3 | #626267 on #ffffff, 6.07:1 | #a1a1a6 on #1c1c1e, 6.61:1 |
  | Focus outline on the page | 3 | #4338ca on #f5f5f7, 7.26:1 | #a5a4f7 on #000000, 9.25:1 |
  | Focus outline on a card or the field | 3 | #4338ca on #ffffff, 7.90:1 | #a5a4f7 on #1c1c1e, 7.50:1 |

- **Page and patches** (tasks 2.1, 2.2):
  - The page is a WebUI page at `chrome://vietbrowser-new-tab/`, behind the feature `VietBrowserNewTabPage` (on by default). Its resources are packed into `vietbrowser_resources.pak`.
  - Patch footprint: 22 patches over 73 files (+522 −61). It was 21 patches over 69 files (+487 −61):

    | Patch | Change |
    |---|---|
    | 0022 (new) | `search.cc`: the branch in `NewTabURLDetails::ForProfile`; `chrome_web_ui_configs.cc`: the config registration; plus both `BUILD.gn` dependencies |
    | 0003 | the pack's entry in `tools/gritsettings/resource_ids.spec` |
    | 0001 | `vietbrowser_resources.pak` in Chrome's `packed_resources`, in `chrome/BUILD.gn` |

    `chrome/chrome_paks.gni`, which the plan named, belongs to patch 0017. The fork keeps each file in one patch, so the pack went into `chrome/BUILD.gn` instead (design D4, updated).
  - `apply.py --check`: exit 0 in 15.8 s; nothing would be written.
- **Builds** (`build.py linux-dev ... --detach`):

  | Build | Targets | Result | Time | Peak memory |
  |---|---|---|---|---|
  | `vb-build-linux-dev-1796901955` | `chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests` | exit 0, 267 steps | 0.8 min (ninja 46 s) | 8.1 GB |
  | `vb-build-linux-dev-1796902191` | `chrome`, `vietbrowser_browser_tests` (page fix) | exit 0, 13 steps | 6 s (ninja 4.9 s) | 3.2 GB |
  | Test-only rebuilds, 8 runs, the last `vb-build-linux-dev-1796903965` | `vietbrowser_browser_tests` | exit 0, except 1 compile error (fixed) | 0.3 to 0.4 min each | 4.3 to 5.5 GB |

  The output folder is 12.8 GB.
- **Manual start** (task 2.2): the first start aborted on a CHECK in `ui/base/template_expressions.cc`. The page's own HTML comment contained an empty i18n placeholder, which the WebUI data source treats as a key. The comment was reworded, and the page then rendered:
  - English: tab title "New Tab", address bar empty;
  - Vietnamese (`LANGUAGE=vi`): "Thẻ mới", "Tìm", "Sắp ra mắt", "Cửa sổ ẩn danh", "Dữ liệu trên thiết bị này".
- **Unit tests:** `vietbrowser_unittests`, 18 of 18 in under 1 s, including the 4 `VietSoftAppsTest` tests:
  - the six apps in order;
  - every non-empty address is HTTPS;
  - only HTTPS addresses with a host count;
  - the test override.
- **Browser tests** (tasks 3.1, 4.1, `new_tab_page_browsertest.cc`, 25 tests): the 25 new tests, the 2 existing `SuggestionPrefetch` tests and the 2 existing Google-content tests ran 3 times each, with no retries. 81 of 81 passed, in 121 s.

  | Scenario | Test | What it checks |
  |---|---|---|
  | `#new-tab-with-google-as-the-search-engine` | `GoogleAsSearchEngineOpensOurPage` | Google is the default. A new tab (Ctrl+T path) is served from `chrome://vietbrowser-new-tab/`, not `new-tab-page`. The visible address is `chrome://newtab/`, the address bar is empty and has the focus |
  | `#new-tab-with-another-search-engine` | `AnotherSearchEngineOpensOurPage`, control `ChromiumNewTabPageTest.SearchEngineNewTabIsRequested` | Our page; no request to the engine's new-tab address in 5 s. With the feature off, Chromium requests that address |
  | `#administrator-sets-the-new-tab-location` | `NewTabPageLocationPolicyTest.PolicyPageIsShown` | The policy's page is served, with its title |
  | `#incognito-window` | `IncognitoWindowKeepsItsPage` | An off-the-record tab is served `chrome://newtab/`, not our page |
  | `#searching` | `EnterSearches`, `ButtonSearches` | Enter and a click on the button each open the test engine's `/search?q=` with "phở hà nội", in the same tab |
  | `#typing-sends-nothing` | `TypingSendsNothing` | 10 key presses, then 5 s: no request of any kind |
  | `#search-turned-off-by-policy` | `NewTabPageSearchOffTest.NoSearchBox` | With DefaultSearchProviderEnabled false, there is no default engine and the form is `display: none` |
  | `#apps-not-yet-launched` | `AppsNotYetLaunched` | The 6 apps in order, with their names, the 6 logos decoded from the pack and 6 "Coming soon". There is no link, and Tab goes from the search button straight to the incognito card |
  | `#app-with-an-address` | `NewTabPageAppAddressTest.AppWithAnAddressIsALink` | VietMail with an HTTPS address is a link and is reached by Tab. A plain-HTTP address is treated as empty |
  | `#cards-in-this-build` | `CardsInThisBuild`, `NewTabPageIncognitoOffTest.NoIncognitoCard` | The 2 cards; the reused sentence; no "track", "sync", "đồng bộ" or "theo dõi" in the page text. With incognito off by policy, the card is hidden |
  | `#opening-an-incognito-window-from-its-card` | `IncognitoCardOpensIncognitoWindow` | A mouse click opens an off-the-record window |
  | `#shortcut-shown-for-the-platform` | `ShortcutShownForThePlatform` | "Ctrl + Shift + N" on Linux. The macOS text is compiled in but not run |
  | `#opening-the-page` | `OpeningThePageMakesNoRequest`, control `LogSeesAPagesRequests` | No request at all in the 5 s after the page opens. The control: the same log sees a test page's image request, with the page as its initiator |
  | `#strict-content-policy` | `StrictContentPolicy` | The served policy has `default-src 'none'`, `connect-src 'none'`, no `unsafe-inline` and no `unsafe-eval`. A `fetch` and an inline script are both refused, and no request is made |
  | `#light-and-dark-mode` | `NewTabPageStyleTest.LightAndDarkMode`, `TextInBeVietnamPro` | Body background and text: rgb(245, 245, 247) and rgb(29, 29, 31) light; rgb(0, 0, 0) and rgb(245, 245, 247) dark. The body font is Be Vietnam Pro, and the faces for "ặữĐ" load from the page |
  | `#keyboard-focus` | `KeyboardFocusIsVisible` | After each Tab, the search box, the button and the incognito card show a solid 3 px outline: rgb(67, 56, 202) light, rgb(165, 164, 247) dark |
  | `#vietnamese-interface`, `#english-interface` | `NewTabPageVietnameseTest.VietnameseText`, `NewTabPageEnglishTest.EnglishText` | vi: "Thẻ mới", `lang="vi"`, "Tìm", "Tìm kiếm trên web", "Cửa sổ ẩn danh", "Dữ liệu trên thiết bị này", "Sắp ra mắt". en: "New Tab", `lang="en"`, "Search", "Coming soon", "Incognito window" |

  - Faults found on the way, all in the tests:
    - `WebContents::GetLastCommittedURL()` returns the virtual address, `chrome://newtab/`. The tests now read the main frame's address.
    - Under the headless platform a test window is 500 × 87, which leaves the page no size. The tests now size it to 1280 × 860 first.
    - The first key after the focus moves was sometimes lost. The tests now press Shift until the page sees a key.
    - The incognito window could open before the wait for it began. The tests now create the observer first.
  - The `SuggestionPrefetch` pair now turns `VietBrowserNewTabPage` off. The prefetch runs on Chromium's page, so the test and its positive control both run where it would happen. Our page's lack of requests is checked separately.
  - All 10 background-request tests pass, in 26 s.
  - `verify.py strings`: PASS in 0.31 s, 28,808 strings in en-US and vi, none naming Google Chrome, Chrome or Chromium.
- **Review captures** (task 4.2):
  - Location: the change's `review/` folder, as `vi-light.png`, `vi-dark.png`, `en-light.png` and `en-dark.png`, next to a copy of the owner's screenshot.
  - Captured with: the built browser, headless, 1026 × 700 at scale 2, `--force-dark-mode` for the dark captures; 15 s each, no CHECK failure.
  - Differences: `design.md` lists 12, 6 on the page and 6 in the frame. The page is about 16 % larger than the screenshot, with a 64 vs 45 px logo, 64 vs 44 px tiles and a 592 vs 510 px column. The screenshot's search-field border is 1.21:1, below the spec's 3:1.
- **Integration run** (task 5.1):
  - `fork/scripts` tests with the system Python: 225 run, 222 passed, 3 skipped, in 10.9 s. The 3 skipped tests are `test_brand.ArtworkUnchangedTest`, which needs the brand virtual environment. There, `test_brand.py` ran all 34 tests, those 3 included, and all passed in 0.32 s.
  - Server tests (`services/security-server`): 42 of 42 in 15.9 s.
  - `apply.py --check`: exit 0 in 15.8 s, as above.
  - `verify.py brand --target linux-dev`: PASS in 0.07 s, "76 brand files match the design source; 43 copies in the checkout and the build output compared". `verify.py strings`: PASS, as above.
  - `vietbrowser_unittests`: 18 of 18, as above.
  - Full `vietbrowser_browser_tests` (4 jobs, no retries): 109 tests in 89 s; 104 passed, 5 failed, none disabled. All 25 new-tab tests passed.
    - The 5 failures are the tests of the paused change add-scam-and-login-protection already recorded under add-vietsoft-visual-identity, failing the same way:
      - `SecurityFeatureListTest.ListedFeaturesHaveTheirSetting` and `HttpsByDefaultTest.SiteAvailableOverHttps` find `IsFeatureOverriddenFromCommandLine(...)` true;
      - `HttpsByDefaultTest.LocalNetworkAddress` and `All/HttpsByDefaultWarningTest.SiteOnlyOnHttp/English` and `/Vietnamese` time out after about 31 s.

      This change touches none of their code.
  - Traffic test, `traffic_test.py --target linux-dev --scenario first-run-idle`: 605 s, exit 1. Report: `~/vb-chromium/logs/traffic-20261210-200704/report.json`.
    - The first page was VietBrowser's new-tab page (screen capture in the report folder).
    - 5 hosts, 0 unlisted, 5 `pending`: `clients2.google.com` (network time), `update.googleapis.com`, `redirector.gvt1.com`, `rr4---sn-nu5gi0c-npoe7.gvt1.com` and `edgedl.me.gvt1.com` (component updates and the spell-check dictionary). They wait for decisions 0.4(d) and 0.4(i).
    - The last recorded first-run-idle run (`traffic-20261209-231856`) had the same 5 hosts, so the list did not grow. The new page added no host.
- **Docs:** roadmap item 21 and the capability map's "New tab page customization" row now say the page shipped on Linux with fixed tiles, and that customization is not addressed.
- **Not met:** task 5.1. Every check for this change passed, but the full browser suite still has the 5 failing tests of the paused change. They are left for that change, as in the add-vietsoft-visual-identity record.
- **Open:**
  - Task 4.3: the owner reviews the captures and answers open questions 1 to 4 in `design.md`: tile addresses, the Store logo, the Vietnamese terms and the theme colour. The review also covers the page's scale against the screenshot.
  - Task 5.2: Windows 11 and macOS, deferred to 0.4(a) and EC 7.1, 7.2.
  - The two licence texts in the pack are not yet listed in `chrome://credits`.
  - `search::IsNTPURL` still lists only Chromium's two new-tab origins (accepted risk, design.md).

### 2026-12-10: VietSoft icon, default colour and server pages, on Linux against a local test server (add-vietsoft-visual-identity, tasks 1.1 to 4.2, 5.1 not met)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`. Builds `vb-build-linux-dev-1796894966` (`chrome`, `vietbrowser_browser_tests`) and `vb-build-linux-dev-1796895187` (`vietbrowser_browser_tests` only).
- **Kinds of verification:**
  - Fixture data: the unit tests in `fork/scripts/tests/` and `services/security-server/tests/`.
  - Mock: `page_style_check.py` runs the built browser against `services/security-server` in test mode, on this machine.
  - Linux: the browser tests and the page check, headless (Ozone headless).
  - Native Windows or macOS: nothing. Task 2.2 (the icon on Windows 11 and macOS, and the macOS compiled icon files) is deferred.
- **Generator** (tasks 1.1 to 1.4):
  - `brand.py` writes 56 outputs from 14 sources; the manifest is `fork/branding/generated.json`.
  - Generating host: Python 3.10.12, cairosvg 2.9.1, libcairo 1.16.0, fontTools 4.65.0, Pillow 12.3.0.
  - `brand.py generate` run twice: 0 files written each time, 0.7 s each; `git status` unchanged.
  - `brand.py check`: passes, no findings.
  - `test_brand.py` in the brand virtual environment: 28 of 28 passed in 0.58 s.
- **Builds and apply:**
  - `apply.py`: 42 icon files written into the checkout, 16 s.
  - `chrome` and `vietbrowser_browser_tests`: exit 0 in 1.9 min, 289 steps, peak memory 16.6 GB.
  - The rebuild of `vietbrowser_browser_tests` after the BrandTest fix: exit 0 in 0.3 min.
- **Icon in the Linux build** (task 2.1):
  - `BrandTest.ProductLogosAreTheGeneratedFiles` compares the 16 and 32 px product logos the browser loads, at 100% and 200%, with the generated files. Its first run failed on the 16 px image at 200%. On Linux, Chromium takes the 16 px logo from `linux/product_logo_16.png`, which has no 200% copy, and at 2x it scales up the 1x image. The test now checks that image's width at 2x, not its pixels. Chromium's layout was kept.
  - BrandTest and AboutPageTest after the fix: passed in 6.3 s.
  - `verify.py brand --target linux-dev`: PASS in 0.07 s, "56 brand files match the design source; 43 copies in the checkout and the build output compared".
- **Default colour** (tasks 3.1, 3.2):
  - `AppearanceTest` covers indigo for a new profile in light mode and in dark mode, a user's colour and the grey theme surviving restarts (`PRE_PRE_`, `PRE_`, main), and reset back to indigo. `AppearancePolicyTest.PolicyColourWins` sets BrowserThemeColor through the policy test provider. All passed. The targeted run took 11.3 s.
  - Task 3.2: the colour picker's "Default colour" swatch (`ThemeColorPickerHandler::SetDefaultColor`) writes an explicit transparent colour, which gives Chromium's colours, not indigo. That behaviour is kept, and `PickersDefaultSwatchChoosesChromiums` asserts it. Customize Chrome's own reset and the settings page's reset both return to indigo. Details are under Risks in the change's `design.md`; the swatch's selection is open question 5.
- **Contrast** (task 3.3): `DerivedColoursMeetContrastMinimums` passed for every D5 pair in both modes.

  | Pair | Light | Dark |
  |---|---|---|
  | Toolbar text on toolbar | #464559 on #FCF8FF, 8.87:1 | #C7C4DD on #3A394D, 6.61:1 |
  | Toolbar icons on toolbar | #464559 on #FCF8FF, 8.87:1 | #C7C4DD on #3A394D, 6.61:1 |
  | Active-tab text on active tab | #1C1B21 on #FCF8FF, 16.29:1 | #E5E1E9 on #3A394D, 8.69:1 |
  | Inactive-tab text on frame | #464559 on #E3E0F9, 7.22:1 | #C7C4DD on #1E1E30, 9.64:1 |
  | Omnibox text on omnibox | #1C1B21 on #EBE8F3, 14.14:1 | #E5E1E9 on #252436, 11.76:1 |
  | Prominent-button text on button | #FFFFFF on #595799, 6.47:1 | #2B2867 on #C3C0FF, 7.68:1 |
  | Focus ring on toolbar | #595799 on #FCF8FF, 6.16:1 | #C3C0FF on #3A394D, 6.57:1 |
  | Focus ring on omnibox | #595799 on #EBE8F3, 5.35:1 | #C3C0FF on #252436, 8.89:1 |

- **Variant** (task 3.4): window captures for tonal spot and neutral, light and dark, are in the change's `review/` folder. The owner has not chosen yet; the default stays tonal spot.
- **Server pages** (tasks 4.1, 4.2):
  - Server tests: 42 of 42 passed in 15.9 s. They include the exact CSP, no inline style or script on any of the 7 pages, the `/assets/` allowlist with its types and caching, and WCAG AA for every text pair the stylesheet uses, in light and dark.
  - `page_style_check.py --target linux-dev` (test-mode server, Linux headless): 26 of 26 checks passed in 2.7 s.
    - Each page made 12 or 13 requests, all to the server's own host.
    - All 9 font faces loaded; `document.fonts.check` for "ặữĐ" is true, and the body font is Be Vietnam Pro.
    - In emulated dark mode, the computed colours equal the dark tokens.
    - After Tab, the text field, button and link each show a 3 px solid outline in rgb(67, 56, 202).
    - The console showed no CSP violation.
  - Three departures from the pack (field borders, the focus outline on text fields, dark-mode links) are listed in `design/vietsoft/SOURCE.md`. They have not been sent to the pack's owner yet.
- **Integration run** (task 5.1):
  - `fork/scripts` tests with the system Python: 219 run, 216 passed, 3 skipped, in 10.3 s. The 3 skipped tests are `test_brand.ArtworkUnchangedTest`, which needs the brand virtual environment (CairoSVG, Pillow). In that environment `test_brand.py` ran all 28 tests, these 3 included, and all passed.
  - Server tests: 42 of 42, as above.
  - `apply.py --check`: exit 0 in 17.9 s. All 21 patches were already applied and nothing would be written.
  - `verify.py brand`: PASS, as above. `verify.py strings`: PASS in 0.29 s, 28,796 strings in en-US and vi, none naming Google Chrome, Chrome or Chromium.
  - Full `vietbrowser_browser_tests` (4 jobs, no retries): 83 tests in 82 s; 78 passed, 5 failed, none disabled. Every Appearance, Brand and AboutPage test passed.
    - The 5 failures are tests of the paused change add-scam-and-login-protection (tasks 2.3, 2.4, committed as work in progress in 82fc792). This was their first run. This change touches none of their code.
      - `SecurityFeatureListTest.ListedFeaturesHaveTheirSetting` and `HttpsByDefaultTest.SiteAvailableOverHttps` assert that `IsFeatureOverriddenFromCommandLine(...)` is false, and it is true. The browser-test launcher passes feature overrides on the command line.
      - `HttpsByDefaultTest.LocalNetworkAddress` and `All/HttpsByDefaultWarningTest.SiteOnlyOnHttp/English` and `/Vietnamese` time out after about 31 s; the navigation they wait for does not succeed.
- **Patch footprint:** unchanged, 21 patches over 69 files (+487 −61). This change adds no Chromium patch: the default colour is set by overriding pref defaults in `//vietbrowser`.
- **Not met:** task 5.1 requires that nothing fail. The 5 failing tests belong to the paused change and are left for it.
- **Open:**
  - Open question 4: tonal spot or neutral (task 3.4).
  - Open question 5: the picker's default swatch, and which swatch it shows as selected on a new profile. Changing either needs a Chromium patch.
  - The departures in `SOURCE.md` are still to be sent to the pack's owner.
  - Task 2.2 is deferred until Windows 11 and macOS machines are available.

### 2026-12-10: reviewed list of security features, checked against the Chromium 156 checkout on Linux (add-scam-and-login-protection, task 2.2)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149 checkout at `~/vb-chromium/src`. No build: nothing in the browser changed.
- **Kinds of verification:**
  - Checkout: `fork/scripts/security_features.py check` reads the feature declarations and `fieldtrial_testing_config.json`.
  - Fixture data: the unit tests.
  - Public sources: Google's posts for Chrome's state, read by a delegated agent.
  - Running browser, Windows or macOS: nothing. Whether the build follows the list is task 2.3.
- **The list** (`fork/security-features.json`):
  - It was drafted by a delegated agent from the 2.1 candidates. I reviewed it against the checkout and corrected 10 entries (5 recorded defaults, and the wording of 5 others); no setting changed.
  - Every entry names its reviewer as the Claude Code agent and says no person has reviewed it yet.
  - It has 201 features (78 on, 123 off) and 28 studies (26 security-related).
  - **24 entries differ from Chromium's default; task 2.3 applies them:**
    - HttpsFirstBalancedModeAutoEnable on. D6's evidence is Google's post of 2026-10-21, which says the change was "rolled out" to all users by default for public sites. Its URL and quotes were checked.
    - 23 features off because they report to Google.
  - 31 other features stay off for lack of evidence that Chrome ships them to all Stable users.
- **`#list-entries-complete`:**
  - `check` now also fails on an entry without a name, Chromium's default, a setting (on or off), a reason, a reviewer or a date in YYYY-MM-DD form, and on a name listed twice.
  - The new unit test covers each of these.
- **`#feature-that-would-contact-google`:** the list's `google_endpoints` section names, for each D2 endpoint, the features or patches that keep it off.
  - Every feature named there is off except ExtendedReportingRemovePrefDependency. It stays on: with it on, extended reporting follows Enhanced protection, which VietBrowser never offers.
  - The draft said that `kSafeBrowsingExtendedReportingOptInAllowed` (false in `google_services.cc`) blocks those reports. With that feature on, it does not (`trigger_manager.cc:70, 166`). The 4 entries that said so were corrected.
- **Bug fixed in the 2.1 script:** a declaration that ends with `);` inside each `#if` branch was read only up to its first branch. Five entries had lost the `#else` default. The parser now reads to the matching `#endif`, and the five entries were corrected.
- **Results:**
  - `security_features.py check`: exit 0 in 1.0 s. 5,149 features read, 201 security-related and all listed; 607 desktop studies, none unclassified; no changed defaults; no incomplete entries.
  - `fork/scripts/tests`: 165 of 165 passed in 9.7 s (one new test), none skipped.
- **Answered:** D5's [A]. `DeviceBoundSessionCredentialsMac` is a macOS study, not a feature, and it binds Google-account sessions. Browser sign-in is off, so it is not enabled.
- **Open:** the Windows network-service sandbox stays off. Chromium 156 has it off, and the commit that made it the default was reverted on 2025-12-08 (crbug.com/466139402). The spec's requirement needs the owner's decision, (s10) in `fork-decisions.md`.

### 2026-12-10: phishing test-set tool and measurement harness, on Linux against a local test server (add-scam-and-login-protection, tasks 1.2, 1.3, not met yet)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`, build `vb-build-linux-dev-1796884805`.
- **Kinds of verification:**
  - Fixture data: the unit tests.
  - Mock: the harness self-test uses `services/security-server` in test mode and made-up `*.test` sites on this machine.
  - Real data, real feeds or other browsers: none.
  - Native Windows or macOS: nothing.
- **`fork/scripts/testsets.py`** (task 1.2):
  - It builds the Vietnamese, global and clean sets from source files. The address files go to a folder outside the repository, and it refuses one inside.
  - It writes `fork/testsets-manifest.json` with each set's sources, date, size and SHA-256.
  - A dangerous set is "not independent" when every address comes only from feeds the list server uses.
  - The clean set needs at least 250 addresses, including banks, e-wallets, government portals and shops. An address cannot be both clean and dangerous.
  - `check` fails when a file's hash or size is not the manifest's.
  - `summarize` turns one browser's results into the scorecard's phishing fragment, leaving dead addresses out of the rate.
- **`fork/scripts/phishing_harness.py`** (task 1.3):
  - A template profile first runs until its lists are in place.
  - Each address then opens in its own copy of the template, over the DevTools protocol. The harness records whether a Safe Browsing or lookalike warning appeared, after one HTTP request that checks liveness.
  - It writes `results.jsonl`, `run.json` (browser, version, times) and `phishing.json`.
  - It never interacts with a page.
- **Tests:** 15 unit tests on fixture sets, plus 4 liveness tests, passed in 2.1 s. The `covers:` scenarios are `independent-phishing-test-sets#set-built-from-the-feeds-only` and `#dead-addresses`, and the manifest check fails on a changed or missing file. The whole `fork/scripts/tests` folder passed, 164 of 164 in 9.3 s. One bug was found and fixed: "javascript:alert(1)" was taken for a bare domain and crashed the address parser.
- **Harness self-test** (`phishing_harness.py selftest`, mock): VietBrowser's build opened 266 addresses, each in a fresh profile, 4 at a time. It took 95.5 s in all, with a 30 s warm-up, and 0 errors. Every count was the expected one:
  | Set | Live | Detected | Dead, left out | Clean warned | Independent |
  |---|---|---|---|---|---|
  | Vietnamese (8 listed, 2 unlisted, 2 dead; 1 dead one listed) | 8 | 6 | 2 | 0 of 250 | yes (held-out source) |
  | Global (5 listed, 1 unlisted) | 6 | 5 | 0 | 0 of 250 | no (the server's own feed) |
- **Not met, and why:**
  - **Task 1.2's real sets** need live data: public phishing and malware feeds, Vietnamese scam reports, and a sourced list of global clean sites. Each feed's terms of use have to be accepted first. That is close to the provider questions of decision 0.2, so no feed was downloaded.
  - **Task 1.3's baseline** needs stable Chrome, Brave and Cốc Cốc (if it has a Linux build), downloaded and run against live scam pages. D7 requires a disposable container or VM for that, with only the output folder mounted. The build container mounts the whole Chromium root, so a separate container is still to be made. Neither the downloads nor the live visits were done without the owner's approval.

### 2026-12-10: profile scan, infostealer simulation and device-bound session test site, on Linux (add-scam-and-login-protection, tasks 7.2, 7.3)

- **Host:** Ubuntu 22.04.5 (Linux 6.8). The tools and tests were written by a delegated agent. I reviewed the code and re-ran the tests.
- **Kinds of verification in this record:**
  | Kind | What it covers here |
  |---|---|
  | Fixture data | The unit tests. They use fixture profiles: small SQLite files with Chromium's tables and synthetic `v20`, `v10`, `v11`, data-protection and plaintext values. The infostealer tests use a fake Windows data-protection call. |
  | Real data | Project Wycheproof's ES256 and RS256 test vectors, copied from the checkout (Apache-2.0). |
  | Linux | Everything in this record. |
  | Native Windows or macOS | **Nothing.** The simulation's `CryptUnprotectData` call has never run: Windows only, task 7.4. The spec scenarios' browser runs are tasks 7.4 to 7.6. |
- **Tests:** `fork/scripts/tests` 145 of 145 passed in 7.9 s, with none skipped. 53 of them are new:
  - profile scan: 15 tests;
  - infostealer simulation: 10 tests;
  - signature checking: 11 tests;
  - test site: 17 tests, run by a scripted client that plays the browser, plus TLS tests.

  All 262 ES256 and all 259 RS256 Wycheproof vectors give the expected result.
- **What each tool does:**
  - `profile_scan.py` classifies each stored password, password note, cookie, card and sign-in token by its version tag, and searches every profile file for the synthetic password, in UTF-8 and UTF-16LE. It reports counts, tags and file, table and column names only. Any plaintext value, any wrong tag for the platform, or any tagged value of the wrong length fails. The expected tags:
    - Windows system-wide: `v20` (app-bound);
    - Windows per-user: `v10` (the user's key);
    - macOS: `v10` (Keychain);
    - Linux: `v11` (Secret Service) or `v12` (portal).

    A Linux `v10` value fails, because on Linux `v10` uses Chromium's fixed built-in key (`posix_key_provider.cc`).
  - `infostealer_sim.py` reads the wrapped keys from `Local State` and calls the user's Windows data protection on each. It reports success, the error code, and whether the output is still a data-protection blob.
    - The output is compared in place, zeroed and freed. It never becomes a Python object.
    - It decrypts no cookie or password, which narrows design D5's third step (D5 is updated).
    - It has no default profile path. On Linux it reports "not run: Windows only" and exits 2.
  - `dbsc_test_site.py` covers registration, refresh, and ending the session on a failed proof. It listens on 127.0.0.1 and needs HTTPS: Chromium handles the session headers only on a response with valid TLS and no certificate error, even on `localhost`. Its `/status` page shows sessions and events, never cookie values.
- **Beyond the tests (Linux, not a spec scenario):** the agent ran the Linux `linux-dev` build against the site, with a software key from a manual-testing feature. It took about 3 s per run.
  - It registered with ES256 and with RS256 and sent a valid proof.
  - It refreshed when the site asked for proof and when the cookie expired.
  - A copied cookie in a second profile ended the session.

  The script is not committed, and the profiles it made were deleted. The profile scan read a real Linux 156 profile, and every expected table and column was found.
- **Findings for the design (D5, updated):**
  - No `DeviceBoundSessionCredentialsMac` feature exists in Chromium 156, and `kDeviceBoundSessions` is on by default on Windows and macOS. Task 2.2 records the answer to D5's [A].
  - Task 7.6 needs a test certificate that the Windows and macOS test machines trust, or the `--ignore-certificate-errors-spki-list` switch, which shows a warning bar.
  - The site cannot tell a hardware-backed key from a software one, so task 7.6 checks that on the client.
- **Not confirmed:**
  - That a Windows profile holds `v20` for passwords as well as cookies. The password store's writes were not traced.
  - The macOS `v10` layout, which was inferred from `keychain_key_provider.mm`.
  - The scan's JSON is not yet in the scorecard's stored-login format. The runner of tasks 7.4 and 7.5 will translate it.

### 2026-12-10: warning-page links, help pages and the security server's feeds, against local test servers (add-scam-and-login-protection, tasks 4.4, 5.1)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` (a development build, not a release candidate). Times are UTC.
- **Kinds of verification in this record:**
  | Kind | What it covers here |
  |---|---|
  | Mock: local test server with synthetic data | Every result. `security_test.py` drives the built browser against `services/security-server` in test mode, with synthetic lists and made-up `*.test` sites. The server's own tests use test feeds (`MemoryFeed`, `FileFeed`). No real threat feed, provider or breach source was contacted. |
  | Real data | None. |
  | Linux | Everything in this record. |
  | Native Windows or macOS | **Nothing.** |
- **Builds** (`build.py linux-dev chrome vietbrowser_browser_tests vietbrowser_unittests --detach`):
  - `vb-build-linux-dev-1796884227`: patch 0020's links, `SecurityServerPageUrl()` and the rebranded strings. 0.6 min, exit 0, peak 7.6 GB.
  - `vb-build-linux-dev-1796884805`: the Enhanced Protection message turned off. 0.3 min, exit 0, peak 7.8 GB, output folder 12.7 GB.
- **Patches and strings:**
  - New patch 0020 (4 files):
    - in `safe_browsing_loud_error_ui.cc`, the warning's links open the security server's pages;
    - in `chrome_safe_browsing_blocking_page_factory.cc`, the "Turn on enhanced protection" message is off.
  - Two new `branding.json` pairs rewrite "like Google Safe Browsing, which" in the 3 warning messages of `components_strings.grd`, in English and in the Vietnamese translation. The grd now has 0 "Google Safe Browsing" in them.
  - `apply.py --check`: exit 0, 20 patches, 67 patched files, +473 −61 lines, 16.0 s.
- **Unit tests** (`vietbrowser_unittests`): 14 of 14 passed in under 0.1 s. The new test is `PagesOnTheSecurityServer`: the pages' addresses are made from the configured server's origin, and none exist without a server.
- **Browser tests** (`vietbrowser_browser_tests --ozone-platform=headless`, retry limit 0): 70 of 70 passed in 35.6 s, with none skipped or disabled. No test was added there for 4.4. As in task 4.2, the scenarios run in the built browser through `security_test.py`.
- **End-to-end** (`fork/scripts/security_test.py --target linux-dev`, mock): 54 of 54 checks passed in 155.9 s (`~/vb-chromium/logs/security-test-20261210-0650.json`). The 8 scenarios of the record below passed again: update 18.0 s, regular update 56.8 s, Vietnamese page 21.0 s. The new scenarios:
  | Scenario | Result | Time |
  |---|---|---|
  | `#reporting-a-wrong-warning` (phishing) | No request to `/report` in the 3 s the warning was open before the click. "Let us know" opens a new tab at `/report?url=http%3A%2F%2Fscam.test%2Fdang-nhap&hl=en-US`. One page request reached the server. The page says "It is on VietBrowser's list of scam and phishing sites. Source: test." | 3.8 s |
  | `#links-on-the-warning-page`, for the phishing, malware and unwanted-software pages, with **Details** open | Every link is listed and followed, the hidden ones by script, except "this unsafe site" (see below). See the list of links after this table. Results: no link or target names a Google host, and with Details open the page's text has no "Google". | 51.7 s |
  | Design D2's [A], Vietnamese strings | Each of the 3 pages has 26 strings in English and in Vietnamese, and 0 of them are left in English. Values that are not text are left out: type, language, text direction, fonts, address. | 0.0 s |

  What each link opens:
  - "Learn more about this warning" opens `/help/safe-browsing?hl=en-US` in the same tab.
  - "recently found …" opens `/report?url=<address>` in the same tab.
  - "Let us know" (on phishing pages only) opens `/report?url=<address>` in a new tab.
  - The extended-reporting links and "Turn on enhanced protection" are hidden and open nothing.
  - "this unsafe site" goes to the site, as the user chooses. It is not followed, because following it lets the site through for the rest of the session.

  Earlier runs on the same day:
  - Run 1 (127 s) found a font name that the Vietnamese check took for text.
  - Run 2 (133 s) failed on two test bugs:
    - it required every link to open the server, but "this unsafe site" opens the site, and "Turn on enhanced protection" opened `chrome://settings/security`;
    - following "this unsafe site" let `scam.test` through, so the report check that came next saw no warning.
  - Run 3 (92.1 s) passed 50 of 50. Its links were collected with Details closed, which hides the report link, the "recently found" link and the proceed link. The scenario now opens Details first.
  - Run 4 (76 s) checked only the link scenarios and passed 36 of 36.
- **Help pages:** `docs/help/safe-browsing.en.md` and `.vi.md` cover what is protected, what is sent and to whom, what the server keeps, where the lists come from, and how to report a mistake. The security server serves them at `/help/safe-browsing`, in Vietnamese for a `vi` locale and in English otherwise. After the runs, the steps were corrected in two places:
  - "Let us know" is under **Details**, and malware pages do not have it;
  - opening the link already sends the blocked address, as part of the page's address.
- **Security server, task 4.4:** `vbsecurity/pages.py` adds three routes:
  - the help page;
  - the report page, which names the list and the entry's source;
  - the report form.

  The pages:
  - have a no-script Content-Security-Policy;
  - escape the reported address;
  - refuse addresses other than http(s), and forms over 8 KB.

  Reports are kept in memory only, without the sender's address. Where they go is new open decision (s9). The access log names the page only, never the address or the comment.
- **Security server, task 5.1** (written by a delegated agent; I reviewed the code and re-ran the tests): `feeds.py` defines the feed adapters, and `builder.py` merges the feeds on a schedule, applies the allowlist and checks each feed's update against the clean set.
  - `#site-only-on-a-vietnamese-source`: the schedule is shortened so that 1 hour takes 1 s. A site published only by the Vietnamese test feed was in the next v4 update 0.26 s after publication. The bound is 1 s, which is the 2 hours less the browser's 60-minute update interval. In production, a 15-minute rebuild plus at most 60 minutes until the browser's next update is within 2 hours.
  - A clean-set address in a feed (`https://vietcombank.com.vn/`):
    - the feed's whole update is held back with an alert, which appears as a stderr line, on `/health` and through a hook;
    - the feed's previous entries and the other feeds' updates are served;
    - the update is released once the feed drops the address.
  - The no-IP check sent 18 HTTP requests, in test mode and in production mode, including 400, 404 and 500 answers and an exception that escapes the handler. Neither stderr, the request log nor `/health` contains `127.0.0.1`, a client port or a forwarded address.
- **Python tests:**
  - `services/security-server/tests`: 29 of 29 passed in 9.3 s. There are 7 new tests for 5.1 and 7 for 4.4.
  - `fork/scripts/tests`: 144 of 144 passed in 8.2 s, with none skipped. The count includes the new tests of tasks 7.2 and 7.3, which are still in progress and not part of this record.
- **Bugs found and fixed:**
  - The warning page offered "Turn on enhanced protection", which links to a setting that VietBrowser shows as unavailable, because it sends visited addresses to Google. Patch 0020 turns the message off. Found by `security_test.py`.
  - socketserver's default error report printed the client's address and port, with a traceback, on any exception in a request handler. This happened in production mode too, and a POST with `Content-Length: abc` was enough to trigger it. A negative Content-Length made the server wait until the client closed the connection. Found by the 5.1 work and covered by its no-IP test.
- **Not verified, or not done:**
  - A native Vietnamese speaker has not reviewed:
    - the Vietnamese help page;
    - the report page's text;
    - the 3 rebranded warning messages.
  - The extended-reporting opt-in's hidden text says that reports go to Google. That is true of the feature, whose opt-in is off.
  - Task 5.1 has these limits:
    - a running server does not reload the allowlist or the clean set from their files;
    - nothing guards against a feed that suddenly returns 0 entries;
    - entries from `--seed` or the test endpoints are not checked against the clean set, because they are test aids;
    - the freshness alert is task 5.3.
  - The pages' production host follows decision (s5). The help page names the providers once (s2) and (s3) are decided.

### 2026-12-10: traffic test with scam and login protection on, against a local test server (add-scam-and-login-protection, task 4.5, not met yet)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev`, the build of the record below. Mock: `services/security-server` in test mode with synthetic lists, inside the build container. No real feed or breach source was contacted.
- **Run:** `traffic_test.py --target linux-dev --scenario protection-on --scenario password-submission`: 4 min 9.5 s, exit 1 (hosts pending decisions). Report: `~/vb-chromium/logs/traffic-20261210-142135/report.json`.
- **New scenario `protection-on`** (150 s):
  - Setup:
    - the security server runs on the container's own network address, under the test name `vbsecurity.test` (`--host-resolver-rules`), so the capture sees it; the test pages stay on loopback, which the capture leaves out;
    - the browser is driven over `--remote-debugging-pipe`, which adds no other switch; every other name resolves as usual.
  - Session:
    - first list update after 18.5 s;
    - a listed page shows the "Dangerous site" warning;
    - a download from a listed address is marked `kDangerousUrl`;
    - a synthetic login is submitted;
    - the security server answered 3 list updates, 3 hash lookups and 1 breach range request, `47AFB`, which is the first 5 characters of the synthetic password's SHA-1.
- **Hosts:**
  | Host | Protection on | Protection off (`password-submission`, 90 s) | Status |
  |---|---|---|---|
  | `vbsecurity.test` | yes, from 19.2 s | no | `pending`, added to `fork/connection-list.json` with its purpose and data; the production name comes with decision (s5) |
  | `clients2.google.com`, `update.googleapis.com`, `redirector.gvt1.com`, `edgedl.me.gvt1.com`, `rr4---sn-nu5gi0c-npoe7.gvt1.com` | yes, from 1.2 s | yes, from 1.2 s | `pending` on 0.4(d) and 0.4(i): network time, component updates, the spell-check dictionary |

  0 unlisted hosts. No request in the net log goes to a Google Safe Browsing, leak-check or relay endpoint. The capture of everything leaving the container's loopback (22.5 MB) contains none of the visited test addresses, the synthetic username or password, or the rest of the password's hash.
- **Result for task 4.5:**
  - `checks-reveal-no-visited-address#connection-list`: the host is on the list, as `pending` until decision 0.2.
  - "No request to a Google host" is not met. Protection adds no Google host, but the five hosts above remain until decisions 0.4(d) and 0.4(i). Task 4.5 stays open.

### 2026-12-10: scam and login protection on Linux, against local test servers (add-scam-and-login-protection, tasks 0.1, 1.1, 1.4, 2.1, 4.1, 4.2, 6.1, 6.2, 6.3)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, `linux-dev` (a development build, not a release candidate). Times are UTC.
- **Kinds of verification in this record:**
  | Kind | What it covers here |
  |---|---|
  | Mock: local test server with synthetic data | Every Safe Browsing and breach-check result. The browser tests use an in-process test server. `security_test.py` uses `services/security-server` in test mode, with synthetic lists and made-up `*.test` sites. No real threat feed and no real breach source was contacted. |
  | Real data | The scorecard's patch gap (chromiumdash), the certificate-transparency data read from the build, and the connection-list result of the traffic run of 2026-12-09. |
  | Linux | Everything in this record. |
  | Native Windows or macOS | **Nothing.** The Keychain-name unit test (task 7.1) compiles only on macOS and has never run. |
- **Builds** (`build.py linux-dev … --detach`): 22 builds, 6.6 min in all, peak memory 7.9 GB. Five stopped on compile errors in new code, each fixed in the next build:
  - `PasswordSha1Hex` called with the wrong type;
  - a `string_view` passed where a string was needed, and `BrowserWindowInterface` has no `profile()`;
  - `vietbrowser_unittests` lacked the `//base` and D-Bus dependencies (`raw_ptr.h` not found);
  - `base/containers/contains.h` does not exist in Chromium 156;
  - `PasswordStoreInterface::AddLogin` takes a `StoredCredential`.

  The final build (`vb-build-linux-dev-1796882801`, 06:06) of `chrome`, `vietbrowser_browser_tests` and `vietbrowser_unittests` took 0.2 min, exit 0. 423 GB free afterwards.
- **Patches:**
  - New: 0018 (Safe Browsing lists from VietBrowser's server, 7 files) and 0019 (stored-key names, 2 files). Refreshed: 0011 (Enhanced protection hidden) and 0012 (VietBrowser's breach check).
  - `apply.py --check`: exit 0, 19 patches, 63 patched files, 15.5 s. The four changed patches match the checkout's diff line for line.
  - `gn check out/linux-dev //vietbrowser/*`: OK, 1.2 s.
- **Unit tests** (`vietbrowser_unittests`, new, with Mojo's test main): 13 of 13 passed, retry limit 0, under 0.1 s.
  - Configuration: `NotConfiguredWithoutAnAddress`, `ConfiguredByTheDevelopmentSwitches`, `OnlyWebAddressesCount`.
  - Breach check (9): hashing, range answers, prefix only, breached, not breached, unreachable, server error, bulk check, bulk check offline.
  - Stored-key names on Linux (1).
- **Browser tests** (`vietbrowser_browser_tests --ozone-platform=headless`, 4 jobs, retry limit 0): 70 of 70 passed in 56.9 s, none skipped or disabled. The 13 security tests:
  | Test | Scenario (`covers:`) | Time |
  |---|---|---|
  | `ProtectionOnInAFreshProfile` | phishing `#fresh-profile` | 0.9 s |
  | `ProtectionTurnedOff` | phishing `#turned-off` (no request at all) | 30.7 s |
  | `ListsFromTheConfiguredServer` | lists from the configured server, with no `key` parameter | 19.9 s |
  | `NoClientSidePhishingDetection`, `SecurityServerWithGooglePingsTest.ClientSidePhishingDetection` | Google pings stay off unless their feature is on | 0.7 s, 0.5 s |
  | `BreachedPasswordWarned` | `#submitted-password-found-in-the-breach-data`, `#traffic-during-a-check` | 0.9 s |
  | `CleanPasswordNotWarned` | `#password-not-in-the-breach-data` | 3.9 s |
  | `BreachWarningsOnInAFreshProfile`, `BreachWarningsTurnedOff` | breach `#fresh-profile`, `#turned-off` | 1.3 s, 5.8 s |
  | `SavedPasswordsChecked` (task 6.2) | `#saved-passwords-checked`: 5 saved passwords, the check reports 5 checked and the 2 breached ones, and the settings list `bank-a.test` and `shop-b.test`; 5 requests of 5 characters each; no suffix, password, host or username sent; no Google request | 0.8 s |
  | `OfflineSubmission` (task 6.3) | `#offline-submission`: the server answers 503 after 4 s; the submission is not held up, no dialog, 1 or 2 attempts | 15.0 s |
  | `OfflineCheckFromTheSettings` (task 6.3) | `#offline-check-from-the-settings`: state `kOffline` (the page's offline error, not "no compromised passwords"), no breached sites, no completed breach check recorded | 2.6 s |
  | `SecurityServerNotConfiguredTest.NothingSent` | without a configured server: both services unavailable, Safe Browsing off, nothing sent to the server or to Google | 31.0 s |

  In the same run, `UnavailableServicesTest` (security, Safety check, languages and people pages, 0.8 to 1.0 s each) shows that the settings still say "unavailable" in this build, whose build settings have no server address (task 4.1).
- **End-to-end** (`fork/scripts/security_test.py --target linux-dev`, mock): the built `chrome`, driven over the DevTools protocol, against `services/security-server` in test mode. 20 of 20 checks passed in 101.5 s (`~/vb-chromium/logs/security-test-20261210-0620.json`):
  | Scenario | Result | Time |
  |---|---|---|
  | First update | reached the test server; seven lists requested, among them `SOCIAL_ENGINEERING` and `MALICIOUS_BINARY` (all `LINUX_PLATFORM/URL` except `MALWARE_THREAT/CHROME_PLATFORM/CHROME_EXTENSION`); query parameters `$ct` and `$req` only, no `key` | 19.0 s |
  | `#listed-scam-page`, English | "Dangerous site" warning; its main button goes back to the page before | 0.4 s |
  | `#address-not-on-any-list` | opens with no warning and no lookup | 0.0 s |
  | `#page-whose-hash-prefix-matches` | no warning (full hash differs); the lookup carries only the 4-byte prefix `e06f0df6`, and no address | 0.0 s |
  | `#download-from-a-listed-malware-address` | `kDangerousUrl`, held in state `kDangerous` | 0.2 s |
  | `#browsing-pages-on-no-list` | 50 pages, 0 lookups, nothing carrying an address | 2.8 s |
  | Regular update, with the server's minimum wait shortened to 60 s | next update after 56.6 s; an address listed meanwhile is then warned about | 56.8 s |
  | `#listed-scam-page`, Vietnamese (`LANGUAGE=vi`) | "Trang web nguy hiểm", title "Lỗi bảo mật"; the main button leaves the site | 20.8 s |

  Earlier runs on the same day: run 1 failed on a wrong switch name and the interstitial detection (test bugs); run 2 found the API-key bug below; runs 3 and 4 passed 17 of 17 checks (100.4 s, 89.1 s) before the three new checks were added.
- **Stored-key names (task 7.1, Linux only):** the final `chrome` binary holds "VietBrowser Safe Storage" once and "VietBrowser Keys" once, and "Chromium Safe Storage" and "Chromium Keys" 0 times (0.6 s scan).
- **Python tests:** `fork/scripts/tests` 92 of 92 in 3.5 s; `services/security-server/tests` 15 of 15 in 2.2 s. None skipped.
- **Scorecard (tasks 1.1, 1.4):** `scorecard.py` (13 unit tests) produced the first scorecard of this build (`~/vb-chromium/logs/scorecard-20261210/`), against `fork/security-thresholds.json` ("proposed, not agreed"):
  - Engine patch gap: measured, no security release missing for more than 7 days (2.1 s).
  - Certificate-transparency data: measured, **66 days old with no update source; fails the provisional 30-day threshold.** This depends on decision 0.4(d).
  - Connection list: measured, fails on the 5 hosts still pending owner decisions (traffic run of 2026-12-09, 810.3 s).
  - The other six measures are "not measured", each with its reason.
- **Feature parity (task 2.1):** `security_features.py candidates` read 5,149 features and the 607 desktop studies of Chromium 156.0.8078.149. It lists 28 security studies and 201 security features for review (`fork/security-feature-candidates.json`). `check` exits 1 naming the 28 unclassified studies, as expected until task 2.2.
- **Research (task 0.1):** `security-providers.md`, with sources accessed on 2026-12-10. Its findings replace the [A]s of design D2, D4 and D8. The citations were spot-checked, not all re-fetched.
- **Bugs found and fixed:**
  - The bulk breach check sent `/range/` followed by NUL bytes, and hung. The prefix was moved into the callback in the same call that still read it. Found by the unit tests.
  - With no Google API key, the Safe Browsing client sent `key=dummytoken` to our server. Patch 0018 now sends no key there. Found by `security_test.py`, and asserted in `ListsFromTheConfiguredServer`.
  - A server address of "http://" or "https:///" was accepted as "http:". Found by the new unit test.
- **Not verified, or not done:**
  - Task 3.1: `fork/lookalike/vn-domains.json` has 93 domains, each with category, source and review date: banks 47, e-wallets 13, government 8, shops 10, delivery 6, telecom 6, utilities 3. It is not complete against its sources yet. The State Bank's joint-stock bank list returned HTTP 403, so the VNBA directory was used. Some licensed institutions have no confirmed domain. A person has not reviewed it.
  - Task 4.3: `#server-unreachable-for-a-day` needs an "out of date" message in the security settings, which Chromium does not have.
  - Task 4.4: the warning's explanation says "like Google Safe Browsing", which is wrong with VietBrowser's server.
  - Task 7.1: the macOS half has not run.
  - Every owner decision of task 0.2.

### 2026-12-10: first-run language and content languages, on Linux (tasks 4.2, 4.4)

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149.
- **First-run language (task 4.2):** no hook was needed, and design D6 now says so.
  - With only the `vi` and `en-US` packs shipped (task 4.1), Chromium's own choice already follows the spec's rule. It takes the first preferred language that resolves to a pack, otherwise `en-US` (`l10n_util::GetApplicationLocale`).
  - On Linux the preferred languages are `LANGUAGE`, `LC_ALL`, `LC_MESSAGES` and `LANG`, read through GLib.
  - `FirstRunLanguageTest` sets `LANGUAGE` before a fresh profile starts:
    | `LANGUAGE` | Interface | Scenario (Linux form) |
    |---|---|---|
    | `vi` | `vi` | `#vietnamese-windows` |
    | `vi_VN` | `vi` | |
    | `fr:vi:en` | `vi` | `#macos-with-vietnamese-after-french` |
    | `de:fr:vi` | `vi` | |
    | `en:vi` | `en-US` | |
    | `en_GB:vi` | `en-US` | |
    | `de:fr` | `en-US` | `#unsupported-operating-system-language` |
  - The Windows and macOS forms run in tasks 7.1 and 7.2. On macOS the system chooses among the app bundle's localizations, which still follow Chromium's list (see the task 4.1 record).
- **Content languages (task 4.4):**
  - Chromium's defaults come from each locale's catalog, and both go against the spec:
    - Vietnamese gets `vi-VN,vi,fr-FR,fr,en-US,en`, with French before English;
    - English gets `en-US,en`, with no Vietnamese.
  - `vietbrowser::SetDefaultAcceptLanguages` (`vietbrowser/browser/l10n`) sets the default of the accept-languages preference from the interface language:
    - `vi-VN,vi,en-US,en` for Vietnamese;
    - `en-US,en,vi-VN,vi` for English.
  - It is called from the preference-defaults hook of patch 0008, so no new patch was needed.
  - The interface language is read from ICU's default locale, which Chromium sets at start-up, before any profile exists.
  - `ContentLanguagesTest` captures the header with a local test server (`/echoheader?Accept-Language`), for `LANGUAGE=vi` and `LANGUAGE=en`:
    | Build | Vietnamese interface | English interface | Time |
    |---|---|---|---|
    | with the new default turned off (before) | FAIL: `vi-VN, vi, fr-FR, fr, en-US, en` | FAIL: `en-US, en` | 2.9 s |
    | with it (`#vietnamese-preference`) | `vi-VN, vi, en-US, en`; the preference is still at its default | `en-US, en, vi-VN, vi` | 4.4 s (11 tests, with task 4.2's) |
  - `UserListIsUsed`: after the user sets `fr-FR,fr`, the header follows it, for both interfaces.
- **Tests:** `vietbrowser_browser_tests` 57 of 57 passed (11 new), no retries, 19.7 s; smoke test passed, 1.7 s.
- **Builds:** 0.4 min; 0.3 min (the default turned off, for the before run); 0.3 min (restored), peak 7.6 GB.
- **Not covered:**
  - A user who already changed the list is not touched (a preference default never overrides a set value). No migration is needed, because nobody has used these builds.
  - Changing the interface language (task 4.3) should also change the content-language default, because the default is computed at each start, unless the user has changed the list. Task 4.3's test checks this; it is not tested yet.

### 2026-12-10: Vietnamese and English only, with a catalog check (task 4.1)

The Linux build now ships two locale packs, `en-US` and `vi`, instead of 55. Every message in the Vietnamese pack has a Vietnamese translation. `verify.py catalogs` checks both.

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, container image `vietbrowser-chromium-build:78fc75fc0ce7`.
- **Measured first** (scratch script with Chromium's grit library, 42.9 s):
  - 14,031 messages, in the 23 catalogs that go into `locales/vi.pak`.
  - 38 of them have no Vietnamese translation, and none of the 38 is text:
    - 8 messages are only a placeholder (`$1`), filled in by another, translated message;
    - 30 are locale settings: font families, font sizes and one dialog width.
  - Chromium's Vietnamese catalogs are complete for this release. VietBrowser's own catalogs are complete too: the 14 messages of `vietbrowser_ui_strings.grd`, and the rebranded product strings.
  - So no translation work was needed. The task came down to the build and a check.
- **The change:**
  - **Patch 0017** (`l10n-only-chosen-interface-languages`, 3 files, +33 −4): a new argument, `vietbrowser_ui_locales`, sets `shipped_pak_locales`. That list decides two things:
    - which locale packs are repacked into `locales/` (`chrome/chrome_paks.gni`);
    - which locales `l10n_util` knows (`ui/base:locales_list_gen`), so which languages settings can offer.
  - The catalogs still build every language, because their output lists must match the `.grd` files.
    - A first attempt changed `platform_pak_locales` itself. Grit's output check failed, because its output lists follow that variable (0.1 min).
    - With the argument empty, Chromium's behavior is unchanged.
  - `vietbrowser/build/args.gni` sets `vietbrowser_ui_locales = ["en-US", "vi"]` and `enable_pseudolocales = false`, so development builds offer the same languages as release builds.
  - **macOS** (left for task 7.2): the app bundle's InfoPlist strings still follow Chromium's list. They decide the languages macOS offers per application.
- **Catalog check** (`fork/scripts/catalogs.py`, `verify.py catalogs`, run in `verify.py all`):
  - The build's ninja file names each per-catalog pack that goes into `locales/vi.pak`, and the grit command that makes it.
  - Each catalog is read with grit and the same defines, so only messages the build includes count.
  - The check fails on:
    - a message with no Vietnamese translation;
    - a locale pack the build makes other than `en-US` and `vi`;
    - a locale file left by an older build.
  - Neither ninja nor siso removes those old files here: siso's `cleandead` needs a cloud login. `catalogs.py --remove-stale` removes them: 220 packs, after this change.
  - Exempt, and counted in the summary: placeholder-only messages, and catalogs named `locale_settings`.
  | Run | Result | Time |
  |---|---|---|
  | before the change | FAIL: 55 locales built besides `en-US` and `vi`; 0 messages without Vietnamese | 42.5 s |
  | after the change, with 220 stale packs removed | PASS: `en-US` and `vi` only; 0 of 14,031 messages without Vietnamese, 38 exempt | 43.8 s |
  | a message planted in `vietbrowser_ui_strings.grd` with no translation (then removed) | FAIL, naming `IDS_VIETBROWSER_PLANTED_UNTRANSLATED` | 42.0 s |
- **Browser tests** (`ui_languages_browsertest.cc`):
  - `UiLanguagesTest.OnlyVietnameseAndEnglishAreOffered` (`#language-list-in-settings`):
    - checks the interface languages `l10n_util` offers, the list settings uses through `languageSettingsPrivate`: each one is Vietnamese or English and resolves to the `vi` or `en-US` pack;
    - `fr` is not offered.
  - `VietnameseUiTest.InterfaceIsVietnamese`: with `LANGUAGE=vi`, the interface is Vietnamese ("Huỷ" for Cancel).
  - `FrenchUiTest.FallsBackToEnglish`: with `LANGUAGE=fr`, the interface is English and no French pack is found.
  - Two things the first run of these tests showed:
    - **English's regional forms are offered too.** The list holds `en`, `en-AU`, `en-CA`, `en-GB`, `en-GB-oxendict`, `en-IE`, `en-IN`, `en-NZ`, `en-US`, `en-ZA` and `vi`. Every English form resolves to the English pack and shows the same interface. The test accepts them as English. On Windows, Chromium's language menu would offer "display in this language" for each of them. The Linux language setting of task 4.3 can show just two choices.
    - **On Linux, Chromium ignores** `--lang`**.** The interface language comes from the environment (`LANGUAGE`, `LC_ALL`, `LC_MESSAGES`, `LANG`). The tests set `LANGUAGE`. A first version used `--lang`, and its French test passed for the wrong reason. Task 4.2 (first-run language) starts from this.
  | Suite | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests` | 46 of 46 passed (3 new), no retries | 21.0 s |
  | `fork/scripts` unit tests | 59 of 59 passed (8 new for the catalog check, with a small catalog read by Chromium's grit) | 2.2 s |
  | `smoke_test.py` | passed | 1.7 s |
  | `verify.py strings`, `keys` | PASS; 24 shipped files instead of 244 (the 220 locale packs) | 0.3 s, 2.6 s |
- **Builds:**
  - 0.1 min (failed: the first form of the patch);
  - 7.7 min (failed: a test called a function with the wrong argument type), peak 25.4 GB;
  - 0.7, 0.3, 0.3 min.
- **Not covered:**
  - Chromium's own `ui_base_unittests` locale tests, which expect Chromium's locale list, are not run.
  - The traffic test was not rerun, because the change makes no network request.

### 2026-12-09: traffic test, background requests and website sign-in, for F5 (tasks 3.3, 3.4, 3.5, 3.8)

The traffic test exists and is part of `verify.py`, and it fails a build with a planted fetch, as required. **Gate F5 has not passed.** The latest run still fails, on 5 hosts. Each one is on the connection list as `pending`, waiting for owner decision 0.4(d) (security-data source) or 0.4(i) (Google's other key-free services). The five background requests that needed no decision are turned off (task 3.8). Website sign-in leaves the browser signed out (task 3.3).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, container image `vietbrowser-chromium-build:78fc75fc0ce7`.
- **Traffic test** (`fork/scripts/traffic_test.py`, `verify.py traffic`, `fork/connection-list.json`):
  - The browser runs in the container, on its own Docker network (`vietbrowser-traffic`), while `tcpdump` captures DNS, TLS SNI, QUIC and plain HTTP host names.
  - The browser's net log adds the requests behind each host: method, URL and preconnects.
  - Hosts are matched against the connection list:
    - `listed` passes;
    - `pending` fails and names the decision it waits for;
    - `unlisted` fails.
  - The scenarios:
    - **first run plus 10 minutes idle** (`#first-run-and-idle`);
    - **password submission**: synthetic credentials (`synthetic.user@example.test`) typed into a login form served by the test itself (`#password-submission`);
    - **renderer crash**: three renderers killed with SIGSEGV, then 2 minutes of watching (task 3.4).
  | Run | first run + idle | password submission | renderer crash | Result | Time |
  |---|---|---|---|---|---|
  | before task 3.8 (`traffic-20261209-224950`) | 7 hosts unlisted | 8 hosts unlisted | 7 hosts unlisted, 3 renderers crashed | FAIL | 822 s |
  | after task 3.8 (`traffic-20261209-231856`) | 5 hosts pending, 0 unlisted (600.1 s idle) | 5 pending, 0 unlisted; credentials submitted | 5 pending, 0 unlisted; 3 renderers crashed | FAIL (pending decisions) | 822 s |
  | planted fetch, 1 minute idle (`traffic-20261209-233326`) | 2 unlisted, 4 pending | | | FAIL, names the planted host | 64 s |
- **Hosts the first run turned up, and what became of them:**
  | Host | Request (from the net log) | Outcome |
  |---|---|---|
  | `accounts.google.com` | `POST /ListAccounts`, which sends the user's Google cookies | turned off while browser sign-in is not allowed (patch 0014) |
  | `www.google.com` | `GET /async/folae` (AI Mode eligibility) | turned off with AI Mode (patch 0013, feature `omnibox::kAimEnabled` off) |
  | `www.google.com` | `GET /complete/search` when a new-tab page opens | prefetch turned off (patch 0015); suggestions still come when the user focuses the address bar or types |
  | `www.google.com` | preconnect to the default search engine | feature `PreconnectToSearch` off |
  | `content-autofill.googleapis.com` | `GET /v1/pages/...` (Autofill form query) | turned off without an API key (patch 0016) |
  | `update.googleapis.com` | `POST /service/update2/json` (component updates) | `pending` 0.4(d) |
  | `*.gvt1.com` (`redirector`, `rr4---…`, `edgedl.me`) | component downloads, and `GET /edgedl/chrome/dict/en-us-10-2.bdic` (spell-check dictionary) | `pending` 0.4(d), 0.4(i) |
  | `clients2.google.com` | `GET http://clients2.google.com/time/1/current` (network time) | `pending` 0.4(i) |
- **Components that asked for updates:** the update request names 19 component IDs. 16 of them were identified by the installer key hash in Chromium's source:
  - security data: CRLSet, PKI metadata, file type policies, Safe Browsing's crowd deny and safety tips, subresource filter, trust tokens, first-party sets, Privacy Sandbox attestations, captcha providers and actor safety lists;
  - other features: optimization hints, on-device head suggestions, hyphenation, media engagement preload and the on-device model.

  The SSL error assistant is named in its download URL. Three IDs are not identified: `bjbcblmdcnggnibecjikpoljcgkbgphl`, `hajigopbbjhghbfimgkfmpenfkclmohk`, `ojhpjlocmbogdgmfpkhlaaeamibhnphh`. This list is input for decision 0.4(d).
- **Planted fetch** (`#unlisted-connection-added-by-a-code-change`):
  - A test build had the network-time URL in `components/network_time/network_time_tracker.cc` changed to `http://planted-fetch.vietbrowser.test/time/1/current`.
  - The traffic test failed and named `planted-fetch.vietbrowser.test` as unlisted, with the request `GET http://planted-fetch.vietbrowser.test/time/1/current`.
  - It also named `planted-fetch.vietbrowser.test.tail2edf99.ts.net`. That is the same lookup retried with the build host's DNS search domain, from the host's resolver, not a request from the browser.
  - `verify.py traffic --idle-minutes 1` on the same build: FAIL, exit 1, in 281 s (`traffic-20261209-233441`). It named `planted-fetch.vietbrowser.test` as unlisted in all three scenarios, with the 4 hosts pending decisions listed apart.
  - The change was then reverted and the browser rebuilt: 0.4 min, peak 5.5 GB. The planted host no longer appears in the binary's strings.
- **The changes (task 3.8)**, each an early return or one extra condition, keeping Chromium's behavior where a key or browser sign-in is configured:
  | Patch | Files | Lines | Effect |
  |---|---|---|---|
  | 0013 `services-no-ai-mode-check-while-off` | 1 | +5 | no eligibility request while AI Mode is off by feature or policy |
  | 0014 `services-no-list-accounts-without-sign-in` | 1 | +7 | no `ListAccounts` while the `signin.allowed` preference is false |
  | 0015 `services-no-new-tab-suggestion-prefetch` | 2 | +8 | no new-tab prefetch unless the feature `VietBrowserZeroSuggestPrefetch` is on |
  | 0016 `services-no-autofill-server-without-key` | 1 | +5 −1 | no Autofill queries or votes when the API key is Chromium's unset placeholder |

  Feature defaults in `vietbrowser::OverrideFeatureDefaults` turn off `omnibox::kAimEnabled` and `PreconnectToSearch`. The Autofill check had to go in the patch, not in the feature defaults: the defaults run before the feature list exists, and reading the API key needs the feature list. Doing it there crashed every browser test at startup until it was moved.

  Footprint: 16 patches, 51 patched files, +314 −48 lines.
- **Tests:**
  | Suite | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests` (host, headless Ozone) | 43 of 43 passed (13 new, 1 of them a `PRE_` step), no retries | 23 s |
  | `components_unittests`: `GaiaCookieManagerService*`, `AimEligibilityService*`, `AutofillCrowdsourcingManager*`, `IdentityManager*`, `AccountsInCookieJarInfo*` | 94 of 94 passed | 1 s |
  | `unit_tests`: `OmniboxEditModel*`, `AimEligibility*`, `OmniboxControllerTest*` and others | 113 of 113 passed | 2 s |
  | `fork/scripts` unit tests (traffic capture, connection list, currency, rebase and others) | 48 of 48 passed | 2.2 s |

  Each request turned off has a browser test that counts requests to Google hosts through a URL loader interceptor, failing them so nothing leaves the machine. Each test has a positive control that turns Chromium's behavior back on and sees the request:
  | Request | Test, VietBrowser's default | Positive control |
  |---|---|---|
  | Autofill query | `AutofillQueryTest.FormPageSendsNoQuery` | `AutofillQueryWithApiKeyTest.FormPageSendsQuery` (test API key) |
  | `ListAccounts` | `ListAccountsTest.NoRequestWithoutBrowserSignIn` | `ListAccountsTest.RequestWithBrowserSignInAllowed` |
  | AI Mode eligibility | `AiModeEligibilityTest.NoEligibilityRequest` | `AiModeOnTest.EligibilityRequest` |
  | new-tab prefetch | `SuggestionPrefetchTest.NewTabPageFetchesNothing` | `SuggestionPrefetchOnTest.NewTabPageFetches` |
  | search preconnect | `SearchPreconnectTest.SearchPreconnectIsOff` | `SearchPreconnectOnTest.SearchPreconnectCanBeOn` |
- **Website sign-in (task 3.3,** `no-google-private-apis#signing-in-to-google-on-a-website`**):**
  - `WebsiteSignInTest` points Google's accounts, APIs and OAuth hosts at a local HTTPS test server, with no network.
  - The test server sets a synthetic session cookie and sends Chrome's sign-in header, the one that makes Chromium offer browser sign-in.
  - `BrowserStaysSignedOut`:
    - the website keeps its cookie, as in any browser;
    - the browser makes no OAuth token exchange and no `ListAccounts` request;
    - it has no primary account and no account with a token.
  - The sync offer and the profile link both need that token, so the test checks the token rather than looking for the dialogs.
  - Positive control: `PRE_BrowserTakesTheSignInWhenAllowed` allows browser sign-in for the next start, then `BrowserTakesTheSignInWhenAllowed` sees the token exchange start.
  - 3 of 3 passed in 7 s.
- **Diagnostics defaults (task 3.4,** `no-usage-statistics-or-crash-reports-without-consent#fresh-install`**):**
  - `UsageStatisticsAndCrashReportsAreOff` checks both settings are off on a fresh profile.
  - It has no positive control: an unbranded Chromium build cannot turn usage statistics on.
  - After three renderers were crashed, the traffic test saw no crash-reporting host. The only `clients2.google.com` request was network time.
- **Builds:**
  - 0.2 min (failed: the Autofill feature override, then removed);
  - 0.6, 0.6 min;
  - 0.1 min (failed: `browser()->profile()`, then `base/containers/contains.h`, both fixed);
  - 0.4 min (the planted build), 0.4 min (reverted).

  Peak memory 3.3 to 11.9 GB.

- **Not covered:**
  - Chromium's own `browser_tests` (the prefetch tab helper and DICE sign-in tests) are not built.
  - Preconnecting is checked by its feature default and the traffic test, not by watching a preconnect happen.
  - The traffic test runs on Linux only. Windows and macOS wait for group 7.
- **What F5 waits for:**
  - decision 0.4(d): `update.googleapis.com`, `*.gvt1.com` and `dl.google.com`;
  - decision 0.4(i): `clients2.google.com` network time and the `*.gvt1.com` dictionary download.

  Then task 3.6 and a passing run of the traffic test.

### 2026-12-09: release record, version currency and rebase tooling, for F3 and F4 (tasks 5.1, 5.2)

The tools gates F3 and F4 will use. Neither gate has run yet: there is no newer release of branch 8078 on Extended Stable, and the next major has not reached that channel (`rebase.py status` on 2026-12-09: "up to date").

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149.
- **Release record and currency check** (`fork/scripts/currency.py`, `verify.py currency`):
  - `verify.py currency` writes `out/linux-dev/release-record.json`, then checks it. The record holds: VietBrowser 0.1.0, Chromium 156.0.8078.149, branch 8078, channel Extended, the Chromium and VietBrowser commits, and the build arguments.
  - Release data comes from the Chromium release dashboard, which the build machine contacts (listed under `build_machine` in `fork/connection-list.json`).
  - **Every published release of the branch counts as a security release**, because the dashboard does not say which releases carry security fixes. This can only make the check stricter.
  - A branch counts as unsupported once a newer milestone has a release published after the branch's last release. At a milestone change both branches get releases for a few days: M152 had its last Extended release on 2026-10-15, after M156's first on 2026-10-14.
  | Check | Result | Time |
  |---|---|---|
  | live run against the dashboard | PASS: release record, security fixes ("no release of branch 8078 is missing for more than 7 days"), supported branch ("M156 is supported on Extended") | 1.4 s |
  | `test_currency.py` on the saved dashboard answer (30 Extended releases, M150 to M156), one test per scenario | 7 of 7 passed | 0.006 s |

  The tests cover these scenarios:
  - `#release-record`;
  - a version that is not a published release;
  - `#current-chromium-version`;
  - `#out-of-date-chromium-version`: 156.0.8078.114 checked on 2026-12-11 fails and names 156.0.8078.129, published 10 days earlier;
  - a release within the 7 days is not yet missing;
  - `#branch-out-of-support`: 152.0.7977.169 fails and names "M156 (branch 8078)";
  - both branches are supported during the changeover.
- **Rebase tool** (`fork/scripts/rebase.py`) and runbook (`docs/development/fork-maintenance.md`, `security-release-log.md`):
  - `rebase.py run` steps:
    1. takes the overlay off: reverses the patches and restores the catalogs rebranded in place;
    2. writes the pin;
    3. syncs;
    4. applies the patches, with rejected hunks left in `.rej` files and reported per patch, file and hunk;
    5. applies the branding.
  - It stops, and puts the overlay back, if the checkout holds a change that is in no patch.
  - Each step's time goes into `$VB_CHROMIUM_ROOT/logs/rebase-<time>.json`.
  - `test_rebase.py`, on a small git checkout: 5 of 5 passed in 0.9 s. It covers:
    - a clean unapply;
    - refusing unexported work and restoring the overlay;
    - rejected hunks reported while the rest of the patch applies;
    - refreshing a patch with its header kept;
    - writing the pin.
  - **Runbook commands on the current tag** (section 2 of `fork-maintenance.md`, run as written on 2026-12-09, with 156.0.8078.149 as the "new" version):
    | Command | Result | Time |
    |---|---|---|
    | `rebase.py status` | "up to date" (pinned and newest: 156.0.8078.149) | 1.9 s |
    | `rebase.py run --version 156.0.8078.149` | exit 0: 16 patches reversed and 373 catalogs restored (16.3 s); pin written (0.0 s); sync (17.7 s); 16 of 16 patches applied, no rejected hunk (0.1 s); branding (15.0 s). Footprint unchanged: 16 patches, 51 patched files, +314 −48 | 50 s |
    | `build.py linux-dev chrome chromedriver vietbrowser_browser_tests --detach` | exit 0, 553 steps, peak 8.6 GB | 1.1 min |
    | `python3 -m unittest discover -s fork/scripts/tests` | 51 of 51 passed | 2.3 s |
    | `smoke_test.py --target linux-dev` | 11 of 11 checks passed | 2.5 s |
    | `vietbrowser_browser_tests` | 43 of 43 passed, no retries | 21.2 s |
    | `verify.py all --target linux-dev` | strings, keys and the 3 currency checks PASS; traffic FAIL on the 5 hosts `pending` decisions 0.4(d) and 0.4(i), as the runbook expects; exit 1 | 841 s |

    The run turned up one fault in the runbook, now fixed. It ran `traffic_test.py` and then `verify.py all`, which runs the traffic test again: 14 minutes more for nothing. The step now runs `verify.py all` only.

    A same-version run does not exercise everything: no tag moved and no hunk was rejected. Those paths have only the `test_rebase.py` cases above, until gates F3 and F4.
- **Not covered:** the scenarios of `engine-security-currency/security-fixes-within-the-target-time` stay unverified until releases are published (`add-installer-and-updates`). Gates F3 and F4 wait for the next releases of the tracked channel.

### 2026-12-09: password breach warnings turned off without a key, for F5 (task 3.7)

The open finding from task 3.2 (below) was confirmed at runtime and fixed. With no API key configured, submitting a password no longer sends anything to Google's leak-check service, and the Security page shows the feature as unavailable. With a key, Chromium's behavior is unchanged. This is part of gate F5, which stays PENDING until the traffic test (task 3.5).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, container image `vietbrowser-chromium-build:369c3e23dff5`.
- **Planning updates (approved by the owner on 2026-12-09):**
  - task 3.7 added;
  - task 3.5 now also verifies `#password-submission`;
  - spec `background-connections`:
    - a new scenario, `unavailable-services-shown-as-unavailable#password-breach-warnings-without-a-provider`;
    - a new scenario, `listed-background-connections#password-submission`;
    - password breach warnings named in the requirement "Unavailable services shown as unavailable", and Google's leak check named in "No Google private APIs";
  - design D4 lists password breach warnings among the services turned off.

  `openspec validate` passes.
- **Runtime check** (scratch script, the same steps each run):
  - The steps:
    - a login form served on 127.0.0.1;
    - synthetic credentials (`synthetic.user@example.test`) typed and submitted through ChromeDriver;
    - the browser's net log searched for `passwordsleakcheck-pa.googleapis.com`.
  - `--host-resolver-rules` made every host except 127.0.0.1 unresolvable, so no request left the machine. The net log still records each request the browser starts.
  | Build | Leak-check request | Time |
  |---|---|---|
  | before the change (task 3.2 build) | `POST https://passwordsleakcheck-pa.googleapis.com/v1/leaks:lookupSingle`, started 0.2 s after the login page's first request | 8.3 s |
  | after the change | none | 8.3 s |
  | after the change, with `GOOGLE_API_KEY` set to a test key (positive control) | the same `POST` again | 8.3 s |

  In all three runs the page after submitting was the test server's "Welcome" page, so the login went through each time.
- **The change:**
  - **Patch 0012** (`services-no-password-leak-check-without-key`, 3 files, +33 −2):
    - `LeakDetectionCheckFactoryImpl::TryCreateLeakCheck` returns no check for a signed-out user when no API key is configured. Its caller already handles that case, so no request is made, whatever the setting or a policy says.
    - Signed-in users, and builds with a key, keep Chromium's behavior.
    - The check is in the service, not only in settings.
  - **Patch 0011**, now 16 files, +136 −2: on the Security page, the switch "Warn you if a password was compromised in a data breach" gives way to an "unavailable" row.
  - `vietbrowser::IsPasswordLeakDetectionAvailable()` is true when an API key is configured. Unlike the other three availability functions, it ignores the test override, so settings always agree with the service.
  - **Strings:** 2 new messages, in English and Vietnamese. The Security page was screenshotted in both languages: the row lines up with the other rows, and no switch is shown.
- **Tests:**
  | Suite | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests` (host, headless Ozone) | 30 of 30 passed (4 new), no retries | 11.6 s |
  | the two password-submission tests, repeated 5 times | 10 of 10 passed | 12.6 s |
  | `components_unittests`: leak-detection suites and the task 3.1 set | 134 of 134 passed | 1.6 s |
  | `components_unittests`: `PasswordManager*`, `PasswordFormManager*`, `*Leak*` | 622 of 622 passed | 3.3 s |
  | `verify.py all` | strings PASS (0 of 28,796), keys PASS (13,837 compile files, 244 shipped files, 827,515 pack resources) | 3.3 s |
  | `smoke_test.py` | 11 of 11 checks | 1.8 s |
  | `identity_check.py` | 6 of 6 checks | 11.1 s |
  | overlay unit tests | 30 of 30 passed, none skipped | 1.8 s |
  | `apply.py --check` | all 12 patches apply | 14.6 s |
  - **Browser tests:**
    - **No key:**
      - `PasswordLeakCheckTest.SecurityPage`: the row with both strings is shown, and no switch.
      - `PasswordLeakCheckTest.SubmittedPasswordIsNotChecked`: synthetic credentials are submitted on Chromium's test login page, and no leak-check request follows within 5 s of the save offer.
    - **With a test API key (positive controls):**
      - `PasswordLeakCheckWithApiKeyTest.SecurityPage`: the switch is back.
      - `PasswordLeakCheckWithApiKeyTest.SubmittedPasswordIsChecked`: exactly one request is seen. In a measured run, it came 1 ms after the save offer.
    - **How the tests work:**
      - A URL-loader interceptor counts every request to the leak-check host and fails it.
      - Before submitting, the tests check that `CanStartLeakCheck` allows the check (the setting is on and no policy blocks the site), so only the service decides.
      - The test key is installed with `SetScopedApiKeyCacheForTesting`, as Chromium's own tests do.
  - **Chromium's unit tests:**
    - `LeakDetectionCheckFactoryImplTest.SignedOut` expected a check with no key, so patch 0012 gives it a test API key.
    - The new test `SignedOutWithoutApiKey` expects no check.
    - The two tests use the same factory and differ only in the key, so each is the other's control.
- **Builds for this task (all detached):**
  | Build | Result | Time | Peak memory |
  |---|---|---|---|
  | `chrome`, `chromedriver`, `vietbrowser_browser_tests`, `components_unittests` | failed: the test-key include declared the key struct inside a namespace | 0.2 min | 4.9 GB |
  | the same | failed: an incomplete logger type in the browser test | 0.5 min | 8.4 GB |
  | the same | built, 6 steps | 0.4 min | 7.6 GB |
  | `vietbrowser_browser_tests` (a comment updated with the measured timing) | built, 2 steps | 0.3 min | 5.4 GB |
- **Footprint:**
  - 12 patches change 46 Chromium files, +289 −47 lines;
  - 238 generated files;
  - 373 string files rebranded in place;
  - `chromium_files_touched`: 419.
- **Other Google requests seen in the runtime check (not changed here):** the same in every run, with or without the fix.
  - `content-autofill.googleapis.com` (Autofill's form query, sent when the login page loads);
  - `accounts.google.com/ListAccounts`;
  - `update.googleapis.com` (component updates);
  - `clients2.google.com/time` (network time);
  - `www.google.com/async/folae`.

  These are for the traffic test, task 3.5. The Autofill query is the kind of request `#password-submission` is meant to catch.
- **Not covered:**
  - The security page v2 (behind `kBundledSecuritySettings`, off by default) still has Chromium's switch. This is the same as for task 3.2.
  - Chromium's `browser_tests` (password manager and settings WebUI tests) is not built.

### 2026-12-09: "unavailable" states in settings, for F5 (task 3.2)

Settings now say that phishing protection, translation and sync are unavailable in this version, each with a short reason, where Chromium would show a control for them. This is part of gate F5, which stays PENDING until the traffic test (task 3.5).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, container image `vietbrowser-chromium-build:369c3e23dff5`.
- **What changed in settings:**
  | Where | Before (task 3.1 build) | Now | Browser test, and its control |
  |---|---|---|---|
  | Privacy and security › Security | Safe Browsing choices (Enhanced, Standard, No protection) | "Phishing and malware protection is unavailable in this version", with the reason; the choices are hidden | `UnavailableServicesTest.SecurityPage`; `ServicesAvailableTest.SecurityPage` |
  | Privacy and security › Safety check | "Safe Browsing is off" card, a menu reminder to turn it on, and a Safe Browsing tip | an information card "Phishing protection is unavailable"; no reminder; the tip is removed and the Incognito tip stays | `UnavailableServicesTest.SafetyCheckPage`; `ServicesAvailableTest.SafetyCheckPage` |
  | Languages | "Use Google Translate" switch, and "This language is used when translating pages" under a language | "Translation is unavailable in this version", with the reason; no switch and no target-language label | `UnavailableServicesTest.LanguagesPage`; `ServicesAvailableTest.LanguagesPage` |
  | You and Google | no sync row | "Sync is unavailable in this version: your bookmarks, passwords and settings stay on this device only" | `UnavailableServicesTest.PeoplePage`; `ServicesAvailableTest.PeoplePage` |
  - Each control test makes the services available for the test (`ScopedGoogleServicesAvailableForTesting`) and checks that Chromium's own controls come back. So each check can fail, and a build that later configures a provider gets Chromium's controls without another patch.
  - The Privacy Guide needs no change: Chromium shows its Safe Browsing step only when protection is Enhanced or Standard, and VietBrowser's default (task 3.1) is off.
  - Translation in the page itself (no offer to translate a page in another language) was covered in task 3.1 by `GoogleServicesTest.TranslationIsNotOffered`.
- **How the browser decides:**
  - `fork/src/vietbrowser/browser/services/` adds `IsPhishingProtectionAvailable()` and `IsTranslationAvailable()`, which are true when a Google API key is configured, and `IsSyncAvailable()`, which is true when an OAuth client is configured. It also adds the test override.
  - `fork/src/vietbrowser/browser/settings/` (new) adds three booleans and six strings to the settings page's data.
- **Patch 0011** (`services-unavailable-states-in-settings`): 16 files, +113 −2. It changes:
  - the settings page's data source;
  - the Safety Hub card and menu reminder (C++);
  - the Security, Languages, You and Google and Safety check pages (TypeScript and templates);
  - four Safety Hub unit-test fixtures and two test targets.
- **Strings:** 8 new messages in `vietbrowser_ui_strings.grd`, each with a Vietnamese translation in `vietbrowser_ui_strings_vi.xtb`. All four pages were screenshotted in English and Vietnamese, and every new string appears in the right language.
- **Chromium's tests updated:** the four Safety Hub unit-test fixtures (`SafeBrowsingResultTest`, `SafetyHubMenuNotificationServiceTest`, `SafetyHubHatsServiceTest`, `SafetyHubHandlerTest`) test Chromium's Safe Browsing card and reminder. Without a provider, 20 of their 49 tests failed, as expected. Each fixture now holds `ScopedGoogleServicesAvailableForTesting`, and all 49 pass.
- **Problems found and fixed:**
  - **A check that could not fail.** On its first run, the control `ServicesAvailableTest.SafetyCheckPage` failed. The tests read the tips' text from the tip module's host element, and that text is always empty. So the matching check in `UnavailableServicesTest` ("no Safe Browsing tip") passed without testing anything. The tests now read the module's items, and the unavailable test also checks that the Incognito tip is present. Two other visibility checks that could not fail were removed.
  - **Double indent on the Security page.** The new row was 20 px further in than the other rows, because the Safe Browsing section and the row both added padding. Patch 0011 now sets the row's padding for both the current layout and the 2026 settings refresh.
  - **Build failures:**
    - the Lit lint requires reactive property declarations for template fields;
    - a test string ID needed `chrome/grit/branded_strings.h`.
- **Other checks on the final build:**
  | Step | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests` (host, headless Ozone) | 26 of 26 passed (8 new) | 11.3 s |
  | `unit_tests` (Safety Hub suites plus the task 3.1 set, under Xvfb in the container) | 175 of 175 passed | 11.2 s |
  | `verify.py all` | strings PASS (0 of 28,792), keys PASS (13,837 compile files, 244 shipped files, 827,401 pack resources) | 3.3 s |
  | `smoke_test.py` | 11 of 11 checks | 1.8 s |
  | `identity_check.py` | 6 of 6 checks | 11.2 s |
  | overlay unit tests | 30 of 30 passed, none skipped | 1.5 s |
  | `apply.py --check` | all patches apply | 14.7 s |
  | screenshots, 4 pages × 2 languages | checked by eye | about 12 s per language |
- **Builds for this task (all detached):**
  | Build | Result | Time | Peak memory |
  |---|---|---|---|
  | `chrome`, `vietbrowser_browser_tests`, `unit_tests`, `chromedriver` | failed: Lit lint, missing reactive property declarations | 0.3 min | 5.8 GB |
  | the same, after the fix | built, 25 steps | 0.8 min | 8.8 GB |
  | `vietbrowser_browser_tests` | failed: undeclared string ID in the test | 0.2 min | 3.8 GB |
  | the same, after the fix | built | 0.3 min | 5.3 GB |
  | `unit_tests` (Safety Hub fixtures) | built | 0.4 min | 6.0 GB |
  | `chrome`, `vietbrowser_browser_tests` (indent fix) | built, 16 steps | 0.3 min | 5.3 GB |

  The output folder is 12.8 GB.
- **Footprint:**
  - 11 patches change 43 Chromium files, +233 −45 lines;
  - 238 generated files;
  - 373 string files rebranded in place;
  - `chromium_files_touched`: 416.
- **Test setup notes:**
  - `vietbrowser_browser_tests` cannot run in the build container, because Chrome has no usable sandbox there ("No usable sandbox!"; 20 timeouts in a trial run). It runs on the host, as in task 3.1, and was not run with the sandbox off.
  - The screenshot tool sets the UI language through `LANGUAGE`, because on Linux `--lang` does not change it.
- **Open finding: password leak detection (not changed; needs a decision).**
  - On the Security page, "Warn you if a password was compromised in a data breach" is shown as on.
  - For a signed-out user, Chromium's leak check authenticates with the Google API key. With no key configured, that key is the placeholder `dummytoken` (`google_apis/default_api_keys.h`).
  - From the code (not yet confirmed at runtime): when a password is submitted, the browser still sends the check to `https://passwordsleakcheck-pa.googleapis.com/v1/leaks:lookupSingle`, with that key and a payload derived from the credential's hash. Google can be expected to reject the key, so the feature cannot work.
  - Two consequences:
    - the setting appears to be on, which the requirement `background-connections/unavailable-services-shown-as-unavailable` does not allow;
    - submitting a password contacts Google. The task 3.5 traffic test (first run plus idle) would not catch this, because it submits no password.
  - Task 3.2 names only phishing protection, translation and sync, so this is left for a decision rather than added silently.
  - **Resolved:** the owner approved a separate task, 3.7. The request was confirmed at runtime and removed; see the task 3.7 record above.
- **Not covered, and known effects:**
  - **Chromium's** `browser_tests` **is not built.** Its settings WebUI tests for the Security, Languages, You and Google and Safety check pages run without a key. They will see the "unavailable" rows, and tests that expect the Safe Browsing choices or the translate switch may fail.
  - On a Vietnamese UI, Chromium's default website languages are Vietnamese, French and English (Chromium's own default list for `vi`). This is outside task 3.2. It is noted for localization (group 4).

### 2026-12-09: Google services turned off, for F5 (task 3.1)

Builds have no Google keys, and the Google services listed in design D4 are off or hidden. This is part of gate F5, which stays PENDING until the traffic test (task 3.5).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149, container image `vietbrowser-chromium-build:369c3e23dff5`.
- **No keys in any build:**
  - `google_api_key`, `google_default_client_id` and `google_default_client_secret` are empty. They moved from `fork/config/linux-dev.gn` to `fork/src/vietbrowser/build/args.gni`, which every build config imports, so the release configs still to come inherit them. `gn args` reports them "From //vietbrowser/build/args.gni:20". The move caused no rebuild (ninja: no work to do).
  - `verify.py keys` (new, task 2.4 tooling) checks two things: no key defines in the compile files, and no Google API key, OAuth client ID or client secret in the shipped files, including every pack resource.
  - **Result:** PASS. 13,836 compile files and 244 shipped files (826,945 pack resources) were checked, in 3.3 s.
  - Two keys were compiled in even with the build arguments empty. Both were removed by patch:
    - patch 0006: the default OAuth client ID of a remote-actor feature;
    - patch 0007: the Chrome UX Report API key in DevTools.
- **What is off, and how:**
  | Service | Without keys, Chromium already… | VietBrowser adds | Browser test |
  |---|---|---|---|
  | Browser sign-in | has no OAuth client, so it cannot sign in | `signin.allowed_on_next_startup` defaults to false | `GoogleServicesTest.BrowserSignInIsOff` |
  | Sync | cannot start without sign-in | nothing | `GoogleServicesTest.SyncIsOff` |
  | Translation | cannot reach the translate service | `translate.enabled` defaults to false | `GoogleServicesTest.TranslationIsNotOffered` (French page served locally; no manual translate) |
  | Safe Browsing lookups and reporting | has no key for real-time lookups or list downloads | `safebrowsing.enabled` defaults to false; extended reporting is already off | `GoogleServicesTest.SafeBrowsingIsOff` |
  | Spelling service | keeps the enhanced spell check pref off | patch 0010: the "Use enhanced spell check" menu item appears only when an API key is configured | `GoogleServicesTest.EnhancedSpellCheckIsNotOffered` |
  | Usage statistics and crash upload | keeps both consents off | nothing | `GoogleServicesTest.UsageStatisticsAndCrashReportsAreOff` |
  | Google new-tab content | still fetches the Google bar and doodle while Google is the search engine | `kNtpOneGoogleBar` turned off; patch 0010 adds `kVietBrowserNtpDoodle` (off), which guards the doodle fetch | `NewTabPageGoogleContentTest.FetchesNothingFromGoogle`; control `NewTabPageDoodleOnTest.DoodleDownloadIsSeen` |
  | Missing-keys warning bar | shows "Google API keys are missing" at startup | patch 0009 removes it (the "unavailable" states come in task 3.2) | `MissingKeysInfoBarTest.NotShownAtStartup`, with a control that shows the bar on request |
- **Where the defaults live:** `fork/src/vietbrowser/browser/services/` (new). It provides:
  - `OverrideProfilePrefDefaults`, called by patch 0008 after every service has registered its profile preferences;
  - `OverrideFeatureDefaults`, called by patch 0008 at the end of Chromium's feature overrides.

  Both change defaults only, so a policy or a user's choice still applies.
- **Field-trial testing config off:** `args.gni` also sets `disable_fieldtrial_testing_config = true`. Development builds of Chromium otherwise turn on about 1,200 experiments that released browsers never get, and those experiments would take precedence over VietBrowser's feature defaults.
- **Sign-in finding:** Chromium's browser-test suite pretends an OAuth client exists (`SetIgnoreMissingOAuthClientForTesting`), so in tests sign-in looked allowed. Without a client the real browser cannot sign in at all. The pref default now makes sign-in off in both cases, and the test checks the pref, `kSigninAllowed` and `CanOfferSignInForPromos`.
- **Footprint:**
  - 10 patches change 27 Chromium files, +120 −43 lines. Tests are included: patch 0002 and patch 0007 now carry the test updates their changes require.
  - 238 generated files.
  - 373 string files rebranded in place.
  - `chromium_files_touched`: 400.
- **Chromium's own tests for the patched files** (unit tests run like Chromium's Linux bots: under Xvfb with a private D-Bus session and `XDG_CURRENT_DESKTOP` removed, in the build container with no network):
  | Suite | Result |
  |---|---|
  | `unit_tests`: `RemoteActorCredentialPermissionClientTest`, `NewTabPageHandlerTest`, `ShellIntegrationLinux*`, `ShellIntegrationTest`, `ChromePaths`, `RenderViewContextMenu*` | 126 of 126 passed |
  | `components_unittests`: `UserAgentUtilsTest`, `*ClientHint*` (patch 0005) | 23 of 23 passed |
  | DevTools unit tests: `CrUXManager.test.ts` (patch 0007), run in VietBrowser's headless Chrome on the host | 24 of 24 passed |
  - **Failures found and fixed:**
    - `ChromePaths.DefaultUserDataDir`, `ShellIntegrationTest.GetDesktopFileContents` and `ShellIntegrationTest.GetDirectoryFileContents` expected Chromium's folder and icon names. Patch 0002 now updates these tests to expect `vietbrowser-dev`.
    - The DevTools request tests now set a test endpoint. A new test checks that no request is made without one. **Control:** with an endpoint put back into `CrUXManager.ts`, exactly that test fails (1 failed, 23 passed).
  - **Crashes from the test setup, not from the patches:** the first run used `--ozone-platform=headless`, and 7 context-menu tests crashed in teardown. The cause:
    - with headless Ozone, Chromium's extension-shortcut listener (`GlobalAcceleratorListenerLinux`) opens a shared D-Bus connection while the test profile is destroyed;
    - this happens after the test harness has shut D-Bus down;
    - the next test in the same process then crashes.

    The evidence:
    - each crashing test passes alone (3 of 3 runs);
    - gdb shows where the connection is opened;
    - under X11, Ozone provides its own listener, and all tests pass.

    None of the patches touch this code.
  - **Not affected:** `TestingProfile` does not use the function patch 0008 hooks, so Chromium's unit tests do not see VietBrowser's pref defaults. Real profiles do.
- **Other checks on the final build:**
  | Step | Result | Time |
  |---|---|---|
  | `vietbrowser_browser_tests` | 18 of 18 passed (10 new) | 4.9 s |
  | `verify.py all` | strings PASS (0 of 28,776), keys PASS | 3.3 s |
  | `smoke_test.py` | 11 of 11 checks | 1.6 s |
  | `identity_check.py` | 6 of 6 checks | 11.1 s |
  | overlay unit tests | 30 of 30 passed, none skipped | 1.8 s |
  | `unit_tests` (patched components, under Xvfb) | 126 of 126 passed | 9.6 s |
  | `components_unittests` | 23 of 23 passed | 0.9 s |
  | DevTools `CrUXManager.test.ts` | 24 of 24 passed | 6.4 s |
- **Builds for this task (all detached):**
  | Build | Result | Time | Peak memory |
  |---|---|---|---|
  | `chrome`, `chromedriver`, `vietbrowser_browser_tests`, `unit_tests`, `components_unittests` | failed: two compile errors in the new browser test | 4.4 min | 23.8 GB |
  | the same, after the fix | built | 15.1 min | 19.7 GB |
  | sign-in default fix | built | 0.5 min | |
  | `unit_tests` (patch 0002 tests) | built | 0.5 min | 6.1 GB |
  | DevTools `test:unittests`, then `test:run` | built | 0.3 + 0.1 min | 5.1 GB |
  | DevTools control build and restore (with `chrome`) | built | 0.5 + 0.6 min | 6.9 GB |
  | `vietbrowser_browser_tests`, `chromedriver` | built | 0.1 min | 3.2 GB |
  | `chrome` after the key arguments moved | no work to do | 0.1 min | 3.1 GB |

  The output folder is 12.8 GB.
- **Test setup notes:**
  - DevTools' test runner finds the Chromium checkout's output folder. Its ES modules still need `node_modules` beside the generated files, so the run used a symlink inside `out/linux-dev/gen/third_party/devtools-frontend/src/`; nothing in the source tree changed.
  - The runner ran on the host with the checkout's Node and a `python3` stand-in for `vpython3`. Chrome has no usable sandbox inside the container, and the tests were not run with the sandbox off.
- **Not covered, and known effects:**
  - **Chromium's** `browser_tests` **is not built.** Two consequences:
    - the update to `spelling_menu_observer_browsertest.cc` in patch 0010 (it now sets a test API key) is unverified;
    - browser tests that assume Safe Browsing is on by default may fail.
  - **DevTools:** field data in the Performance panel is unavailable. DevTools' end-to-end field-data tests, which map the CrUX host to a local server, will fail by design. DevTools' page policy still allows connections to the CrUX host, but no request is made.
  - **Later tasks:**
    - "unavailable" states in settings: task 3.2;
    - signing in on a Google website: task 3.3;
    - component and other background downloads, which both browsers still make at startup: task 3.5, gate F5.

### 2026-12-09: gate F2, overlay build and smoke test (task 2.6)

Gate F2 PASSED on Linux: the branded build from `fork/` builds and passes the smoke test. Windows and macOS have their own gates (F6, F7, DEFERRED).

- **Host:** Ubuntu 22.04.5 (Linux 6.8), Chromium 156.0.8078.149. Built in the container image `vietbrowser-chromium-build:369c3e23dff5`; the browser runs on the host with Chromium's headless Ozone platform and the sandbox on.
- **Overlay:** `apply.py --check` on the checkout finds nothing to change: all 5 patches applied, 0 files to write.
- **Footprint:**
  - 5 patches change 10 Chromium files, +33 −16 lines:
    - 0001 build hook;
    - 0002 user-data folder and desktop names;
    - 0003 resource registration;
    - 0004 about-page version;
    - 0005 client hints brand.
  - 238 generated files beside Chromium's (logos, BRANDING, product-string catalogs).
  - 373 Chromium string files rebranded in place by `apply.py` (49 `.grd`/`.grdp`, 324 `.xtb`).
  - `chromium_files_touched`: 383.
  - No Chromium file is replaced by hand.
- **Smoke test:** `fork/scripts/smoke_test.py --target linux-dev` (new) covers `platform-support/release-platforms#smoke-test-on-each-release-platform` in its Linux form. It drives the browser through ChromeDriver with the W3C WebDriver protocol, using only the Python standard library.
  - **start:** a new temporary profile and home folder;
  - **https:** a page from a local HTTPS server over TLS 1.3. The certificate was made for the run and accepted by its public key only. The test also checks the title, `location.protocol` and the brands `Not:A-Brand, Chromium, VietBrowser`;
  - **tab:** a second tab loads its page in the same browser window;
  - **window:** a second window loads its page, in a different window (DevTools `Browser.getWindowForTarget`: two window IDs for three tabs);
  - **quit:** every process of the profile has exited, and the browser's log shows no crash.
  - **Result:** 11 of 11 checks, in 1.7 s (steps 0.46, 0.19, 0.03, 0.10 and 0.27 s).
- **The checks can fail:**
  - against the stock Chromium build, the smoke test fails with exit 1 at "the browser is VietBrowser" (brands `Not:A-Brand, Chromium`);
  - with a renderer crashed on purpose (`chrome://crash`), the crash check fails ("Received signal 11, tab crashed");
  - after the failed run, no browser process of its profile was left.
- **Expected log noise:** without a display, the GPU process logs EGL and ANGLE initialization errors and falls back to software rendering. These are not crashes.
- **Full Linux sequence, run once from the current overlay:**
  | Step | Result | Time |
  |---|---|---|
  | `apply.py --check` | nothing to change | 14.6 s |
  | build of `chrome`, `chromedriver` and `vietbrowser_browser_tests` | up to date | 11.5 s |
  | `vietbrowser_browser_tests` | 8 of 8 passed | 2.5 s |
  | `verify.py strings` | PASS, 0 of 28,776 strings | 0.3 s |
  | `identity_check.py` | 6 of 6 checks | 11.0 s |
  | `smoke_test.py` | 11 of 11 checks | 1.7 s |
  | overlay unit tests | 24 of 24 passed, none skipped | 1.9 s |
- **First** `chromedriver` **build:** 109 steps, 0.3 min, run detached. Most of its code was already built for the browser tests.
- **Not covered by this gate:**
  - the Windows and macOS builds and their smoke tests (F6, F7, task 7.5);
  - release signing (F8);
  - background connections (task 3.5): both browsers still fetch Chromium components at startup.

### 2026-12-09: string audit, for F2 (task 2.4)

- **Check:** `fork/scripts/verify.py strings`, the start of release verification (design D10).
  - It reads every string of the English and Vietnamese locale packs (`out/linux-dev/locales/{en-US,vi}.pak`) and names each one from grit's generated headers.
  - A string fails if it says "Google Chrome", "Chrome" or "Chromium", unless `fork/string-audit.json` allows it.
  - Exceptions, each with a reason:
    - 8 phrases: Chrome Web Store and its Vietnamese name, the Chrome Extensions and Chrome Web Store skill, Chrome Root Store and Chrome Root Program, Chrome Apps, Chrome Enterprise, Chrome Dino, and the Chromium open-source attribution;
    - 5 messages: the copyright line, the company name, the two license lines and VietBrowser's own "based on Chromium" version line.
- **First run on the branded build of task 2.2:** failed with 830 strings. These came from Chromium's general catalogs (`generated_resources.grd`, `components_strings.grd`, `privacy_sandbox_strings.grd`, `extensions_strings.grd`), which the branding arguments don't select.
- **Fix:** `apply.py` now rebrands those 4 catalogs where they are, from Chromium's committed files (see `fork/branding/README.md`):
  - 548 of 18,741 messages had their English changed, in 49 `.grd`/`.grdp` files;
  - their translations were added under the new IDs, and translations of unchanged messages that named Chrome were rebranded, in 324 `.xtb` files;
  - the product-string catalogs now use the same rules, so their Vietnamese translations that said "Chrome" now say "VietBrowser".
- **Footprint:** 5 patches, 10 patched files, +33 −16 lines. Counting the 373 string files rebranded in place, 383 Chromium files differ from Chromium's (`chromium_files_touched` now counts all three kinds). The rebranded files are regenerated by `apply.py`, never edited by hand.
- **Timings:**
  - apply, which regenerates every catalog with grit: 15 s;
  - incremental build of `chrome` and `vietbrowser_browser_tests`: 234 steps, 0.6 min, 3.1 GB peak;
  - audit: 0.26 s.
- **Result:**
  - on the branded build: `PASS strings: 28776 strings in en-US, vi: 0 name the product as Google Chrome, Chrome or Chromium`, exit 0;
  - when a test catalog contains a planted "Google Chrome" string: exit 1, with the one planted string reported. `fork/scripts/tests/test_verify.py` covers this twice:
    - with small packs it writes itself;
    - with a copy of the build's `vi.pak` whose `IDS_PRODUCT_NAME` text was changed to "Trình duyệt Google Chrome" and written back with Chromium's own pack writer.
  - The same file also checks the store-name exception, attribution allowed only in the listed messages, an exception without a reason (exit 2) and a missing language (exit 2). Its pack reader matches Chromium's writer, aliases included. 21 of 21 overlay tests passed; none skipped.
- **Regression check after rebranding:**
  - `vietbrowser_browser_tests`: all passed (6 s);
  - `identity_check.py`: all 6 checks passed (11 s).

### 2026-12-09: identification sent to websites and the Linux development label, for F2 (tasks 2.3, 2.5)

- **Changes:**
  - patch 0005 (`components/embedder_support/user_agent_utils.cc`, one statement) lists "VietBrowser" in the client hints brands;
  - on Linux the about page's build type reads "Linux development build, not for general use" ("bản dựng phát triển cho Linux, không dành cho sử dụng chung"). This is VietBrowser's own code and needs no new patch.
- **Footprint:** 5 patches, 10 Chromium files patched, +33 −16 lines.
- **Build:** incremental, 235 steps in 0.4 min, after a first attempt stopped on a compile error in the patch (0.1 min).
- **Browser tests:** `vietbrowser_browser_tests`, 8 of 8 passed. New in this run:
  - `UserAgentTest.UserAgentIsChromesReducedFormat`: `browser-identity/identification-sent-to-websites#page-reads-the-user-agent`;
  - `UserAgentTest.BrandsListVietBrowserAndChromium`, which reads `navigator.userAgentData.brands` and captures `Sec-CH-UA` at the test server: `#page-reads-the-client-hints-brands`;
  - `AboutPageTest.LinuxBuildSaysItIsNotForGeneralUse`: `platform-support/linux-development-builds#linux-build-identifies-itself`.
- **Live check through DevTools, with a local server capturing headers:**
  - `Sec-CH-UA: "Not:A-Brand";v="8", "Chromium";v="156", "VietBrowser";v="156"`;
  - user agent `Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) HeadlessChrome/156.0.0.0 Safari/537.36` ("HeadlessChrome" only in headless mode; the browser test, which runs with a window, sees `Chrome/156.0.0.0`);
  - about page: "Version 0.1.0 (Linux development build, not for general use), based on Chromium 156.0.8078.149 (x86_64)".

### 2026-12-09: branding for F2 (task 2.2)

Part of gate F2. The gate itself stays PENDING until the ChromeDriver smoke test (task 2.6).

- **Mechanism:** `fork/scripts/apply.py` applies 4 patches and generates 238 branding files beside Chromium's own: logos and BRANDING under `chrome/app/theme/vietbrowser/`, and product-string catalogs with every translation. The build selects them with Chromium's `branding_path_component` and `branding_path_product` arguments. See `fork/branding/README.md`.
- **Footprint:** 4 patches, 9 Chromium files patched, +29 −12 lines; no Chromium file is replaced. Applying again changes nothing. A fresh apply on reverted files gives the same diff.
- **Build:**
  - `chrome` and `vietbrowser_browser_tests`, incremental after F1: 9.7 min, 21.5 GB peak, out directory 8.9 GB. It stopped on a compile error in a test file.
  - After the fix, the remaining 9 steps took 0.6 min.
  - A resource-only build before it (string catalogs and packs) took 2.3 min.
- **Browser tests:** `vietbrowser_browser_tests --ozone-platform=headless` on the host, 5 of 5 passed in 3 s:
  - `AboutPageTest.ShowsNameLogoBasedOnChromiumAndCredits`, `AboutPageTest.ShowsTheVietBrowserLogo`, `IdentityTest.ProductNameIsVietBrowser`: `browser-identity/product-name-in-the-user-interface#about-page`;
  - `AboutPageTest.ShowsBothVersionsAndTheBuildType`: `browser-identity/version-information#versions-on-the-about-page`;
  - `IdentityTest.LinuxIdentifiersAreVietBrowsers`: the desktop file, window class, icon name and default user-data folder.
- **Beside a stock Chromium:** `fork/scripts/identity_check.py` passed (all 6 checks), covering `browser-identity/separate-application-identity#installed-beside-google-chrome` (Linux form). In a temporary home folder:
  - the stock Chromium 156.0.8078.149 build (`$VB_CHROMIUM_ROOT/stock-chromium-156.0.8078.149/`, a copy of the F1 build) created `~/.config/chromium`, with 135 files;
  - VietBrowser then created its own new profile in `~/.config/vietbrowser-dev`, and the stock profile was unchanged;
  - `--version` reports `Chromium 156.0.8078.149` and `VietBrowser 156.0.8078.149`.
- **About page, checked through DevTools in both languages:**
  - "Version 0.1.0 (development build), based on Chromium 156.0.8078.149 (x86_64)";
  - "Phiên bản 0.1.0 (bản dựng phát triển), dựa trên Chromium 156.0.8078.149 (x86_64)";
  - Chromium attribution and the open-source credits link are kept.
- **Placeholders:** the logo, the publisher name and the macOS bundle ID (`test.vietbrowser.dev`) are development placeholders until decision (b) and the owner's artwork. VietBrowser's version 0.1.0 is assumed. The macOS icon sources stay Chromium's until task 7.2.
- **Found for later tasks:**
  - The branded English and Vietnamese packs still contain "Chrome" in about 374 strings, from catalogs that Chromium does not brand. Fixed in task 2.4 (string audit, record above).
  - Both browsers fetched Chromium components (for example CertificateRevocation and Crowd Deny) within seconds of starting. This is task 3.5 (background connections).

### 2026-12-09: gate F1, vanilla Chromium build (task 1.3)

**Status: PASSED.**

- **Build:** `fork/scripts/build.py linux-dev chrome --jobs 22` in the build container, with `fork/config/linux-dev.gn`: release build, no debug symbols, no Google API keys or OAuth client IDs, open codecs only, Widevine off. `gn gen` made 36,434 targets with no unused-argument warnings.
- **Build time:** 1 h 52.5 min of wall time, in two runs on 24 cores, 22 jobs:
  - run 1, attached to the session: 56.9 min, stopped on purpose at step 34,419 of 63,485 so the build could survive the end of the session;
  - run 2, a detached container (`build.py --detach`): 55.6 min for the remaining 22,922 steps, ending with the link of `chrome`, exit code 0.
  The incremental restart re-planned the remaining steps, so the two runs are not exactly one uninterrupted build; an uninterrupted build is expected to take about the same time.
- **Peak memory of the build container:** 23.3 GB in run 1 (sampled every 10 s with `docker stats`), 23.2 GB in run 2 (cgroup `memory.peak`), of 62.7 GB.
- **Disk:** `out/linux-dev` 7.9 GB; checkout plus output and caches 37.1 GB; 476 GB free afterwards (floor: 60 GB).
- **Opens a test page:** `fork/scripts/headless_check.py out/linux-dev`, run on the host with the sandbox on: `chrome --version` prints "Chromium 156.0.8078.149"; `--headless --dump-dom` of a page served from 127.0.0.1 returns the DOM with the marker its script writes; exit code 0.
- **Finding, sandbox in the container:** inside the build container the browser stops with "No usable sandbox", because Docker's default seccomp profile blocks the user namespaces Chromium's sandbox uses. The check therefore ran on the host (Ubuntu 22.04, `kernel.apparmor_restrict_unprivileged_userns = 0`). Tests that start the browser inside the container, such as the traffic test (task 3.5, design D7), need a decision: a seccomp profile that allows the sandbox, or `--no-sandbox` for that test only.
- **Evidence files** (on the build host, outside the repository): `$VB_CHROMIUM_ROOT/logs/f1-run1-attached.json`, `$VB_CHROMIUM_ROOT/logs/vb-build-linux-dev-1796809242.json` and `.log`.

### 2026-12-09: checkout for F1 (task 1.2)

- **Pin:** `fork/chromium.version`: Chromium 156.0.8078.149, branch 8078, Chrome Extended Stable (released 2026-12-08), commit `9f3bdf990179fe1c34dbeb23fef51d8b854c6410`.
- **Checkout:** `fork/scripts/sync.py` in the build container (`tools/chromium-build/Dockerfile`, image `vietbrowser-chromium-build:369c3e23dff5`, 3.9 GB): `gclient sync --nohooks --no-history -D`, then `gclient runhooks`. Wall time 10 min 30 s.
- **Result:** `src/chrome/VERSION` is 156.0.8078.149, matching the pin; `src` HEAD is the pinned commit, with a history of one commit (no history fetched).
- **Disk:** checkout 29.1 GB (`src` 29 GB, container home with depot_tools and vpython caches 1.4 GB); 484 GB free afterwards (floor: 60 GB).
- **Host:** Ubuntu 22.04, 24 cores, 62 GB RAM.
