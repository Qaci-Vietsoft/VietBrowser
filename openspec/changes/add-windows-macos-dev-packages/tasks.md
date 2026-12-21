# Tasks

**Status tags.** The same as in `establish-chromium-fork`:
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine the project does not have yet. A deferred task is never reported as passed.

Tasks named `EC x.y` belong to `establish-chromium-fork`.

**Evidence.**
- A scenario counts as verified only by a test, or a recorded manual procedure, run on the platform it names.
- Tests carry `covers: development-packages/<requirement-slug>#<scenario-slug>` comments.
- Results and timings go in `docs/architecture/fork-gates.md`, under a heading for this change.

```mermaid
flowchart LR
  G0["0 Decisions"] --> G2["2 Windows packages (DEFERRED)"]
  G0 --> G3["3 macOS packages (DEFERRED)"]
  G1["1 Packaging tool + identity (Linux)"] --> G2
  G1 --> G3
  G4["4 Instructions + distribution"] --> G5["5 First tester round"]
  G2 --> G5
  G3 --> G5
```

## 0. Decisions

- [ ] 0.1 `READY` Write `docs/architecture/build-machines.md`: the build-machine options of design D1, with dated prices and sources.
  - Windows: a one-day machine or VM for the toolchain package, a Windows 11 x64 test VM on the Linux host, and an ARM64 test option.
  - macOS: a Mac mini configuration against cloud Macs, for a year of weekly builds.
  - Also the Visual Studio licence terms for the toolchain package.

  Replace each [A] of D1 with a finding or a correction. Verify that every price and claim cites a source and a date, and that `fork-decisions.md` item (a) links the page.
- [ ] 0.2 `OWNER` Record three new items in `docs/architecture/fork-decisions.md`, each with options, the choice, the date and who decided; undecided items stay open:
  - the named testers;
  - the package location (D5);
  - the retention period.

  Verify that the file lists the three items, and that the tags of tasks 4.2 and 5.1 match their state.

## 1. Packaging tool and development identity (on the Linux host)

- [ ] 1.1 `READY` Write `fork/scripts/package.py` and its tests (D4). It reads the check results of a build output folder; it refuses to package when a check that ran has failed; and it writes `manifest.json` and `SHA256SUMS`. Its Linux form packs a tarball, so the gate and the manifest can be tested now. Verify, with unit tests on recorded check results:
  - `only-verified-builds-are-packaged#failed-check-stops-packaging`;
  - `only-verified-builds-are-packaged#check-that-cannot-run-is-recorded` (a cross-build fixture);
  - `package-manifest-and-checksums#manifest-audit`, with a planted key and a planted e-mail address that must be caught;
  - checksums that match the files.
- [ ] 1.2 `READY` Add the development branding variant (D3): a build argument that selects the development name, bundle identifier, AppUserModelID, install folder and user-data directory. The values are placeholders until decision 0.4(b), and say so. Verify on a Linux development build:
  - the about page and the window title show the development name;
  - the user-data directory differs from the release variant's, so both run side by side with separate profiles;
  - `verify.py` passes on the variant.

  This is the Linux form of `development-identity#development-package-beside-a-release` and `#development-name-is-visible`. The Windows and macOS forms run in 2.2 and 3.2.

## 2. Windows packages

- [ ] 2.1 `DEFERRED: 0.4(a), EC 7.1` Add the Windows form of `package.py`: `mini_installer` plus the zip (D2), for `win-x64` and `win-arm64`. The smoke-test result from the Windows test machine is added to the manifest before distribution. Verify on Windows 11 x64:
  - `development-packages-for-windows-and-macos#windows-tester-installs`;
  - `#windows-tester-without-install-rights`, with a check that nothing is written outside the folder and the profile;
  - the checksum scenario `package-manifest-and-checksums#tester-checks-a-download`.

  Run the same on Windows 11 ARM64 when an ARM64 machine or VM exists, or record it as deferred.
- [ ] 2.2 `BLOCKED: 2.1, 1.2` Verify on Windows 11 x64 the Windows forms of `development-identity#*`:
  - installed beside a VietBrowser release build when one exists, otherwise beside a second build with the release variant;
  - separate AppUserModelID, taskbar entries and profiles;
  - not registered as the default browser unless chosen.

## 3. macOS packages

- [ ] 3.1 `DEFERRED: 0.4(a), EC 7.2` Add the macOS form of `package.py`: the ad-hoc signed app in a disk image (D2), for `mac-arm64` and `mac-x64`. Verify:
  - on Apple Silicon with the current macOS and default security settings, `development-packages-for-windows-and-macos#macos-tester-on-apple-silicon`, downloading through a browser so that the quarantine attribute is set;
  - `mac-x64` under Rosetta 2, recorded as such: it is not the Intel test of EC 7.5;
  - the checksum scenario.
- [ ] 3.2 `BLOCKED: 3.1, 1.2` Verify on macOS the macOS forms of `development-identity#*`: a separate bundle identifier, separate dock entries and profiles, and not registered as the default browser unless chosen.

## 4. Instructions and distribution

- [ ] 4.1 `READY` Write the tester instructions and the feedback template in Vietnamese and English (D6), one page per platform, in `docs/testing/`. Cover the SmartScreen flow, the Gatekeeper flow before and from macOS 15, checking checksums, uninstalling, and where profiles stay. On Windows, also cover a build from before the program rename: uninstall it first, keeping the browsing data (D6). Verify:
  - `tester-instructions#instructions-in-both-languages`: every step in both languages;
  - each step is followed once on its platform in 2.1 or 3.1, and any correction is folded back in.
- [ ] 4.2 `BLOCKED: 0.2` Set up the package location chosen in 0.2, with access for the named testers only, and a retention script. Verify:
  - `restricted-distribution-and-retention#not-public`: a request without signing in, and one from an account that is not a tester, both fail;
  - `#old-packages-removed`: a planted package older than the retention period is removed by the script.

## 5. First tester round

- [ ] 5.1 `BLOCKED: 2.1, 3.1, 4.1, 4.2` Publish the first packages of each available target to the named testers, with the manifest, checksums and instructions. Collect their feedback with the template for two weeks.
  - Verify that each package's manifest shows every required check as passed, or as not run with a reason and the result from the test machine.
  - Record the feedback as issues. Problems with Vietnamese input, first-run language and default-browser registration are also linked from the work items of EC 7.4 and gate F9.
