# VietBrowser

VietBrowser is a desktop web browser for Vietnamese users, built as a fork of Chromium, for Windows and macOS.

## Status

Planning (2026-12-09). There is no browser code in this repository yet.

The plan is the OpenSpec change [`establish-chromium-fork`](openspec/changes/establish-chromium-fork/):
- [proposal](openspec/changes/establish-chromium-fork/proposal.md): why a Chromium fork, and the first milestone, M1-F ("it builds and browses");
- [design](openspec/changes/establish-chromium-fork/design.md): fork structure, release channel, Google services boundary, identity, languages, build and test, gates;
- [specs](openspec/changes/establish-chromium-fork/specs/): browser identity, background connections, engine security currency, platform support, localization;
- [tasks](openspec/changes/establish-chromium-fork/tasks.md): 40 tasks. Windows and macOS work is deferred until those build machines exist.

## Earlier Tauri version

VietBrowser was first prototyped on Tauri 2 with WebView2 (a Linux development build, version 0.1.0). That work is paused, and its code, specs and git history are kept outside this repository (branch `m1-linux`). Its requirements feed this project through the carry-over review (task 6.1).

## Layout

| Path | Contents |
|---|---|
| `openspec/` | OpenSpec configuration and changes (the plan) |
| `docs/product/` | Capability map and roadmap. They still describe the Tauri plan until task 6.3 updates them |

The fork's own directories (`fork/` and `tools/chromium-build/`) arrive with the first tasks.
