# VietBrowser

VietBrowser is a desktop web browser for Vietnamese users, built as a fork of Chromium, for Windows and macOS.

## Status

Milestone M1-F ("it builds and browses"), 2026-12-11.

- **Linux development builds work.** VietBrowser builds on Linux with its own name, icon, browser frame and new-tab page, in Vietnamese and English, with Google's services turned off. Linux is for development and testing only and is never released.
- **Windows and macOS are not built yet.** They wait for build machines and signing identities (owner decisions 0.4(a) and 0.4(b) in [fork-decisions.md](docs/architecture/fork-decisions.md)).
- **Progress** is recorded gate by gate in [fork-gates.md](docs/architecture/fork-gates.md). Gates F1 (Chromium builds) and F2 (VietBrowser builds and passes the smoke test) have passed.

The plan is the OpenSpec change [`establish-chromium-fork`](openspec/changes/establish-chromium-fork/):
- [proposal](openspec/changes/establish-chromium-fork/proposal.md): why a Chromium fork, and the first milestone, M1-F;
- [design](openspec/changes/establish-chromium-fork/design.md): fork structure, release channel, Google services boundary, identity, languages, build and test, gates;
- [specs](openspec/changes/establish-chromium-fork/specs/): browser identity, background connections, engine security currency, platform support, localization;
- [tasks](openspec/changes/establish-chromium-fork/tasks.md).

What comes after M1-F is in the [roadmap](docs/product/roadmap.md) and the [capability map](docs/product/capability-map.md). [requirements-carry-over.md](docs/product/requirements-carry-over.md) explains which requirements of the earlier Tauri version Chromium already meets, and how each was checked.

## Stack

- **Chromium 156.0.8078.149**, the version pinned in `fork/chromium.version`. The checkout lives outside this repository.
- **VietBrowser's own code**, in C++, under `fork/src/vietbrowser/`. It is linked into the checkout as `src/vietbrowser`.
- **A small set of patches** to Chromium's files, in `fork/patches/`, applied in the order of `fork/patches/series`.
- **Branding and product strings**, in `fork/branding/`.
- **Python 3.10 scripts** in `fork/scripts/`, standard library only unless a script says otherwise. They build, apply, test and verify.
- **A Docker build container** (Ubuntu 22.04 with Chromium's build dependencies), defined in `tools/chromium-build/Dockerfile`.
- **OpenSpec** for plans and requirements, in `openspec/`.

## Building the fork on Linux

You need Ubuntu 22.04 on x86-64, Docker usable without sudo, and Python 3.10. Plan for about 30 GB of RAM for the build container, and well over 100 GB of free disk for the checkout and the build output. The first build of `chrome` took about 2 hours on 24 cores.

```sh
export VB_CHROMIUM_ROOT=~/vb-chromium              # the checkout, outside this repository

python3 fork/scripts/build_env.py image            # the build container image (once)
python3 fork/scripts/sync.py                       # fetch the pinned Chromium (once; about 10 minutes and 30 GB)
python3 fork/scripts/sync.py --check-only          # check that the checkout matches the pin
python3 fork/scripts/apply.py                      # link VietBrowser's code, apply the patches and the branding
python3 fork/scripts/build.py linux-dev chrome chromedriver
python3 fork/scripts/smoke_test.py --target linux-dev
```

- The browser is `$VB_CHROMIUM_ROOT/src/out/linux-dev/chrome`.
- The smoke test starts it with a temporary profile, opens pages from a local HTTPS server, a second tab and a second window, and quits. Run on the host, the browser's sandbox needs unprivileged user namespaces (`kernel.apparmor_restrict_unprivileged_userns = 0` on Ubuntu).
- For a long build, add `--detach`: the build then runs in a container of its own and survives the end of the terminal session. `python3 fork/scripts/build.py status` shows its progress, and its report is written to `$VB_CHROMIUM_ROOT/logs/`.

To run VietBrowser's tests:

```sh
python3 fork/scripts/build.py linux-dev vietbrowser_browser_tests vietbrowser_unittests
(cd "$VB_CHROMIUM_ROOT/src/out/linux-dev" && ./vietbrowser_unittests --ozone-platform=headless && ./vietbrowser_browser_tests --ozone-platform=headless)
python3 fork/scripts/verify.py strings
python3 -m unittest discover -s fork/scripts/tests
```

Three tests of the branding scripts need the packages in `fork/scripts/requirements-brand.txt` (CairoSVG, Pillow); without them they are skipped, with that reason. A few browser tests need a window system and are skipped, with their reason, under the headless platform. They run under X11, for example with Xvfb in the build container. [fork-maintenance.md](docs/development/fork-maintenance.md) explains how to move to a new Chromium version.

## Earlier Tauri version

VietBrowser was first prototyped on Tauri 2 with WebView2 (a Linux development build, version 0.1.0). That work is paused, and its code, specs and git history are kept outside this repository (branch `m1-linux`). Its requirements feed this project through the [carry-over review](docs/product/requirements-carry-over.md).

## Layout

| Path | Contents |
|---|---|
| `fork/` | The fork: VietBrowser's code (`src/vietbrowser/`), patches, branding, build configurations (`config/`) and scripts |
| `tools/chromium-build/` | The build container |
| `services/` | VietBrowser's own servers, such as the security server, with their tests |
| `openspec/` | OpenSpec configuration and changes (the plan) |
| `docs/product/` | Capability map, roadmap, requirements carry-over |
| `docs/architecture/` | Decisions, gate records, terms review |
| `docs/development/` | Fork maintenance and the security release log |
