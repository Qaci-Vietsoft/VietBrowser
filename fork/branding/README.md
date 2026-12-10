# VietBrowser branding

`fork/scripts/apply.py` reads `branding.json` and writes VietBrowser's branding into the Chromium checkout. Logos and product strings go into new folders and files beside Chromium's, and the build picks them through two of Chromium's own build arguments, set in `fork/src/vietbrowser/build/args.gni`:

```
branding_path_component = "vietbrowser"
branding_path_product = "vietbrowser"
```

| What | Generated from | Generated into |
|---|---|---|
| Logos, the BRANDING file, vector icons | Chromium's `chromium` folders, with the files under `overrides/` replacing theirs | `chrome/app/theme/vietbrowser/`, `chrome/app/theme/default_{100,200}_percent/vietbrowser/`, `components/vector_icons/vietbrowser/` |
| Product strings, in every language | `chrome/app/chromium_strings.grd` (with `settings_chromium_strings.grdp`), `components/components_chromium_strings.grd`, and their `.xtb` translations | `chrome/app/vietbrowser_strings.grd`, `components/components_vietbrowser_strings.grd`, `…_vietbrowser_strings_<lang>.xtb` |
| Product names in Chromium's general strings | The committed (git `HEAD`) version of the catalogs listed under `in_place_strings` | The same files, rebranded where they are (see below) |

The branding arguments select only the product-string catalogs. Chromium's general catalogs, such as `generated_resources.grd`, also name "Chrome" or "Chromium" in hundreds of messages, and the build has no switch for them. So `apply.py` rebrands those catalogs where they are, which is the one place where branding changes Chromium files. apply.py's footprint counts them as `rebranded_in_place`.

To regenerate after a Chromium update, or after changing anything here, run `apply.py` again. It writes only the files that differ, and removes mirrored files that Chromium no longer has.

## Product strings

Both string steps use the rules under `product_names` in `branding.json`:

- **Replacements, applied in order to whole words:** "Google Chrome", "Chrome browser", "Chrome" and "Chromium" all become "VietBrowser". They apply to the English messages and to every translation.
- **Kept phrases**, regular expressions for names that stay as they are, in English and Vietnamese:
  - other products and services: Chrome Web Store ("Cửa hàng Chrome trực tuyến"), Chrome Enterprise, Chrome Root Store and Chrome Root Program, Chrome Apps ("Ứng dụng Chrome"), Chrome Extensions, Chrome Dino, Chrome OS (ChromiumOS stays too, since it is not the whole word "Chromium");
  - attribution: "Chromium open source" ("nguồn mở Chromium") and the Chromium project link in "made possible by the Chromium open source project".
- **Kept messages** (`keep_messages`, per step): the copyright line and the company name ("The Chromium Authors").
- **Translation IDs:** these are fingerprints of the English text, so `rebrand.py` recomputes them with the checkout's grit. In the generated product-string catalogs, every translation moves to its new ID.

### In-place rebranding (`in_place_strings`)

- **Starting point:** each run starts from the checkout's committed files (`git show HEAD:<file>`), so running it again gives the same result.
- **Messages whose English changed:** the `.grd` and `.grdp` files get the new English. The message's translation is added to the existing `.xtb` under its new ID; the old entry stays, unused.
- **Messages whose English did not change:** their translation is rebranded where it is. Some translations name the product even though the English doesn't, such as "Giúp bạn an toàn trên Chrome".
- **File list:** it stays the same, so Chromium's `.gritdeps` checks still pass. grit rewrites a header only when it changes, so rebranding doesn't trigger a full rebuild (about 0.5 min incremental).
- **Patches:** a file that a patch changes can't also be rebranded. `apply.py` stops if a file is both.
- **Before syncing to a new Chromium version:** reset the rebranded files (`git checkout -- <files>` in the checkout, or `git status` to list them), so the sync starts from Chromium's files. Then run `apply.py` again.

### String audit

`fork/scripts/verify.py strings` checks the result (task 2.4). It reads every English and Vietnamese string from the build's locale packs, and fails on "Google Chrome", "Chrome" or "Chromium" unless `fork/string-audit.json` allows it. Exceptions there are either phrases or messages, and each has a reason. The audit keeps its own list instead of reusing the kept phrases above, so a phrase added here still fails the audit until someone also allows it there.

VietBrowser's own interface strings are not generated: they are in `fork/src/vietbrowser/app/vietbrowser_ui_strings.grd` and its Vietnamese `.xtb`. After changing one of those messages, get its new translation ID with `fork/scripts/xtb_ids.py`.

## Development placeholders

These values stand in until the owner decides them (docs/architecture/fork-decisions.md item (b)) or supplies them:

| Item | Placeholder | Replaced by |
|---|---|---|
| Logo | A white "V" on a teal rounded square, drawn by `fork/scripts/make_placeholder_icons.py` into `overrides/` | The owner's logo artwork at the same paths and sizes |
| Publisher (`COMPANY_FULLNAME`) | `VietBrowser developers (dev placeholder)` | Decision (b) |
| macOS bundle ID (`MAC_BUNDLE_ID`) | `test.vietbrowser.dev` (under the reserved `.test` domain) | Decision (b): the owner's reverse domain |
| macOS creator code | `VbDv` | Decision (b) |
| VietBrowser version | `0.1.0` in `fork/src/vietbrowser/VERSION` (assumed for M1-F) | The owner's versioning scheme |
| Linux user-data folder and desktop file | `~/.config/vietbrowser-dev`, `vietbrowser-dev.desktop` | No change planned: Linux builds are development builds only |

## Still Chromium's

These are mirrored unchanged from Chromium's folder and show Chromium's logo. They are replaced with the macOS build (task 7.2), because they need Apple's tools:

- `mac/app.icns`
- `mac/Assets.car`
- `mac/AppIcon.icon/`

Windows installer identifiers (install modes, registry keys, AppUserModelID) follow in task 7.1.
