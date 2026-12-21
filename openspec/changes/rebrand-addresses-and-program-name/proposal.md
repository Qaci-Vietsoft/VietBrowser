# Proposal

## Why

VietBrowser already names itself VietBrowser in every string (the string audit finds no "Chrome" naming the product), but users still meet "chrome" in two places:
- **the addresses of the browser's own pages:** `chrome://settings`, `chrome://extensions`, and the Health page at `chrome://vietbrowser-health`. Eight texts in each language also show such an address, for example "Type **chrome://extensions** into your browser";
- **the program file:** `chrome.exe` in the Windows Task Manager's details, in firewall prompts and in "Open with" lists; `/opt/vietbrowser/chrome` on Linux, in `ps` and the system monitor.

On 2026-12-21 the owner asked to change the remaining "chrome" text to VietBrowser. From the list of what still shows it, they chose these two. Other Chromium browsers show their own name the same way: Edge shows `edge://` and Brave `brave://`, both over Chromium's `chrome://`. Brave runs as `brave.exe` and Edge as `msedge.exe`.

## What Changes

- **VietBrowser addresses for the browser's own pages.**
  - The address bar shows `vietbrowser://settings` where Chromium shows `chrome://settings`, for every built-in page.
  - VietBrowser's own pages get short names: the Health page is `vietbrowser://health` (inside, `chrome://vietbrowser-health`) and the page summary `vietbrowser://summary`.
  - Typing `vietbrowser://…` opens the page. Its suggestions read `vietbrowser://…`, and copying the address gives `vietbrowser://…`. `chrome://…` and `about:…` still work when typed, and are shown as `vietbrowser://…`.
  - A link on a website to `vietbrowser://…` does nothing, as one to `chrome://…` does. The operating system is not asked to open it.
  - The 8 texts per language that show a `chrome://` address show `vietbrowser://` instead. The links inside texts keep pointing at `chrome://` and still work; the address bar then shows `vietbrowser://`.
  - Inside, nothing moves: pages, extensions, policies, history and bookmarks keep `chrome://` addresses. The new name is a display and input alias only.
- **The program file is named VietBrowser.**
  - On Windows, the browser runs as `vietbrowser.exe`: every process the Task Manager lists, the installer, the shortcuts, the default-browser registration and the uninstall entry use it.
  - On Linux, the program is `/opt/vietbrowser/vietbrowser`, so `ps` and the system monitor show "vietbrowser". The desktop image runs it from there.
  - Helper files keep their Chromium names: `chrome.dll`, `chrome_elf.dll`, `chrome_proxy.exe`, `chrome_pwa_launcher.exe`, `chrome_crashpad_handler`, `chrome-sandbox`, `chromedriver`. Brave keeps `chrome.dll` too.
  - **BREAKING (development builds only):** a Windows development build installed before this change has to be uninstalled before the new one is installed; the profile is kept. There is no release build yet.
- **Unchanged, on purpose:**
  - the user agent (`Chrome/156…`), which websites check;
  - the extension API names (`chrome.*`), which every extension calls;
  - "Chrome Web Store", "Claude in Chrome", "Google Chrome" in the Claude in Chrome note, and the credit to Chromium.
- **Out of scope, by the owner's choice of 2026-12-21:**
  - links to Google's help (`support.google.com/chrome`);
  - the hidden words that Settings search matches.

  Also left for later: the lists inside developer pages (`chrome://chrome-urls`, the `*-internals` pages), and addresses shown in history, bookmarks, tab hover cards and page info (design, open questions).

## Capabilities

### New Capabilities
- `builtin-page-addresses`: how the addresses of the browser's own pages are shown, typed, suggested, copied and refused from websites, and how VietBrowser's own pages are named.
- `program-file-name`: the name of the browser's program file and processes on Windows and Linux, in the installer and in what the operating system shows.

### Modified Capabilities
- None. `browser-identity`, in the active change `establish-chromium-fork`, requires the VietBrowser name in user-visible places; these two capabilities extend it to addresses and the program file, without changing its requirements.

## Impact

- **Chromium patches (two new ones):**
  - **Addresses:** the location bar model's display text, the URL fixer (`vietbrowser:` beside `about:`), the omnibox client's name for the about scheme (suggestions), the copy of the address, and the external protocol handler's denied schemes. The mapping itself is overlay code in `//vietbrowser`.
  - **Program name:** `kBrowserProcessExecutableName` and `kHelperProcessExecutableName` in `chrome/common/chrome_constants.cc`; the installer's constants and its file list (`chrome/installer/util/util_constants.*`, `chrome/installer/mini_installer/chrome.release`); the output name in `chrome/BUILD.gn`; the version resource's original file name (now `chrome.exe`; its description and product name already read "VietBrowser"); `chrome_proxy`'s launch of the browser.
- **Strings:** the rebrand step rewrites the 8 visible `chrome://` addresses in English and Vietnamese. The string audit fails on a visible `chrome://` outside a link target.
- **Our tools:** about 40 scripts, tests and guest scripts name `chrome` or `chrome.exe` (`build.py`, `verify.py`, `smoke_test.py`, `desktop_image.py`, the desktop image's `Dockerfile` and `start.sh`, `winvm.py` and the Windows guest scripts, and others). The ninja target stays `chrome`; only the output file changes.
- **Documents:** the help pages that name `chrome://` addresses (Health, AI agent), the desktop image's README, `docs/quality/manual-tests.md`, and the gate record.
- **Rebasing:** two more patches to carry on each Chromium update. The address patch touches the omnibox, which changes often.
- **macOS:** unchanged. The program inside the app bundle is already named after the product, and macOS builds are deferred.
