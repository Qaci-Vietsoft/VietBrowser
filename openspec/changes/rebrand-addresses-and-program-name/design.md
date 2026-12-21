# Design

## Context

See proposal.md for why. Current state, read from the checkout (Chromium 156.0.8078.149) and the build on 2026-12-21:

- **Strings** already say VietBrowser: `verify.py strings` finds no string naming the product as Chrome in 14,585 strings per language. 12 strings per language contain `chrome://`: 8 show it as text, 4 only inside a link's `href`.
- **Built-in pages** use the `chrome` scheme (`content::kChromeUIScheme`). Chromium already treats typed `about:` as `chrome:` (`url_formatter::FixupURL`). Its omnibox asks its client for the scheme name it shows in built-in suggestions (`AutocompleteProviderClient::GetEmbedderRepresentationOfAboutScheme`, today "chrome"). The display text of the address bar passes through `ChromeLocationBarModelDelegate::FormattedStringWithEquivalentMeaning`. Copying goes through `omnibox::AdjustTextForCopy` (`omnibox_text_util.cc`). Unknown schemes that a page requests go to `ExternalProtocolHandler`, which has a list of denied schemes (`kDeniedSchemes`).
- **VietBrowser's own pages** have hosts with a "vietbrowser-" prefix, so that they never clash with a Chromium host: `vietbrowser-health` (page), `vietbrowser-health.top-chrome` (the panel, never shown in the address bar), `vietbrowser-summary`, `vietbrowser-new-tab` (the new tab page, whose address the address bar hides).
- **The program** is the `chrome` ninja target. `chrome/BUILD.gn` sets its output name to `chrome` (Windows: `initialexe/chrome`, then copied). `chrome/common/chrome_constants.cc` names it in `kBrowserProcessExecutableName` and `kHelperProcessExecutableName`. The Windows installer names `chrome.exe`, `new_chrome.exe` and `old_chrome.exe` in `chrome/installer/util/util_constants.*`, and lists the files it packs in `chrome/installer/mini_installer/chrome.release`. About 30 files under `chrome/installer`, `chrome/app` and `chrome/browser/win` mention `chrome.exe`, most through those constants.
- **The version resource** of the Windows program already says "VietBrowser" (description and product, from `chrome/app/theme/vietbrowser/BRANDING`), but its original file name is `chrome.exe`.
- **Our tools** name the program in about 40 places: `fork/scripts/*.py` and their tests, `tools/vietbrowser-desktop/Dockerfile` and `start.sh`, and the Windows guest scripts in `tools/windows-vm/guest/`.

## Goals / Non-Goals

**Goals:**
- One place, in the overlay, that knows how a built-in address is shown and how a shown address maps back, used by every hook.
- Small hooks in Chromium, each a call into the overlay, so that a rebase meets short conflicts.
- The program renamed through Chromium's own constants, not by renaming files after the build.

**Non-Goals:**
- Changing the `chrome` scheme inside the browser, or WebUI hosts. Extensions, policies, history, bookmarks, sync and Chromium's own code keep `chrome://`.
- Renaming helper files (D7).
- Addresses shown as text outside the address bar and its suggestions: history and bookmark lists, tab hover cards, page info, downloads, and the lists of developer pages (`chrome://chrome-urls`, the `*-internals` pages). See Open Questions.
- `devtools://` and `view-source:` addresses: they are shown as today.
- macOS: its program already has the product's name, and macOS builds are deferred.

## Decisions

### D1. A display and input alias, not a new scheme

`vietbrowser://` is never a real URL in the browser. It is turned into `chrome://` when typed or pasted, and `chrome://` is turned into `vietbrowser://` when shown or copied.

- **Why:** Registering `vietbrowser` as a WebUI scheme would make two addresses for every page. Policies, extensions, history and Chromium's own checks (`url.SchemeIs(content::kChromeUIScheme)`, in hundreds of places) would have to know both. Edge and Brave use the same alias approach.
- **Alternative rejected:** renaming the scheme in Chromium. It means thousands of changes on every rebase, and extensions that read tab addresses would break.

### D2. The overlay owns the mapping

`//vietbrowser/common/addresses` (`addresses.h/.cc`, depending only on `//base` and `//url`) gives:
- `ToShown(const GURL&) -> std::u16string`, and `ToShownText(std::u16string_view)` for text that is already formatted;
- `ShownOffset(text, offset)`, which moves a position in a `chrome://` text to the same place in its shown text, for the omnibox's highlighting of matched letters;
- `TypedToInternal(std::string_view typed)`, used by the URL fixer: the `chrome://` address for typed `vietbrowser:` text, or for a short own name typed after `chrome:` or `about:`; nothing for any other text, which Chromium fixes up as before;
- `ToInternalURL(const GURL&)`, which turns `chrome://health` into `chrome://vietbrowser-health`, for suggestions;
- `OwnPages()`, the table of VietBrowser's own short names: `health` ↔ `vietbrowser-health`, `summary` ↔ `vietbrowser-summary`.

Rules:
- the scheme is matched without regard to case;
- host, port, path, query and fragment are kept;
- a host in the table is swapped both ways;
- any other host passes through, so `vietbrowser://no-such-page` reaches Chromium's "not found" page as `chrome://no-such-page` does;
- a `chrome://` address whose host is a long own name (`chrome://vietbrowser-health`) is shown with the short one.

Because it depends only on `//base` and `//url`, components such as `//components/url_formatter` and `//components/omnibox` can depend on it without a layering problem. `gn check` confirms the dependencies.

### D3. The hooks

One new patch, `0045-identity-vietbrowser-addresses.patch`:

| Where | What it does |
|---|---|
| `components/url_formatter/url_fixer.cc` (`FixupURL`, `SegmentURL`) | Treats `vietbrowser:` as it treats `about:`: rebuilds it as `chrome:`, mapping a short own name to its host. This covers the address bar, the bookmark editor, the startup pages in Settings and command-line addresses. |
| `chrome/browser/autocomplete/chrome_autocomplete_scheme_classifier.cc` | Classifies `vietbrowser` as a URL. Without this, the address bar would search for `vietbrowser://settings`. |
| `chrome/browser/ui/toolbar/chrome_location_bar_model_delegate.cc` | `FormattedStringWithEquivalentMeaning` passes the shown text through `ToShownText`. It is used for both the resting and the editing text, and the accessible value follows it. |
| `components/omnibox/browser/omnibox_text_util.cc` (`AdjustTextForCopy`) | The copied URL text goes through `ToShown`, so the clipboard holds `vietbrowser://…`. |
| `chrome/browser/autocomplete/chrome_autocomplete_provider_client.cc` | `GetBuiltinURLs` adds the own short names, so the built-in provider can suggest `health` and `summary`. `GetEmbedderRepresentationOfAboutScheme` stays "chrome": the built-in provider compares it with the scheme of the fixed-up input, which is `chrome` (the fixer has already turned `vietbrowser:` into `chrome:`), and builds each match's destination from it. |
| `components/omnibox/browser/autocomplete_controller.cc` | One pass over the results before they are shown: a match whose destination is `chrome://…` gets its destination through `ToInternalURL` (so a suggested `chrome://health` opens `chrome://vietbrowser-health`), and its shown text (`contents`, `fill_into_edit`) through `ToShownText`, with the positions of its highlighted letters moved by `ShownOffset`. Built-in, what-you-typed and shortcut matches for built-in pages then all read `vietbrowser://` (Chromium keeps `chrome://` pages out of history, so there are no history matches for them). The pass runs as each provider's matches are gathered, before they are sorted and de-duplicated. The destination stays `chrome://`. |
| `chrome/browser/external_protocol/external_protocol_handler.cc` | Adds "vietbrowser" to `kDeniedSchemes`: a page's request to open `vietbrowser://…` is dropped without asking the operating system. |

- **Order of work:** the fixer and the classifier first (typing works), then display, copy and suggestions, then the denied scheme. Each step has its own test.
- **Checked during implementation:** whether the omnibox compares its shown text with `chrome://` anywhere else, for example in the security chip or the keyword-mode check. Each such place found is listed in the patch description and tested.

### D4. Interface strings

- The rebrand step (`fork/scripts/rebrand.py`) gets one more rule. In message text, `chrome://` becomes `vietbrowser://` outside the attributes `href` and `src`, in the `.grd`/`.grdp` English text and in the `.xtb` translations of the shipped languages.
- Links keep `chrome://` because they are followed as navigations, and the page then shows `vietbrowser://` in the address bar (D3).
- The string audit (`fork/string-audit.json`, `verify.py strings`) gets a forbidden pattern for `chrome://` in visible text: the same "outside a link target" rule, applied to the built packs. This catches strings that a Chromium update adds.
- Strings with a placeholder (`$1`) whose value is a `chrome://` address are found by the audit only if the value is a literal in the same message. The one found now (34405) shows the link's text `chrome://…` beside `href="$1"`. Its text is covered by the rule; its `$1` is a link target.

### D5. The program file name

One new patch, `0046-identity-program-file-name.patch`:
- **Build:** `chrome/BUILD.gn` sets the output name to `vietbrowser` (Windows: `initialexe/vietbrowser`, then `vietbrowser.exe`). The ninja target stays `chrome`, so build commands, `build.py` and the gate records keep their target names.
- **Constants:**
  - `kBrowserProcessExecutableName` and `kHelperProcessExecutableName` become `vietbrowser.exe` on Windows and `vietbrowser` on Linux.
  - The installer's constants become `vietbrowser.exe`, `new_vietbrowser.exe` and `old_vietbrowser.exe`.
  - `chrome.release` lists `vietbrowser.exe`.
- **Version resource:** its original file name is `vietbrowser.exe`, set where `chrome/BUILD.gn` (or `chrome/app/version_assembly`) passes it.
- **Launchers:** `chrome_proxy.exe` and `chrome_pwa_launcher.exe` start the browser through the constant. Any of them that names `chrome.exe` literally is changed to use it.
- **The rest of the inventory:** every remaining `chrome.exe` or `"chrome"` program reference under `chrome/` (a fixed `rg` search, written into the patch description) is either switched to the constant or listed with the reason it stays, for example a Chrome-specific registry path that VietBrowser never uses.
- **Linux:** the output name is the change. `/proc/self/exe`, the zygote and renderers then carry the name `vietbrowser`. The sandbox helper keeps the name `chrome-sandbox` (D7).

### D6. Our tools follow the file, not the target

- `verify.py` (`SHIPPED`, `--browser` default) and `desktop_image.py`'s staging list name `vietbrowser`.
- So do the desktop image's `Dockerfile` and `start.sh`, `smoke_test.py`, `headless_check.py`, `traffic_test.py`, `winvm.py` and the Windows guest scripts, and the other scripts found by the same search. Their tests follow.
- **A new check, `verify.py program`:**
  - the output folder has `vietbrowser` (Linux) or `vietbrowser.exe` (Windows) and no `chrome`/`chrome.exe` program;
  - on Windows, the version resource's original file name is `vietbrowser.exe`;
  - on Linux, `vietbrowser --version` answers.

### D7. Helper files keep their names

`chrome.dll`, `chrome_elf.dll`, `chrome_proxy.exe`, `chrome_pwa_launcher.exe`, `chrome_crashpad_handler`, `chrome-sandbox` and `chromedriver` keep their names.
- Users do not start them, and Windows shows the browser's processes under `vietbrowser.exe`, since the tab, GPU and crash-handler processes run the same program.
- Renaming the DLLs means changing the loader (`chrome_elf`'s delay-load hooks, the main DLL's name in `chrome_exe_main_win.cc`) for little gain. Brave also keeps `chrome.dll`.
- The owner may ask for them later as a separate change.

### D8. Tests

- **Unit tests** (`vietbrowser_unittests`) for `addresses`:
  - scheme and short-name mapping both ways, with paths, queries, fragments and mixed case;
  - unknown hosts, non-built-in URLs, and `vietbrowser:settings` without slashes;
- **A browser test** that the short names are not hosts Chromium uses (`chrome::ChromeURLHosts()`), so a Chromium update that adds `chrome://health` fails it. It is a browser test because `chrome::ChromeURLHosts()` is in `//chrome/common`, which `vietbrowser_unittests` does not link.
- **Browser tests** (`vietbrowser_browser_tests`), one per scenario of `builtin-page-addresses`, with `covers:` comments. They check:
  - the address bar's text and accessible value;
  - typed addresses through the omnibox view;
  - suggestions from the autocomplete controller;
  - the clipboard after a copy;
  - the Health page's address after "Xem chi tiết";
  - a web page's link and script to `vietbrowser://settings`, with no navigation and no external protocol dialog;
  - a test extension reading the tab's URL;
  - a URL blocklist policy.
- **Strings:** tests for the new rebrand rule and the audit rule (`fork/scripts/tests`), and `verify.py strings` on the built packs.
- **Program:**
  - `verify.py program` on the Linux and Windows outputs;
  - in the desktop image, the smoke test checks the program path and the process names (`ps -o comm=`);
  - on the Windows 11 VM, a guest script checks:
    - after installing, the folder has `vietbrowser.exe` and no `chrome.exe`;
    - `Get-Process` lists `vietbrowser` only;
    - the desktop and Start menu shortcuts target `vietbrowser.exe`;
    - `App Paths\vietbrowser.exe` exists and `Start-Process vietbrowser` opens it;
    - the default-browser command and the uninstall entry's icon use `vietbrowser.exe`.
  - **The profile:** install the previous development build, add a bookmark and an extension, uninstall it keeping data, then install the new one and check both are still there.
- **Full suites:** all of `vietbrowser_browser_tests` and `vietbrowser_unittests` on Linux and on the Windows VM. The results and timings go in `docs/architecture/fork-gates.md`.

## Risks / Trade-offs

- [The omnibox changes often between Chromium versions; seven hooks there and nearby may conflict on rebase] → Each hook is one call into the overlay, and the browser tests fail on a missed one. The rebase checklist (`docs/development/fork-maintenance.md`) names the patch.
- [Some Chromium code compares the omnibox's shown text with a `chrome://` string] → Searched for during implementation (D3). The tests for the security chip, keyword mode and paste-and-go cover the main paths.
- [A future Chromium host named `health` or `summary`] → The browser test of D8 fails on the update that adds it, and the short name is then changed.
- [Users paste `vietbrowser://…` into another browser, where it does nothing] → Accepted; `edge://` and `brave://` have the same limit. Support texts give the steps in menus, not only the address.
- [An over-install of a Windows development build that used `chrome.exe` leaves `chrome.exe` and shortcuts to it] → Development builds only. The tester instructions of `add-windows-macos-dev-packages` say to uninstall first, keeping data. The spec covers uninstalling and then installing.
- [Scripts or records that still run `out/<target>/chrome`] → `verify.py program` and the smoke tests fail on the old name, and the search in D6 lists every place.
- [`chromedriver` looks for `chrome` by default] → Our scripts always pass the program's path. `smoke_test.py` checks this.

## Migration Plan

1. Land D2 to D4 (addresses) and the tests; check on Linux, then on the Windows VM.
2. Land D5 and D6 (program name) together with the tool changes, in one commit, so that every script matches the build it runs on.
3. Rebuild the desktop image. Testers pull it; their profile volume is kept.
4. Windows testers uninstall the earlier development build, keeping data, and install the new package.
5. Rollback: revert the two patches and the tool commit. Profiles are not touched by either.

## Open Questions

- Should other places that show an address as text use `vietbrowser://` too: history and bookmark lists, tab hover cards, page info, downloads, and the lists in developer pages? This change neither requires nor blocks it, and the owner can decide after seeing the address bar.
- Should the helper files (D7) be renamed later?
- Should the Windows installation's own names become VietBrowser? Found on the Windows 11 VM while applying task 4.4: the program is installed in `%LOCALAPPDATA%\Chromium\Application`, the profile is in `%LOCALAPPDATA%\Chromium\User Data`, Installed apps shows the publisher "The Chromium Authors", and the registration keys are `ChromiumHTM.…` and `Chromium.…`. A new folder for the profile would need a step that moves existing profiles. A separate change, if the owner wants it.
