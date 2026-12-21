# Tasks

**Status tags** (as in `establish-chromium-fork`):
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or change the project does not have yet. A deferred task is never reported as passed.

**Evidence:**
- A scenario counts as verified only by a test, or a recorded manual procedure, run on the platform it names.
- Tests carry `covers: <capability>/<requirement-slug>#<scenario-slug>` comments.
- Results and timings of every build, test and manual run go in `docs/architecture/fork-gates.md`, under a heading for this change, newest first.
- Linux is the development platform. The Windows 11 VM is the Windows platform. macOS is out of scope (design, Non-Goals).

## 1. The address mapping

- [x] 1.1 `READY` Add `//vietbrowser/common/addresses` (D2): `ToShown`, `ToShownText`, `ShownOffset`, `TypedToInternal`, `ToInternalURL`, and the table of own short names (`health`, `summary`), depending only on `//base` and `//url`. Verify with unit tests in `vietbrowser_unittests`:
  - the scheme both ways, keeping host, port, path, query and fragment, with mixed case;
  - the short names both ways, and `chrome://vietbrowser-health` shown as `vietbrowser://health`;
  - unknown hosts passed through; addresses that are not built-in unchanged (`https:`, `file:`, `about:blank`, `devtools:`, `view-source:`);
  - `vietbrowser:settings` without slashes;
  - positions in a shown address (`ShownOffset`);
  - `gn check out/linux-dev "//vietbrowser/*"` passes.
  - The check that the short names are not among `chrome::ChromeURLHosts()` is a browser test (D8), in task 2.4.

## 2. Addresses in the address bar

- [x] 2.1 `BLOCKED: 1.1` Start patch `0045-identity-vietbrowser-addresses.patch` with the URL fixer and the scheme classifier (D3), so that typed `vietbrowser://` addresses open. Verify with browser tests:
  - `builtin-page-addresses/typing-a-vietbrowser-address#typed-address`, `#older-forms` and `#unknown-page` (no request to the search engine: the test's search engine URL is never loaded);
  - the patch applies with `fork/scripts/apply.py --check`, every other patch still checks on its own, and the patch is listed in `fork/patches/series`.
- [x] 2.2 `BLOCKED: 2.1` Show and copy `vietbrowser://` (D3: the location bar delegate and `AdjustTextForCopy`), and search the omnibox for other comparisons of its shown text with `chrome://`, listing each place found in the patch description. Verify with browser tests:
  - `builtin-page-addresses/vietbrowser-address-in-the-address-bar#settings`, `#what-a-screen-reader-is-given` (the accessible value) and `#other-pages`;
  - `builtin-page-addresses/copying-a-vietbrowser-address#copy-and-paste`;
  - the security chip still reads "VietBrowser" beside `vietbrowser://settings`, and paste-and-go of `vietbrowser://history` opens History.
- [x] 2.3 `BLOCKED: 2.1` List built-in suggestions as `vietbrowser://` (D3: `GetBuiltinURLs`, and the pass over the controller's results). Verify with browser tests:
  - `builtin-page-addresses/suggestions-with-vietbrowser-addresses#partial-address`;
  - typing the older form `chrome://sett` gives suggestions that read `vietbrowser://settings`, and the one chosen opens Settings. (Planned as a history suggestion after visiting Settings; found while applying that Chromium keeps `chrome://` pages out of history, `CanAddURLToHistory`, so there is none to read.)
- [x] 2.4 `BLOCKED: 2.2, 2.3` Use the short names of VietBrowser's own pages everywhere the address bar shows, takes or suggests an address. Verify with browser tests:
  - `builtin-page-addresses/short-names-for-vietbrowsers-own-pages#health-page` (through "Xem chi tiết"), `#typed-short-name` and `#chromium-address-of-an-own-page`;
  - `vietbrowser://summary` opens the page summary, which then shows that address;
  - the short names are not among `chrome::ChromeURLHosts()` (D8);
  - the Health and AI panel tests still pass (`Health*`, `AiPanel*`, `AiAgent*`).
- [x] 2.5 `BLOCKED: 2.1` Add "vietbrowser" to the external protocol handler's denied schemes (D3). Verify with browser tests on a local test page:
  - `builtin-page-addresses/not-opened-from-websites#link-on-a-website` and `#script-on-a-website`: the tab stays on the test page, and no external protocol dialog is shown (the dialog's test observer sees none).
- [x] 2.6 `BLOCKED: 2.2` Check that pages keep their addresses inside the browser. Verify with browser tests:
  - `builtin-page-addresses/built-in-pages-keep-their-addresses-inside-the-browser#extension-reads-the-address`, with a local test extension that has the "tabs" permission;
  - `#policy-that-blocks-a-page`, with the `URLBlocklist` policy set to `chrome://settings`.
- [x] 2.7 `BLOCKED: 2.4` Update the documents that name built-in addresses: `docs/help/health.en.md` and `.vi.md` (`vietbrowser://health`), `docs/help/ai-agent.en.md` and `.vi.md`, and `docs/quality/manual-tests.md`. Verify that no help page names a `chrome://` address, and that every relative link of the changed documents resolves.

## 3. Addresses in the interface text

- [x] 3.1 `READY` Add the rebrand rule and the audit rule of D4: `chrome://` becomes `vietbrowser://` in message text outside `href` and `src`, in English and in the shipped translations; `verify.py strings` fails on a visible `chrome://`. Verify:
  - tests in `fork/scripts/tests` for both rules: text rewritten, link targets kept, a planted visible `chrome://` caught;
  - `verify.py strings --target linux-dev` passes, and the 8 strings found on 2026-12-21 read `vietbrowser://` in both languages;
  - `builtin-page-addresses/vietbrowser-addresses-in-the-interface-text#text-naming-an-address` and `#string-audit-before-release`;
  - `#link-inside-a-text`, with a browser test that follows the link inside a text from the page that offers it. (Planned with "check your extensions", `IDS_EXTENSIONS_PROMO_*`; found while applying that only Google's New Tab Page promo slot shows those messages and no code in this build uses them. The test follows the link "vietbrowser://chrome-urls" on the page shown when debug pages are off, `IDS_INTERNAL_DEBUG_PAGES_DISABLED_BODY`, one of the 8 strings.)
  - The rebrand reads a message's text only, never its description: a description holding ">" ("tab -> page info") had ended the opening tag early (`MESSAGE_RE`); no visible text or message ID changed.

## 4. The program file name

- [x] 4.1 `READY` Add patch `0046-identity-program-file-name.patch` (D5): the output name, the two process name constants, the installer's constants and `chrome.release`, the version resource's original file name, and the launchers. Run the fixed search of D5 and record each remaining `chrome.exe` or `"chrome"` program reference, with its reason, in the patch description. Add `verify.py program` (D6) with its tests. Verify:
  - `verify.py program` passes on `out/linux-dev` and `out/win-dev`;
  - the Windows build's `vietbrowser.exe` gives `vietbrowser.exe` as its original file name;
  - the patch applies with `apply.py --check`, and both builds succeed.
  - Found while applying:
    - Windows reads a program's Start menu tile from `<program>.VisualElementsManifest.xml`, so setup's `kVisualElementsManifest` becomes `vietbrowser.VisualElementsManifest.xml`;
    - `build/win/reorder-imports.py` named `chrome.exe` itself; it gets a `--name` option (default `chrome.exe`), which `chrome/BUILD.gn` passes;
    - GN checks that the Linux installer's inputs are built, so `chrome/installer/linux/BUILD.gn` names the new file. The package scripts, which the fork neither brands nor builds, are not changed (listed in the patch);
    - the search is `git grep` (there is no `rg` on the build host);
    - `verify.py program` also checks the description and product name the Windows properties show (`program-file-name#new-installation`).
- [x] 4.2 `BLOCKED: 4.1` Change our tools to the new file name (D6): `verify.py`, `desktop_image.py`, `smoke_test.py`, `headless_check.py`, `traffic_test.py`, `winvm.py`, the desktop image's `Dockerfile` and `start.sh`, the Windows guest scripts, and every other place the D6 search finds. Update `tools/vietbrowser-desktop/README.md`, `docs/development/fork-maintenance.md` (the two patches in the rebase checklist) and the tester instructions of `add-windows-macos-dev-packages` (uninstall first, keeping data). Verify:
  - the script tests (`fork/scripts/tests`) pass;
  - the search of D6 finds no tool that runs `chrome` or `chrome.exe`;
  - `smoke_test.py` passes on Linux.
  - Done: 22 scripts, guest scripts and image files, and their tests. `fork-maintenance.md` asks for both patches' searches again at each rebase. The tester instructions of `add-windows-macos-dev-packages` are not written yet (its task 4.1), so its design D6 and task 4.1 now carry the step. Left as they are: the ninja target `chrome`, the source path `chrome/VERSION`, the WebDriver capability `"browserName": "chrome"`, ChromeDriver's own log text, and a dated record in `docs/product/capability-map.md`.
- [x] 4.3 `BLOCKED: 4.2` Rebuild the desktop image and check the Linux program. Verify:
  - `program-file-name/program-file-on-linux#process-list` and `#desktop-image`: the smoke test checks `/opt/vietbrowser/vietbrowser`, no file named `chrome`, and the names from `ps -o comm=`;
  - `program-file-name/the-profile-survives-the-new-program-name#desktop-image-with-a-kept-profile`: a container of the previous image adds a bookmark to a volume, and a container of the new image shows it;
  - `agent_connector_check.py --docker` still passes.
  - Done: `desktop_image.py smoke` checks the program file, the files named `chrome` and the processes' names (all 10 browser processes are named `vietbrowser`, none `chrome`). The new command `desktop_image.py profile --old IMAGE --new IMAGE` runs `desktop_profile_check.py` in a container of each image on one volume: the image before the rename (`/opt/vietbrowser/chrome`) adds a bookmark, the new image (`/opt/vietbrowser/vietbrowser`) finds it. Both connector checks pass, on the build and with `--docker`.
- [x] 4.4 `BLOCKED: 4.2` Check the Windows program on the Windows 11 VM, with a guest script that installs the package. Verify:
  - `program-file-name/program-file-on-windows#new-installation` and `#task-manager` (`Get-Process`: `vietbrowser` only);
  - `program-file-name/windows-shortcuts-and-registrations-use-the-program-file#shortcuts`, `#default-browser`, `#run-dialog` (`App Paths`, and `Start-Process vietbrowser`) and `#uninstall-entry`;
  - `program-file-name/the-profile-survives-the-new-program-name#windows-development-build-installed-before-the-rename`: the previous build installed, a bookmark and an extension added, uninstalled keeping data, the new build installed, both still there;
  - `smoke-test.ps1` passes.
  - Done: `winvm.py program-name --previous INSTALLER` runs `tools/windows-vm/guest/program-name-check.ps1`; its 14 checks pass, and so does `smoke-test.ps1`. The desktop image's `desktop_profile_check.py` became `profile_carryover_check.py`, for both. The default-browser check runs the registered command with a link, because Windows 11 lets only the user choose the default browser.
  - Found while applying:
    - started with administrator rights, the browser starts a copy of itself without them and exits (`MaybeAutoDeElevate`), and Windows does not use a user's own App Paths entries for such a program. The check runs as the user's ordinary programs do: `winvm.py` jobs can now run in the desktop session without the rights;
    - an extension loaded through DevTools or `--load-extension` is gone at the next start, so the check uses "Load unpacked" as a user does. Chromium opens the folder dialog from a utility process, and UI Automation shows its "Folder:" box and buttons without their actions, so `fill-folder-dialog.ps1` fills them with Windows messages;
    - the Windows installation still carries Chromium's names: the folder and profile `%LOCALAPPDATA%\Chromium\…`, the publisher "The Chromium Authors" in Installed apps, and the registration keys `ChromiumHTM.…` and `Chromium.…`. They are not in this change; the owner can decide on them in 5.2;
    - QEMU crashed once during a run (exit 139, a segfault in `qemu-system-x86_64`). The VM was restarted and the check run again.

## 5. Integration

- [x] 5.1 `BLOCKED: 2.7, 3.1, 4.3, 4.4` Run the full checks on the final tree. Verify:
  - all of `vietbrowser_browser_tests` and `vietbrowser_unittests` on Linux, and on the Windows 11 VM;
  - `verify.py strings`, `program`, `keys` and `brand`, and `gn check`;
  - every scenario of the two specs named by a `covers:` comment;
  - `openspec validate rebrand-addresses-and-program-name --strict`;
  - the patch footprint (patches, files, lines) and every result and timing recorded in `docs/architecture/fork-gates.md`.
  - Done: the record "2026-12-21: VietBrowser addresses and the program file name" in `fork-gates.md`. Linux: 258 of 258 unit tests (0.6 s), and the browser suite's 405 results all passed, none retried (184 s). Windows 11 VM: 249 of 249 unit tests (job 32 s), and the browser suite's 401 results all passed, none retried (800 s). `gn check` passed on Linux (9 groups) and Windows (10 groups). `verify.py strings`, `program`, `keys` and `brand` passed on `linux-dev`; on `win-dev`, `strings` and `program` passed. All 28 scenarios are named by `covers:` comments, and the change validates. Footprint: 44 patches, 161 patched files, +1,829 −166 lines.
  - Found while applying: the Windows suite failed `AddressesTest.CopyAndPaste` at first. The address bar reads the clipboard asynchronously, and the test now waits for the text. `verify.py keys` and `brand` don't run through on `win-dev` outputs: `keys` expects `brotli` in the output folder, which a cross build puts in `clang_x64/`, and `brand` looks for a Linux file. Both checks were Linux-only before this change, and they are left as they are. QEMU crashed twice during this task (exit 139); each time the VM was restarted and the run repeated.
- [ ] 5.2 `BLOCKED: 5.1` `OWNER` The owner tries the new addresses and the program name in the desktop image and on Windows, and answers the design's open questions (other places that show addresses, and the helper files). Verify that the answers and their date are in this change's design.
