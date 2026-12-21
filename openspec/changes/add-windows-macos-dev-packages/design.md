# Design

Markers: [K] known (documented or measured), [A] assumption to check in a task, [P] proposed, for the owner to confirm.

## Context

- **Builds today:** every VietBrowser build is made on one Linux host, in a container (`fork/scripts/build.py`, design D7 of `establish-chromium-fork`). The overlay, the patches and the checks (`verify.py`, `smoke_test.py`, the traffic test) are written for that host.
- **Windows:** Chromium supports cross-compiling Windows builds from Linux. It needs a Visual Studio and Windows SDK toolchain package, made once on a Windows machine with `depot_tools/win_toolchain/package_from_installed.py` [K: Chromium `docs/win_cross.md`]. Cross-compiled binaries cannot run on the Linux host, so their tests must run on Windows [K].
- **macOS:** builds need a Mac with Xcode; Chromium has no supported Linux-to-macOS cross-compile [K]. A Mac with Apple Silicon can build both `mac-arm64` and `mac-x64` [K].
- **Blocked on:**
  - decision 0.4(a) (build machines) blocks tasks 7.1 and 7.2 of `establish-chromium-fork`, which make the first Windows and macOS builds and run their smoke tests;
  - signing waits for 0.4(b).
- **What this design adds:** packages, identity and distribution on top of those builds. See proposal.md for why.

## Goals / Non-Goals

**Goals:**
- Everything that can be written and tested on the Linux host is done before the Windows and Mac machines exist: the packaging tool, the manifest, the checks gate and the development identity.
- When a machine arrives, the first package for that platform only needs its build plus one packaging command.
- The build-machine decision (0.4(a)) gets a short, costed, sourced comparison, so the owner can decide in one sitting.

**Non-Goals:**
- Automatic updates for testers. They install each new package by hand. Updates belong to `add-installer-and-updates`.
- Continuous integration. Builds are started by hand, or detached on the build machines, as on Linux today.
- Any change to what the browser does. A development package runs the same code as the build it comes from, apart from its identity.

## Decisions

### D1. Build machines (input to decision 0.4(a))

**Windows: cross-compile on the Linux host, with a toolchain package made once [P].**
- One day on a Windows machine is enough: a borrowed PC, or a cloud VM rented for a day. Install Visual Studio 2022 with the components Chromium lists, run `package_from_installed.py`, and keep the zip privately on the build host.
- After that, `win-x64` and `win-arm64` build in the same container as Linux. This reuses the overlay, the patches, `build.py` and `verify.py` unchanged, apart from the target.
- **Testing** needs Windows, and that is separate from building:
  - x64: a Windows 11 virtual machine on the Linux host (KVM) [A];
  - ARM64: Windows 11 on ARM, on an Apple Silicon Mac's virtualization [A], or an ARM64 laptop.
- **Alternative:** a Windows build machine.
  - Native builds, and tests on the same machine.
  - But a second build environment to keep in step with the Linux one, and hardware that matches the Linux host (Chromium needs about 32 to 64 GB of memory and several hundred GB of disk) [K].
  - Rejected for now, because cross-compiling reuses everything that exists. To revisit if cross builds hit a blocker.

**macOS: a Mac mini with Apple Silicon, at least 32 GB of memory and 1 TB of disk [P].**
- It builds both Mac targets. It can run Windows on ARM for the `win-arm64` tests. It can test `mac-x64` under Rosetta 2 [A]. A real Intel Mac is still needed for the Intel form of the release smoke test (task 7.5 of `establish-chromium-fork`).
- **Alternative:** a cloud Mac.
  - Cloud Macs are rented by the day or longer, with a minimum allocation period [A].
  - They cost more than a Mac mini within months of regular builds [A].
  - They make sense only if builds are rare.

Task 0.1 replaces every [A] above with dated prices and sources.

### D2. Package formats

- **Windows:**
  - **Installer:** Chromium's `mini_installer` target, which installs per user by default (no administrator rights) [K].
  - **Zip:** the files the installer would install, for machines where running installers is blocked.
  - Both are built from the same output folder.
- **macOS:** the `.app` in a disk image, made with Chromium's `chrome/installer/mac/pkg-dmg` [K].
  - The app is ad-hoc signed as a whole bundle. Apple Silicon refuses to run unsigned arm64 code [K], and a bundle whose signature does not cover all its contents is reported as damaged once quarantined [A].
  - An ad-hoc signed app gets the ordinary "unidentified developer" prompt instead. The tester instructions describe how to open it on each macOS version, because that flow changed in macOS 15 [A].
- **Alternative:** an MSIX package on Windows, or a `.pkg` installer on macOS. Rejected: both need signing to install, which is exactly what development packages are for.

### D3. Development identity

- A build argument selects development branding.
  - It changes the values `fork/branding/` already feeds to Chromium: application name ("VietBrowser Dev" [P]), macOS bundle identifier, Windows AppUserModelID, install folder and user-data directory.
  - The release values come from decision 0.4(b). Until then, the development values take the release values with a development suffix. Until 0.4(b) is decided, both use placeholders, which are marked as such in the manifest.
- The identity is a branding variant, not a patch. It reuses the mechanism that task 7.1 will use for the release identity, so the two cannot drift.
- On Linux, the variant can be built and checked today, for name, about page and user-data directory. The Windows and macOS identity checks run when those packages exist.

### D4. Gate and manifest

- `fork/scripts/package.py` takes a build output folder and the target, then:
  1. reads the results of the checks it requires, from `verify.py --json`, the smoke test's report and the release record (task 5.1 of `establish-chromium-fork`);
  2. refuses to package when a check that ran has failed;
  3. writes the package, then `manifest.json` and `SHA256SUMS`.
- A check that cannot run for the target is recorded as not run, with the reason. For example, the smoke test of a cross-compiled Windows build on the Linux host.
  - The smoke test then runs on the Windows test machine, and its result is added to the manifest before distribution.
  - A package without that result is not distributed.
- The manifest is checked by the same key scan as `verify.py keys`, plus a pattern for e-mail addresses. That makes the "no secrets" requirement testable.

### D5. Distribution

- **Recommended [P]:** a private repository's releases, one release per package, with the manifest and checksums attached.
  - Access is by named accounts, which satisfies "restricted to named testers".
  - Removing old releases can be scripted with the `gh` command line.
- **Alternatives:**
  - a shared cloud folder: simple, but sharing by link tends to leak;
  - a server with sign-in: more to run.
- Location and retention are owner decisions, recorded with the other open items in `docs/architecture/fork-decisions.md`. The spec only requires that the location is not public, and that the retention the owner sets is enforced.

### D6. Tester instructions and feedback

- One page per platform, in Vietnamese and English, in `docs/testing/`.
  - Steps: install, open despite the unsigned prompt, check the checksum, uninstall (and where the profile stays), report a problem.
  - On Windows, a tester who has a development build from before the program rename (`chrome.exe`, change `rebrand-addresses-and-program-name`) uninstalls it first, keeping the browsing data, then installs the new package (`vietbrowser.exe`). The profile stays.
  - A feedback template asks for the package version and commit from the manifest, the operating system version, the steps, and the text of `vietbrowser://version`.
- Early feedback that matters most to the MVP is collected on purpose:
  - Vietnamese input with Unikey and EVKey, which feeds gate F9;
  - the first-run language;
  - default-browser registration.

## Risks / Trade-offs

- [Visual Studio's licence does not allow redistributing the toolchain package] → It stays on the build host. It is never committed, uploaded or put in a package. Task 0.1 checks the licence terms.
- [SmartScreen, or a company policy, blocks unsigned installers] → The zip form, and instructions for SmartScreen's "Run anyway". Testers on managed machines are told the package may not run there.
- [macOS keeps tightening Gatekeeper for unsigned and ad-hoc signed apps] → The instructions are tested on the current macOS for each round. If opening becomes impractical, signing (decision 0.4(b), task 7.3 of `establish-chromium-fork`) moves earlier.
- [A cross-compiled Windows build behaves differently from a native one] → Every Windows package is smoke-tested on Windows before distribution, as D4 requires.
- [Packages leak beyond the testers] → The location is restricted, and the instructions say "do not pass on". A leaked package contains no secrets (manifest audit and `verify.py keys`), and it says on its about page that it is a development build.
- [Disk: two more output folders on the Linux host, about 15 to 40 GB each] → Free space today is about 430 GB, against a 60 GB floor [K]. Output folders of retired targets are removed.

## Migration Plan

Nothing is migrated: testers install packages beside any other browser, under the development identity. To withdraw a package, delete it from the package location. Its manifest is kept with the gate records.

## Open Questions

- The exact name suffix ("Dev", or the Vietnamese "Thử nghiệm") can be chosen when 0.4(b) is decided. It changes branding values only.
- Whether testers also get Linux packages. Linux is not a release platform. Nothing here depends on it.
