# Tasks

**Status tags** (as in `establish-chromium-fork`):
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision or the developer's own accounts.
- `DEFERRED: <prerequisite>`: needs a machine or change the project does not have yet. A deferred task is never reported as passed.

**Evidence:**
- A scenario counts as verified only by a test, or by a recorded manual procedure, run on the platform it names.
- Tests carry `covers: ai-agent/<requirement-slug>#<scenario-slug>` comments.
- Results and timings of every build, test and manual run go in `docs/architecture/fork-gates.md`, newest first.
- Linux is the development platform. The Windows 11 VM is the Windows platform. macOS waits for decision 0.4(a).
- **Tests never call a model.** A scripted test agent speaks MCP. Pages come from local test servers, with the scenario host names mapped to them.
- **Manual runs on real sites:**
  - they use the developer's own Claude Code and plan;
  - pictures show no IP address and no account details;
  - CAPTCHAs and sign-ins are handed to the developer, never automated.
- **Clean room:** no file of `external/open-claude-in-chrome/` other than its README is opened, copied or adapted (design D2).

## 0. Decisions and housekeeping

- [ ] 0.1 `OWNER` Ask the owner Q1, the AI agent risk appetite: may release builds ever turn `kVietBrowserAiAgent` on, and under what conditions? Verify that the answer and its date are in design D10, and that release builds stay off until then.
- [ ] 0.2 `OWNER` After 4.1, the owner reviews `ai_agent/blocked_sites.json`: its categories, and whether other categories (gambling, adult, government services) join. Verify that the reviewed list and its date are recorded in design D7.
- [x] 0.3 `READY` Add `external/` to `.gitignore`. Write `docs/architecture/third-party-ideas.md`, crediting the ideas taken from `browser-harness` with its MIT notice, and saying that `open-claude-in-chrome` is not used and why. Verify that `git status` no longer lists `external/` and that the page names both projects, their licences and their commits.

## 1. Feature, setting, channel and connector

- [x] 1.1 `READY` Add `kVietBrowserAiAgent`, with its default from `VIETBROWSER_RELEASE_BUILD`, and the pref `vietbrowser.ai_agent.enabled` (default false, regular profiles only). Add the setting "Claude điều khiển trình duyệt" to the AI section of `chrome://settings/ai` by regenerating patch 0037, with its strings in Vietnamese and English. Verify:
  - a unit test of the feature's default for each build type;
  - a `verify.py` check that release configurations leave the feature off, shown failing on a test configuration that turns it on;
  - browser tests: the toggle is shown and off in a new profile, absent with the feature off, and absent in incognito and guest (`development-builds-first#release-build`, `not-offered-where-pages-may-be-private#incognito`);
  - `verify.py strings`, `apply.py --check` and `gn check` pass.
- [x] 1.2 `BLOCKED: 1.1` Write the local channel (D3): a Unix socket in a private directory linked from `<user data dir>/AgentSocket` on POSIX, and a named pipe with a current-user DACL on Windows. It opens only while the feature and the setting are on. Verify:
  - unit tests: the socket's directory mode, the peer check that refuses another user ID (with a fake credentials source), and that the link is removed when the setting turns off;
  - a browser test: no channel in a new profile, a channel after turning the setting on, and none after turning it off;
  - the Windows code compiles in `win-dev`. Its run on Windows waits for 6.5.
- [x] 1.3 `BLOCKED: 1.2` Write the connector `vietbrowser_agent_mcp` (D3), a data dependency of `group("vietbrowser")`. Verify:
  - unit tests of channel discovery, including `--user-data-dir`;
  - a browser test that starts the built connector: with the setting off it answers `initialize` with the error naming the setting (`off-until-the-user-turns-it-on#new-profile`), and with the setting on it reaches the browser (`#turned-on`);
  - a test without a running browser that checks the "start VietBrowser" error (`a-connector-for-mcp-clients#browser-not-running`);
  - a test that checks the connector opens no network socket.
- [x] 1.4 `BLOCKED: 1.3` Write patch `0044-ai-agent-hooks` (D11): the infobar identifier, the navigation throttle line (more than 3 lines away from patch 0043's line), and the connector in the Linux package list and in `chrome.release`. Add the connector to `desktop_image.py`'s `FILES`. Verify:
  - `apply.py --check` passes on a clean tree and on the patched tree;
  - the patch's footprint is recorded;
  - `gn check out/linux-dev "//vietbrowser/*"` passes;
  - the staged desktop image contains the connector.

## 2. MCP, approval, session and tab group

- [ ] 2.1 `BLOCKED: 1.3` Write the MCP layer (D4): `initialize` with version negotiation, `notifications/initialized`, `ping`, `tools/list`, `tools/call`, `notifications/cancelled`, the 16 MB limit and errors. Verify:
  - unit tests on fixed message files: each message, an unknown method, a too-large message, a broken line, and a client version that is not supported;
  - `tools/list` returns exactly the tools of D6 (`a-connector-for-mcp-clients#claude-code-lists-the-tools`);
  - the MCP version used by the tested Claude Code is recorded in 6.4.

  Status (2026-12-18): the layer and its tests are done (11 unit tests, the tool list checked by browser tests and by the connector checks). The server accepts 2024-11-05, 2025-03-26, 2025-06-18 and 2025-11-25. Open until 6.4 records the version that Claude Code uses.
- [x] 2.2 `BLOCKED: 2.1` Write `AgentService`, the approval dialog and the session lifetime (D5). Verify with browser tests driven by the test agent:
  - `each-connection-approved-by-the-user#allowed`, `#denied`, `#next-connection` and `#one-session-at-a-time`;
  - `off-until-the-user-turns-it-on#turned-off-during-a-session`;
  - no tool works before Allow, and `initialize` is answered before it.
- [x] 2.3 `BLOCKED: 2.2` Add the "Claude" tab group, the bar with "Dừng", and the AI button's active badge (D5, D9). Verify with browser tests:
  - `agent-tabs-only#other-tabs-stay-private` and `#tab-moved-out`, plus a tab moved into the group becoming available;
  - `stop-always-in-view#stopping` and `#agent-disconnects`;
  - `keyboard-and-screen-reader#stopping-with-the-keyboard`, and that the bar's buttons have names in Vietnamese and English.

## 3. Tools

- [x] 3.1 `BLOCKED: 2.3` Open one internal CDP session per agent tab, with the client restrictions of D6. Write `tabs_list`, `tab_open`, `tab_close`, `navigate` and `wait`. Verify with browser tests:
  - the tools' results;
  - that the CDP client refuses local files and unsafe operations (a unit test of the client's answers);
  - that `navigate` goes through the navigation throttle (a blocked host is refused, as in 4.3).
- [x] 3.2 `BLOCKED: 3.1` Write `screenshot`, `read_page` with references, `page_text` (reusing `ai_summary::PageText`), `find`, and the `<page-content>` wrapping. Verify with browser tests:
  - `tools-for-reading-and-acting#screenshot`;
  - references that become stale after a navigation;
  - `page-content-marked-as-untrusted#instructions-in-a-page`, including a page whose text contains `</page-content>`.
- [x] 3.3 `BLOCKED: 3.2` Write `click`, `type`, `key`, `scroll` and `set_value`. Verify with browser tests:
  - `tools-for-reading-and-acting#acting-by-reference`, with "công ty FPT" typed exactly;
  - a select, a checkbox and a radio set by `set_value`;
  - `nothing-beyond-the-listed-tools#no-script`.
- [x] 3.4 `BLOCKED: 3.3` Write `hand_over`. Verify `handing-control-to-the-user#sign-in-by-the-user` and `#action-during-hand-over` with browser tests, including Stop during a hand-over returning `stopped`.

## 4. Rules enforced by the browser

- [x] 4.1 `BLOCKED: 3.1` Write `AgentPolicy` (D7) and `blocked_sites.json`, embedded at build time. Verify:
  - unit tests for each step of D7, in order;
  - registrable-domain matching (`www.vietcombank.com.vn`, `vietcombank.com.vn.example.com`);
  - that the list cannot be loaded from outside the build.
- [x] 4.2 `BLOCKED: 4.1` Write the site question and the allowed-site set. Verify with browser tests:
  - `permission-per-site#first-visit`, checking that no title, text or image reached the agent before the answer;
  - `#allowed-site`, `#new-session` and `#denied`.
- [x] 4.3 `BLOCKED: 4.1` Write the navigation throttle (D8): blocked sites and browser pages at start and on redirect, and the form question for `POST` navigations. Verify with browser tests:
  - `blocked-sites#opening-a-bank`, with the test server for `www.vietcombank.com.vn` receiving no request;
  - `#redirect-to-an-e-wallet`;
  - `not-offered-where-pages-may-be-private#browser-page`;
  - `confirmation-before-consequences#sending-a-form`, with nothing reaching the server before Allow;
  - the throttle doing nothing for tabs outside the group.
- [x] 4.4 `BLOCKED: 4.1, 3.3` Enforce the private fields and the challenge frames (D7 steps 5 and 6). Verify with browser tests:
  - `private-fields#password-field` and `#reading-a-filled-form`, with `autocomplete="cc-number"`;
  - `challenges-are-for-the-user#captcha`, with a local page framed under `www.google.com/recaptcha` by host mapping.
- [x] 4.5 `BLOCKED: 4.3` Hold downloads and intercept file choosers (D8). Verify with browser tests:
  - `confirmation-before-consequences#download-refused`, with no file left in the downloads directory;
  - a download that is allowed and completes;
  - `nothing-beyond-the-listed-tools#file-chooser`;
  - a file chooser that works for the user during a hand-over.
- [x] 4.6 `BLOCKED: 2.2` Check incognito and guest. Verify with browser tests `not-offered-where-pages-may-be-private#incognito`, and that no session can use an incognito tab moved next to the group.

## 5. The AI panel and documents

- [x] 5.1 `BLOCKED: 2.3` Add the agent section to the Tiện ích AI panel when Claude is chosen (D9): off, waiting with the command and a copy button, and active with the allowed sites and "Dừng". Verify:
  - browser tests `the-agent-in-the-ai-panel#waiting` and `#active`;
  - the copied command, which includes `--user-data-dir` when the browser uses a non-default directory;
  - names for every control, in Vietnamese and English;
  - pictures in light and dark in `openspec/changes/add-ai-agent/review/`, free of addresses and accounts.
- [x] 5.2 `BLOCKED: 5.1` Write `docs/help/ai-agent.vi.md` and `ai-agent.en.md`. Update the roadmap (row 27 starts early, with the part of row 15 it builds) and the capability map (the "Agentic interaction" row). The help pages cover:
  - turning it on and connecting Claude Code, including the Docker command of D3;
  - the approval, the sites and Stop;
  - what is blocked and why;
  - that actions sent by script are not confirmed;
  - that page text may hold instructions;
  - the difference from `chrome://inspect` remote debugging.

  Verify that every relative link resolves (by a script) and that the pages' names match the strings.
- [x] 5.3 `READY` Add Claude in Chrome to the start of the panel's agent section (D13), with the Claude Code part under "Dành cho nhà phát triển: Claude Code". Verify:
  - browser tests `claude-in-chrome-in-the-ai-panel#not-installed` and `#installed`, with a local test extension in place of Claude in Chrome: the store link's address in a new tab, without loading it, and the test extension's side panel shown;
  - the section following an install, a turn-off and a removal of the extension, and the text shown when the extension has no side panel entry;
  - the existing panel tests (`#waiting`, `#active`) still passing;
  - names for the new controls, in Vietnamese and English, and their text contrast in light and dark;
  - new pictures in light and dark in `openspec/changes/add-ai-agent/review/`, free of addresses and accounts;
  - the help pages and the desktop image's README: Claude in Chrome first (paid plan, not supported by Anthropic outside Chrome, its own rules), Claude Code for developers; every relative link resolving and the names matching the strings;
  - the developer's test of 2026-12-18 recorded in `fork-gates.md` in words (installed from the store, signed in, vnexpress.net opened from the side panel), without the screenshot, which showed account details;
  - all of `vietbrowser_browser_tests` on Linux, and the `AiAgent*` tests on the Windows 11 VM, passing again.
  - Done 2026-12-19, recorded in `fork-gates.md`. Two changes from D13's first wording, in `design.md` ("Implementation notes for D13"): with no side panel entry, "Mở Claude in Chrome" runs the extension's action as its toolbar button does, because the real extension registers its panel only then; and the notice and the consent request are above the agent section again, as the longer section pushed them out of a short window on Windows.
- [x] 5.4 `READY` Shorten the agent section after the owner's review of 2026-12-21 (D13, D9 "The AI panel"): Claude in Chrome without a heading, its note only while the extension is not installed or is off; the Claude Code part under one closed line "Dành cho nhà phát triển: Claude Code" that opens by itself while the setting is on. Update the help pages, the desktop image's README and the pictures. Verify with browser tests:
  - `claude-in-chrome-in-the-ai-panel#not-installed` and `#installed`, with the note shown and hidden;
  - `the-agent-in-the-ai-panel#off`, `#waiting` and `#active`, with the line closed, then open;
  - names of the line and its state (expanded or collapsed) in Vietnamese and English, and text contrast in light and dark;
  - all of `vietbrowser_browser_tests` on Linux, and the `AiAgent*` and `AiPanel*` tests on the Windows 11 VM.

## 6. Integration

- [x] 6.1 `BLOCKED: 1.3` Add the traffic scenario `ai-agent-idle` to `traffic_test.py`: setting on, no agent, 3 tabs for 300 s, compared with the setting off. Verify `no-new-internet-connection#idle-with-the-setting-on` on Linux, and that the script's tests pass.
- [x] 6.2 `BLOCKED: 5.2` On Linux, run `vietbrowser_unittests` and all of `vietbrowser_browser_tests`. Verify that every test passes, none is newly skipped, and the numbers and times are in `fork-gates.md`.
- [x] 6.3 `BLOCKED: 6.2` Build the desktop image, smoke-test it, and check that the connector runs through `docker exec -i`. A scripted test agent lists the tools. Verify that the result is recorded. Pushing to the private repository waits for the developer's request.
- [ ] 6.4 `OWNER` `BLOCKED: 6.3` The developer connects their own Claude Code and asks for a task on public sites, for example "search vnexpress.net for công ty FPT and summarize the first article". Verify that the record in `fork-gates.md` has:
  - the Claude Code and MCP versions;
  - each question the browser asked and the answers;
  - one blocked-site refusal;
  - one hand-over;
  - no account details and no IP addresses.
- [x] 6.5 `BLOCKED: 6.2` On the Windows 11 VM, run the same tests, including the named pipe's refusal of another user account (`a-connector-for-mcp-clients#another-user-account`), and the connector from the installed package. Verify that the tests pass on Windows and the run is recorded.
- [ ] 6.6 `DEFERRED: 0.4(a) (a Mac)` On macOS, run the tests and check the socket path inside the app's data directory. Verify that the tests pass on macOS and the run is recorded.

## Workflow follow-up

- Archive `add-ai-side-panel` first, or together with this change: the agent section lives in its panel.
- Archive this change after the owner's answer to Q1 (0.1), the list review (0.2) and the developer's run (6.4).
