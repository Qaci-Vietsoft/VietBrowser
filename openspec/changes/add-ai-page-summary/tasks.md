# Tasks

**Status tags.** These are the same as in `establish-chromium-fork`.
- `READY`: can start now.
- `BLOCKED: <tasks>`: waits for those tasks.
- `OWNER`: needs an owner decision.
- `DEFERRED: <prerequisite>`: needs a machine or a change the project does not have yet. A deferred task is never reported as passed.

**Evidence.**
- A scenario counts as verified only when one of these was run on the platform the scenario names:
  - a test;
  - a recorded manual procedure.
- Tests carry `covers: <capability>/<requirement-slug>#<scenario-slug>` comments, with `ai-page-summary` or `model-gateway` as the capability.
- The results and timings of every build, test and check go in `docs/architecture/fork-gates.md`, under a heading for this change.
- Test data is synthetic: made-up `.test` sites, titles and Vietnamese and English text.
- Automated tests never call a paid provider. Only task 5.2 does, with the developer's own key and agreement.
- The key is never pasted into a chat, a command line, a log or a file in the repository.

```mermaid
flowchart LR
  G1["1 Gateway"] --> G5["5 Integration"]
  G2["2 Browser core"] --> G3["3 Panel and patch"]
  G1 --> G3
  G3 --> G4["4 Windows"]
  G3 --> G5
```

## 1. Gateway

- [x] 1.1 `READY` Create `services/ai-gateway/` with package `vbai` (design D2, D3, D4, D11):
  - `vbai.config`: the key file parser, the permission check, the credential order, the limits;
  - `vbai.server`: `GET /v1/info`, `POST /v1/summary`, the error codes and the hourly limit;
  - the logging policy;
  - `vbai.fake` and `--test-mode`.

  Pin `anthropic` and its dependencies in `requirements.txt`, and install them in `~/.venvs/vietbrowser-ai`. Add `services/ai-gateway/tests/` with `unittest` tests. Each test injects the fake model or a fake SDK client. They cover:
  - `model-gateway/provider-key-held-by-the-gateway-only#key-file-readable-by-others` and `#errors-do-not-reveal-the-key`;
  - `nothing-identifying-is-logged#log-after-a-summary` and `#test-mode-with-a-real-provider`;
  - `limits-on-size-and-use#hourly-limit` and `#text-over-the-limit`;
  - `local-by-default-in-development#default-listening-address`.

  Verify that the tests pass with no network access (`python3 -m unittest discover -s services/ai-gateway/tests`), and that `python3 -m vbai.server --test-mode` answers `/v1/info` and `/v1/summary` with `curl`. Record the times.
- [x] 1.2 `BLOCKED: 1.1` Add `vbai.claude` (design D5). First read the `claude-api` skill's `python/claude-api/README.md` and `streaming.md` for the SDK calls. Build the request:
  - the model from settings;
  - `max_tokens` from settings;
  - effort `low`;
  - a plain-text `document` block with citations;
  - server-side fallbacks only for models that support them.

  Use the streaming call and keep only the final message. Turn the answer into points:
  - split at "- ";
  - keep the `cited_text` of each point;
  - drop points with no citation;
  - remove web addresses;
  - map `refusal`, authentication errors and network errors to their error codes.

  Add unit tests with a fake SDK client and recorded answer shapes, for:
  - `provider-and-model-from-settings#default-model`, `#model-changed-in-the-key-file` and `#provider-name-for-consent`;
  - `sends-providers-only-what-the-browser-sent#instructions-hidden-in-the-page` and `#provider-refuses`;
  - the fallback parameter per model.

  Verify that the tests pass and make no network call. Record the times.
- [x] 1.3 `BLOCKED: 1.1` Write `docs/development/ai-gateway.md` covering:
  - creating the key file with owner-only permissions, without the key passing through the shell history;
  - signing in with `ant auth login` instead, with the warning about Claude Code's own `/login`;
  - choosing the model;
  - starting the gateway, in test mode and for real;
  - launching a `linux-dev` build with `--vietbrowser-ai-gateway-url`;
  - what a summary costs.

  Verify that every test-mode command in the guide runs as written.
- [x] 1.4 `READY` Add an Anthropic key pattern (`sk-ant-`) to `KEY_PATTERNS` in `fork/scripts/verify.py` (design D12). Add tests in `fork/scripts/tests` that:
  - find a synthetic key in a sample file and name its kind;
  - scan the repository's tracked files and find none.

  This covers `model-gateway/provider-key-held-by-the-gateway-only#build-and-repository-without-the-key`, together with task 5.1's `verify.py keys` run on the build. Verify that the `fork/scripts` tests pass, then run `verify.py keys` on the current `linux-dev` output. Record the times.

## 2. Browser core

- [x] 2.1 `READY` Check that `optimization_guide::GetAIPageContent()` extracts text in a `linux-dev` (non-branded) build (design D6). Use a throwaway browser test on a local page with a heading, a list, a table, a text field holding a value, and a password field in a same-origin frame.
  - If it works, add `//vietbrowser/browser/ai_summary` with the extraction: text in document order, form values skipped, the password-field check, and cutting at a paragraph or sentence end.
  - If it does not, use the isolated-world fallback of D6 and record why.

  Add browser tests for:
  - the extracted text;
  - the absence of the field value;
  - password detection, including in the frame;
  - cutting at the limit.

  Verify `gn check` for the new target, the build, and the tests (headless). Record which method was chosen, and the times.
- [x] 2.2 `BLOCKED: 2.1` Add to `//vietbrowser/browser/ai_summary`:
  - **the configuration** (design D10): the GN argument `vietbrowser_ai_gateway_url` in `config.gni`, under the HTTPS assertion, and the development switch `--vietbrowser-ai-gateway-url`;
  - **the availability rule** for profiles and pages;
  - **the gateway client** (D4): no cookies, no referrer, a timeout, JSON parsing, the error codes, and `unreachable`;
  - **the consent store** (D8): the list pref keyed by schemeful site, remembering and removing.

  Add unit tests for the client's parsing and error mapping and for the consent store. Verify these:
  - the tests pass;
  - `gn check` passes;
  - `gn gen` of a release configuration with `vietbrowser_ai_gateway_url = "http://ai.example.vn"` fails and names the address (`model-gateway/local-by-default-in-development#release-build-with-a-plain-http-address`). Run it in the build container and record the output.

  Record the times.
- [x] 2.3 `BLOCKED: 2.1` Add the feature's strings to `app/vietbrowser_ui_strings.grd`, with Vietnamese in `vietbrowser_ui_strings_vi.xtb` and IDs from `fork/scripts/xtb_ids.py`. The strings cover:
  - the menu items;
  - the panel's states: asking for consent, working, the summary, the cut-text notice, not available here and why, and each error;
  - the settings section.

  Verify `verify.py strings` and the build.

## 3. Panel and patch

- [x] 3.1 `BLOCKED: 2.2, 2.3` Add the WebUI page `chrome://vietbrowser-summary` and its page handler (design D9; the handler uses `chrome.send`, not Mojo, as D9 records). The page:
  - shows model text with `textContent` only;
  - builds the only links itself, for the sources.

  Write the patch `ai-page-summary-side-panel`, numbered `0036`, with:
  - the tab-scoped side panel entry and its action;
  - the app menu item and the context menu item, shown only when the feature is available for the page;
  - the WebUI config.

  Give the patch the standard header and add it to `series`. Verify these, and record the build times and the footprint:
  - `apply.py` applies the series;
  - `apply.py --check` reports nothing to write;
  - every patch checks on its own;
  - `gn check` passes for the touched targets;
  - `linux-dev` builds `chrome` and `vietbrowser_browser_tests`.

  Open the panel in the built browser against the test-mode gateway, in Vietnamese and in English. Save the screenshots under the scratchpad.
- [x] 3.2 `BLOCKED: 3.1` Add the settings section (on the AI page of settings, in place of Chromium's card about Google's AI features; patch 0037, design D8):
  - "unavailable in this version", with its reason, when no address is set;
  - otherwise, the list of remembered sites, each with a remove button.

  Verify it in the built browser in both states.
- [x] 3.3 `BLOCKED: 3.1` Make the sources work (design D7; Chromium's own text directive handling works, so no fallback was added). Build the text directive from a source, and navigate the tab within the same document. Check on a local page that the tab scrolls to the passage and highlights it without reloading. If it does not, add D7's isolated-world highlight fallback, and record which method is used and why. Verify with a browser test that checks:
  - the scroll position;
  - the highlight;
  - that no new document loaded.
- [x] 3.4 `BLOCKED: 3.2, 3.3` Add `fork/src/vietbrowser/test/ai_page_summary_browsertest.cc` (design D12; 21 tests, none skipped under headless). It uses an `EmbeddedTestServer` fake gateway, which records every request, and local `.test` pages. It has a test for every scenario of `ai-page-summary`:
  - `summary-on-request#summary-from-the-app-menu` and `#reading-a-page-sends-nothing`;
  - the same summary from the page context menu, through `RenderViewContextMenu::ExecuteCommand`. The requirement names both menus, and this path stopped the browser before task 3.1 fixed it;
  - `shown-as-unavailable-without-a-gateway#build-without-a-gateway-address`;
  - `consent-per-site-naming-the-provider#first-summary-on-a-site`, `#declined`, `#remembered-for-the-site` and `#removed-in-settings`;
  - `only-the-pages-text-is-sent#what-a-request-carries` and `#long-page`;
  - `not-offered-where-the-page-may-be-private#incognito-window`, `#sign-in-page` and `#warning-page`;
  - `short-summary-in-vietnamese#english-page` and `#markup-and-links-in-the-answer`;
  - `a-source-for-every-point#jump-to-the-source` and `#point-without-a-source-in-the-page`;
  - `clear-messages-when-no-summary-is-made#gateway-not-running` and `#request-limit-reached`.

  Verify that they pass in both of these modes, and record the times:
  - under X11 with one job, 3 runs in a row with no retries;
  - headless, where tests that need a real display skip with their reason.

- [x] 3.5 `BLOCKED: 3.4` At the owner's request of 2026-12-16, draw the panel with the VietSoft pack's components, not only its tokens (design D9): Card, Button (the step's action is `.cta`, "Không gửi" is `.secondary`), Message for the note, the unavailable and failed steps, and Badge for the point numbers. Keep the class names the browser tests use. Update `SummaryPanelContrastTest`. Verify:
  - `fork/scripts` tests, and the summary browser tests on Linux and in Windows 11;
  - screenshots of every step in light and dark mode, and of a summary in the Windows 11 browser against the test-mode gateway (no paid call).
  Done 2026-12-16: every check passed (fork-gates record of that day). The panel's states were drawn from a static copy of the page with sample text; the Windows 11 run used the test-mode gateway.

## 4. Windows

- [x] 4.1 `BLOCKED: 3.4` Build `win-dev` (`//chrome:chrome`, `vietbrowser_browser_tests`, `vietbrowser_unittests`) and stage it in the Windows 11 virtual machine. Run `vietbrowser_unittests` and `vietbrowser_browser_tests --gtest_filter=AiPageSummary*` there, with `--interactive`. Verify that every test passes and none is skipped. Record the times in the fork-gates entry. The manual run with a real key stays Linux-only in this change.
  Done 2026-12-15: 37 of 37 `AiPageSummary*` and `AiSummary*` tests and 93 of 93 unit tests pass in Windows 11, with none skipped. At the developer's request, the manual run with the key was also done on Windows (task 5.2), with a video.

## 5. Integration

- [x] 5.1 `BLOCKED: 1.2, 1.3, 1.4, 3.4` On Linux, run:
  - the full `vietbrowser_browser_tests` (headless, and the skipped tests under X11) and `vietbrowser_unittests`;
  - all `fork/scripts` tests and the gateway's tests;
  - `apply.py --check`;
  - `verify.py strings` and `verify.py keys` on the `linux-dev` output.

  Update the documents:
  - the capability map's section E: the summary slice delivered here, and what stays in rows 14 and 16;
  - roadmap rows 14 and 16, with a link to this proposal;
  - `background-connections` notes, if any connection list mentions AI;
  - a fork-gates entry with every result, time and the new footprint.

  Verify that nothing failed, and that nothing was skipped without a recorded reason.
  Done 2026-12-15, after the fix of task 5.2: every run passed. The 12 tests that skip under headless need a window system, and all of them pass under X11. The 2 skipped Python tests need `cryptography`. The connection list has no AI entry and needs none.
- [x] 5.2 `BLOCKED: 5.1` Manual run with the developer's key (design D12). It needs the key file of `docs/development/ai-gateway.md` and the developer's go-ahead for the cost, about 0.03 USD per summary with `claude-opus-5-5`.
  1. Start the gateway for real.
  2. Launch `linux-dev` with the switch.
  3. Summarize one synthetic Vietnamese page and one synthetic English page, both served locally.
  4. Choose a source in each.

  Record in fork-gates:
  - the model;
  - the time from the click to the summary;
  - the token counts;
  - whether every point had a source that jumped to the right sentence;
  - a screenshot.

  Verify that the gateway's log holds no page text, title or address.
  Done 2026-12-15, before 5.1's runs, with the developer's go-ahead and a 1 USD budget. Four summaries cost about 0.079 USD: the two pages on Linux, then on Windows with a video. Choosing several sources left the earlier highlights on the page; the fix and its test are in design D7.
  Also on 2026-12-15, at the developer's request, four runs on a real page: a search for "công ty FPT" in Windows 11, then a summary of the Vietnamese Wikipedia article (about 0.083 USD each, so about 0.41 USD in all). In the first run, two sources were highlighted from the page's title and its table of contents on. The next two runs each found one more case where a source was not highlighted: Wikipedia's edit links, and a no-break space. In the fourth, all 8 sources were highlighted within their passages. The fixes and their tests are in design D7.

## Workflow follow-up

- **Before any release with this feature,** all of these must happen:
  - the owner answers Q3 (owner question 33);
  - the owner approves a provider agreement;
  - FPT's legal team reviews sending page text to a provider abroad;
  - a production gateway with authentication replaces the development one (row 14).
- **Row 16 (`add-ai-page-assistant`)** adds questions and answers about the page, and checks the p50 ≤ 4 s latency target for release.
- **Archive the change** after review.
