# Manual tests

Procedures for checks that need a person, a real operating system or a third-party tool that the automated tests cannot drive. Record each run in `docs/architecture/fork-gates.md`, under the gate named in the procedure, with the build, the machine and the result.

## Vietnamese input in browser fields (gate F9)

Spec: `localization/vietnamese-input-in-browser-fields`, both scenarios:

- `#telex-in-the-address-bar-with-matching-history`;
- `#composition-in-settings-search`.

Two kinds of input tools exist, and both must work with their default options:

- **Tools that compose.** The word being typed is shown underlined until it is finished (macOS input sources, IBus Unikey on Linux).
- **Tools that retype.** They send Backspace and then the changed letter (Unikey and EVKey on Windows). These are the tools that corrupted Vietnamese in Chromium's address bar while it showed a suggestion. "vieetj nam" became "vieệt nam". VietBrowser fixes this in patch 0030.

On Linux, both kinds are tested automatically (see "Linux" below). Windows and macOS need the procedures below until their builds and machines exist (establish-chromium-fork, task 7.4).

### Before you start (every platform)

1. Install the VietBrowser build under test. Note its version from `vietbrowser://version`.
2. Start it with a new profile, so that history holds only what the steps add.
3. Put these addresses in history. For each one, type it in the address bar and press Enter, twice:
   - `vietnamnet.vn`
   - `dantri.com.vn`
4. Open a new tab. Type `vie` in the address bar. Check that the address bar shows `vie` followed by the selected suggestion `tnamnet.vn`. If it does not, the history step did not work: repeat it. The test needs the suggestion.

### Windows: Unikey and EVKey

Run the steps once with Unikey and once with EVKey. Only one tool may run at a time.

1. Install the current release of the tool and keep its default options.
2. Write down:
   - the tool's version;
   - the input method (Telex);
   - the character set (Unicode).
3. Some versions have an option to work around browser address-bar suggestions. If yours has one, write down its name and whether it is on by default, and leave it as it is.
4. Turn Vietnamese typing on in the tool.
5. Run "Address bar" and "Settings search" below.
6. If the tool has the address-bar workaround option and it was on, turn it off. Run "Address bar" again. VietBrowser must not depend on that option.

### macOS: Vietnamese input source

1. Open System Settings, then Keyboard, then Input Sources, and choose Edit.
2. Add Vietnamese, with the Telex layout.
3. Switch to it from the input menu in the menu bar.
4. Write down the macOS version and the input source's name.
5. Run "Address bar" and "Settings search" below.

### Address bar

| Step | Type these keys | The address bar must show |
|---|---|---|
| 1 | Click the address bar, or press Ctrl+L (⌘L on macOS), then type `vieetj nam` | `việt nam`, then any suggestion as selected text |
| 2 | Press Enter | A search for exactly `việt nam` |
| 3 | In a new tab, type `ddaf nawngx` | `đà nẵng`, then any suggestion as selected text |

For each step, note whether a suggestion was shown while typing. For example, `vie` showed `tnamnet.vn` selected after it.

**Fail** when the text has a doubled or lost letter, for example:

- `vieệt nam`;
- `dđà nẵng`;
- `viêt nam` (a lost tone mark).

For a VNI check, type `vie65t nam` with the tool set to VNI. The expected result is the same.

### Settings search

1. Open `vietbrowser://settings` in a window at least 1000 pixels wide.
2. Click the search field, then type `tifm kieesm` (Telex).
3. The field must hold exactly `tìm kiếm`.
4. Settings must show matching items, highlighted, and must not show "No search results found".
5. Repeat in a narrow window, about 700 pixels wide. There, the search field is folded into a magnifier icon: click the icon first.

### What to record

Record one entry per tool. Each entry holds:

- the platform and its version;
- the tool, its version and its options;
- the VietBrowser version;
- for each step: the keys typed, the text shown, whether a suggestion was shown, and pass or fail;
- a screenshot of each failure.

A failure is recorded as a failure, with an issue. Do not retype until it works.

### Linux (automated)

Each command is run from the repository, with `VB_CHROMIUM_ROOT` set:

- **`fork/scripts/input_test.py --target linux-dev`**
  - It runs the browser under Xvfb with openbox and IBus. The browser uses IBus's GTK input module, as on a Linux desktop. xdotool types real X11 key events.
  - The `ibus-unikey-address-bar` scenario types with IBus Unikey (Telex), which composes.
  - The `retype-address-bar` scenario sends exactly what Unikey and EVKey send on Windows, with IBus set to plain English. ibus-bamboo is not in Ubuntu 22.04's archive.
  - The `ibus-unikey-settings-search` scenario types in settings search. `-narrow` does the same in a 700-pixel window.
- **The `VietnameseInputTest.*` and `VietnameseSettingsSearchTest.*` browser tests** cover the same cases through the address bar's own event handlers, without a desktop. They also cover tools that edit the text around the caret.
  - Under X11, run them with `--test-launcher-jobs=1`: they need the keyboard focus.

For a manual run on a Linux desktop, use the steps above with IBus Unikey or ibus-bamboo.
