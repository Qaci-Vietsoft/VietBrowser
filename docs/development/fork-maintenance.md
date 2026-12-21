# Fork maintenance: security updates and rebases

How VietBrowser follows Chromium. Task 5.2 of [`establish-chromium-fork`](../../openspec/changes/establish-chromium-fork/tasks.md); design D2 (overlay and patches) and D3 (tracked channel and security-fix target).

Every command here runs on the build host, from the repository root, with:

```sh
export VB_CHROMIUM_ROOT=~/vb-chromium
```

## Terms

- **Pin:** `fork/chromium.version`, the Chromium release the fork is built from. It names the version, branch, Chrome channel, release date and commit.
- **Tracked channel:** Chrome Extended Stable, until the owner decides item 0.4(c) in [fork-decisions.md](../architecture/fork-decisions.md). It gets a new major version every 8 weeks, with security releases in between.
- **Security update:** moving the pin to a newer release of the **same** branch (same major version). Usually no patch conflicts.
- **Rebase:** moving the pin to the **next major** on the tracked channel. Patches may conflict.
- **Overlay:** everything VietBrowser adds to Chromium:
  - `fork/src/vietbrowser/` (linked into the checkout);
  - the patches in `fork/patches/`, applied in the order of `fork/patches/series`;
  - the branding in `fork/branding/`.

  `fork/scripts/apply.py` applies it.
- **Day 0:** the date Chrome publishes a release of the tracked branch.

## Targets

From the `engine-security-currency` spec (proposed in D3; the owner confirms them in 0.4(c)):

| Fix rated | Published in a VietBrowser release within |
|---|---|
| Critical or High | 7 days after day 0 |
| Medium or Low | 14 days after day 0 |

Until auto-update exists (`add-installer-and-updates`), "a release" means a verified, signed build available to testers.

`verify.py currency` fails a build that misses any release of its branch published more than 7 days earlier. It also fails a build whose branch the channel no longer updates.

## 1. Check what is due

Run this at least on every working day, and whenever Chrome announces a release:

```sh
python3 fork/scripts/rebase.py status
```

It prints the pinned release and the newest release of the tracked channel. Then it says one of three things:
- "up to date";
- "security update due", with the command to run;
- "rebase due", with the command to run.

The data comes from the Chromium release dashboard (`chromiumdash.appspot.com`). The build host contacts the dashboard; the browser never does.

The dashboard does not say which fixes a release carries or how they are rated. Read the release's post on the Chrome Releases blog (`chromereleases.googleblog.com`), and note the highest severity in the log entry (section 5). Without a post, treat the release as Critical.

## 2. Security update (same branch)

1. **Move the checkout and the pin:**

   ```sh
   python3 fork/scripts/rebase.py run --version <new version>
   ```

   This takes the overlay off, writes the new pin, runs `sync.py` (gclient sync and hooks, in the build container), then applies the patches and the branding again.
   - If the checkout holds changes that are in no patch, it stops before touching anything else and puts the overlay back. Save the changes in their patch (`rebase.py refresh PATCH`) or discard them, then run again.
   - If hunks are rejected, go to section 4.
   - Each step's time and the footprint are written to `$VB_CHROMIUM_ROOT/logs/rebase-<time>.json`.

2. **Build:**

   ```sh
   python3 fork/scripts/build.py linux-dev chrome chromedriver vietbrowser_browser_tests --detach
   python3 fork/scripts/build.py status
   ```

   The build keeps running if the session ends. Its report (wall time, peak memory) is in `$VB_CHROMIUM_ROOT/logs/vb-build-*.json`.

3. **Test:**

   ```sh
   python3 -m unittest discover -s fork/scripts/tests
   python3 fork/scripts/smoke_test.py --target linux-dev
   ~/vb-chromium/src/out/linux-dev/vietbrowser_browser_tests --ozone-platform=headless --test-launcher-jobs=4
   python3 fork/scripts/verify.py all --target linux-dev
   ```

   `verify.py all` runs the string audit, the key check, the release record and currency checks, the catalog check (only `en-US` and `vi` built, and no Vietnamese message missing), and the traffic test. The traffic test takes about 14 minutes: first run plus 10 minutes idle, a password submission and a renderer crash. It also writes the release record (`out/linux-dev/release-record.json`). If the catalog check names stale locale files (packs an older build made), remove them with `python3 fork/scripts/catalogs.py --remove-stale`. To see each host's requests, run `python3 fork/scripts/traffic_test.py --target linux-dev` on its own. Every result must pass. The traffic test fails while a connection on the list is still `pending` an owner decision; until then, record its hosts.

4. **Record:**
   - Commit the new pin (`fork/chromium.version`) with the test results in the commit message.
   - Add the security release log entry (section 5).
   - A dry run is recorded as gate evidence in [fork-gates.md](../architecture/fork-gates.md).
   - For testers without a Linux desktop (for example on a Mac), rebuild and smoke-test the desktop image, a Docker image that shows the Linux build through noVNC: see [tools/vietbrowser-desktop/README.md](../../tools/vietbrowser-desktop/README.md). It goes only to a private repository.

## 3. Rebase (next major)

Start the rebase when the next major reaches the tracked channel. Finish it before the old branch's last security release, as `verify.py currency` fails once the channel stops updating the old branch.

1. Check the change logs of the files our patches touch, for upstream changes that make a patch wrong even though it applies:

   ```sh
   python3 fork/scripts/apply.py --check
   ```

   This lists every patched file.
2. Move the checkout:

   ```sh
   python3 fork/scripts/rebase.py run --version <new major's release>
   ```

3. Fix rejected hunks (section 4) until `apply.py` applies cleanly.
   Two patches need their search run again, even when they apply cleanly, because upstream can add places they must cover:
   - `0045-identity-vietbrowser-addresses.patch` (vietbrowser:// addresses): repeat the search its header describes, for omnibox code that compares the shown text with `chrome://`. After the build, `verify.py strings` finds new interface texts that show a `chrome://` address; `apply.py` rewrites the ones in the catalogs it rebrands. A new catalog with such a text goes in `in_place_strings` in `fork/branding/branding.json`.
   - `0046-identity-program-file-name.patch` (the program file `vietbrowser`, `vietbrowser.exe`): run the `git grep` in its header's "Inventory". Switch each new `chrome.exe` or `"chrome"` program reference to the constants, or list it in the header with its reason. After the build, `verify.py program` checks both build folders. A build folder made before the rename keeps an old `chrome` or `chrome.exe`, which the check reports; delete it.
4. Build, test and record as in steps 2–4 of section 2. A first build after a rebase is a full build, which takes hours: always use `--detach`.
5. Note the footprint from the rebase report (patches, patched files, lines, Chromium files touched) in the commit message. If the footprint grew, consider moving behavior from patches into `fork/src/vietbrowser/` behind a hook (design D2).

## 4. Fixing rejected hunks

`rebase.py run` applies each patch that does not fit with `git apply --reject`. The hunks that fit go in. Each rejected hunk is written to a `.rej` file beside its file, and the run carries on with the next patch. The report names each patch, file and hunk number.

For each patch with rejected hunks:

1. Open the file and its `.rej` file in the checkout. Make the change the hunk intended, against the new code. Each patch's header says what it is for.
2. Delete the `.rej` file.
3. Rewrite the patch from the checkout. This keeps its header:

   ```sh
   python3 fork/scripts/rebase.py refresh fork/patches/<patch>
   ```

4. When every patch is fixed, apply the branding and check the footprint:

   ```sh
   python3 fork/scripts/apply.py
   ```

If a patch's purpose no longer makes sense upstream (Chromium removed or replaced the feature), say so in the commit. Remove the patch from `series`, and its test from `fork/src/vietbrowser/test/` if it has one.

## 5. Security release log

The log is [docs/development/security-release-log.md](security-release-log.md). Add one row for every Chrome release of the tracked branch, whether or not it was a dry run:

| Field | Content |
|---|---|
| Day 0 | Date Chrome published the release |
| Chromium version | The release, for example `156.0.8078.149` |
| Highest severity | Critical, High, Medium or Low, from the Chrome Releases post; "not stated" counts as Critical |
| Target date | Day 0 + 7 for Critical or High, + 14 for Medium or Low |
| VietBrowser version | The release that carries it |
| Published | Date the VietBrowser release was available (to testers, until auto-update exists) |
| Met | Yes, or **no**. For a miss, the cause, in one line |
| Working time | Hours spent, from the rebase report and the build reports |

## 6. Rolling back

The pin is in git. To go back:

```sh
git checkout <commit> -- fork/chromium.version
python3 fork/scripts/rebase.py run --version <old version>
```

The previous build's `out/` folder is only overwritten by the next build.
