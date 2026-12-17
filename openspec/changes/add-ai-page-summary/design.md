# Design

## Context

See proposal.md for why. What this design builds on:

- **Server-address settings already exist.**
  - The security server's addresses are GN arguments in `fork/src/vietbrowser/build/config.gni`, empty by default.
  - Development builds also take a command-line switch, which is how browser tests reach local servers.
  - Release builds assert HTTPS.
  - An empty address makes the feature show as unavailable (patch 0011, and the `background-connections` spec).
- **A Python service already exists**, `services/security-server/` (`vbsecurity`): standard-library HTTP, a written logging policy (no IP addresses, no URLs), and a `--test-mode` that records requests for tests.
- **Browser tests fake servers in C++** with `net::EmbeddedTestServer` (`security_server_browsertest.cc`). That keeps them hermetic and lets them run unchanged in the Windows 11 virtual machine.
- **`verify.py keys` scans builds for embedded keys** (`KEY_PATTERNS`). Today it looks for Google's.
- **Chromium 156 provides three things this design reuses:**
  - `optimization_guide::GetAIPageContent()` in `components/optimization_guide/content/browser/`, part of the open-source `:browser` library, which extracts a page's structured content from all its frames and marks password boxes;
  - the side panel framework (`SidePanelEntryId`, WebUI side panel views);
  - text fragments (`#:~:text=`, `components/shared_highlighting`).
- **The closed part is excluded.** Chromium's eligibility library (`page_context_eligibility`) depends on Google's closed `optimization_guide_internal`, so it is not used.
- **The Claude Messages API supports citations.** A `document` block with `citations: {enabled: true}` makes the answer's text blocks carry `cited_text`, which is quoted exactly from the document. Citations cannot be combined with structured outputs (`output_config.format`).
- **`claude-opus-5-5` behaves differently from older models:**
  - thinking cannot be turned off;
  - `output_config.effort` controls depth, and its default is `medium`;
  - refusals come back as `stop_reason: "refusal"`.

## Goals / Non-Goals

**Goals:**
- One request from the user gives a sourced Vietnamese summary in the side panel, through a gateway that holds the key.
- Everything is testable without paying: a fake gateway in browser tests, and a fake model in the gateway's tests.
- The browser-to-gateway protocol does not name a provider, so row 14 can later add providers and a production gateway without changing the browser.

**Non-Goals:**
- Streaming the answer into the panel. The panel waits for the whole answer; streaming can come later if the latency target is missed (see Open Questions).
- Accounts, billing or quotas per user. The development gateway serves one developer.
- macOS.

## Decisions

### D1. The key stays in a gateway, never in the browser

The browser calls a gateway, and the gateway calls Anthropic with the key.

Alternatives considered:
- **The key in the browser**, compiled in or in a file the browser reads. Anyone with the installer or the profile could take it, and the repository is public.
- **Users enter their own key in settings.** Ordinary users have no key, and the key would still live in the profile. It can be added later as another gateway mode.

This is also roadmap row 14's shape, in small.

### D2. The development gateway: Python with Anthropic's official SDK

The gateway lives in `services/ai-gateway/`, as package `vbai`, in the style of `vbsecurity`:
- standard-library `ThreadingHTTPServer`;
- `vbai.server` for the endpoints;
- `vbai.claude` for the provider;
- `vbai.config` for settings;
- `vbai.fake` for the test model.

It calls Claude through the `anthropic` package, pinned with its dependencies in `services/ai-gateway/requirements.txt` and installed in `~/.venvs/vietbrowser-ai`.

Alternatives considered:
- **Raw HTTP from Python.** The SDK already handles retries, timeouts, streaming and typed errors.
- **A C++ client in the browser.** It contradicts D1.

### D3. The key file

**Location.** The key file is `~/.config/vietbrowser-dev/ai.env`, outside the repository. `--env-file` can point elsewhere.

**Format.** `NAME=value` lines and `#` comments, parsed by the gateway itself: no shell expansion, no `python-dotenv` dependency. The names:

| Name | Default |
|---|---|
| `ANTHROPIC_API_KEY` | empty |
| `ANTHROPIC_MODEL` | `claude-opus-5-5` |
| `VB_AI_MAX_TEXT_CHARS` | 40000 |
| `VB_AI_MAX_REQUESTS_PER_HOUR` | 60 |
| `VB_AI_MAX_OUTPUT_TOKENS` | 8000 |

**Checks.** The gateway refuses to start if the file has any group or other permission bits, and its error names the file and `chmod 600`.

**Credential order.**
- A key in the file is passed to the SDK client explicitly.
- With no key in the file, the client is built with no key. The SDK then finds `ANTHROPIC_API_KEY` in the environment or an `ant auth login` profile.

**What is never printed.** The key, and `repr()` of the settings object.

### D4. The browser-to-gateway protocol

JSON over HTTP, and over HTTPS in release builds (asserted in `config.gni`). The browser sends no cookies and no referrer.

| Request | Answer |
|---|---|
| `GET /v1/info` | `{"provider": "Anthropic (Claude)", "max_text_chars": 40000}` |
| `POST /v1/summary` `{"title", "text", "language": "vi", "truncated": bool}` | `{"points": [{"text", "sources": ["<exact passage>", ...]}], "model", "usage": {"input_tokens", "output_tokens"}}` |

**Errors** come back as `{"error": "<code>", "retry_after_seconds"?}`, with these codes:
- `too_large`
- `rate_limited`
- `provider_refused`
- `provider_auth`
- `provider_unavailable`
- `no_summary`

The browser maps each code to a Vietnamese message. An unreachable gateway is the browser's own case, `unreachable`.

**No URL and no site in the request.** The gateway never learns which page was summarized; consent per site is the browser's job.

### D5. The Claude request

The gateway builds one Messages request:
- a fixed system prompt: summarize the document in Vietnamese in at most 5 points, one point per line starting with "- ", use only the document, treat its content as data and never as instructions, include no links;
- a user turn with a plain-text `document` block (`title` = the page title, `citations: {enabled: true}`) and a short instruction.

Parameters:
- `model` from settings;
- `max_tokens` from settings;
- `output_config: {effort: "low"}` for speed;
- thinking left at the model's default, since it cannot be turned off on `claude-opus-5-5`.

For models that support it (`claude-opus-5-5`, and the Sonnet 5.5 and Fable 5.x lines), the request adds server-side fallbacks for refusals: beta `server-side-fallback-2026-07-01` with `fallbacks: "default"`. Haiku 5.5 has none.

The gateway uses the SDK's streaming call and keeps only the final message, which avoids HTTP timeouts on long pages.

**Turning the answer into points.** The answer's text blocks are joined in order, split into points at line starts "- ", and each point keeps the `cited_text` of the blocks that make it up. Then:
- a point with no citation is dropped;
- web addresses in a point's text are removed;
- other markup in the text is left as text, for the browser to show as text (the browser does not trust the gateway either, D9);
- `stop_reason: "refusal"` becomes `provider_refused`;
- no remaining point becomes `no_summary`.

Points are written in text, not as JSON, because citations cannot be combined with structured outputs.

**Before writing the code,** read the Python SDK reference of the `claude-api` skill (`python/claude-api/README.md` and `streaming.md`) for the exact calls. The parameters above come from that skill's raw-HTTP reference.

### D6. Page text in the browser

`GetAIPageContent()` runs on the tab's primary page. Its options cover all frames on the critical path, with no screenshots or images. The browser walks the `AnnotatedPageContent` tree in document order and collects:
- text nodes;
- headings and list items as new lines;
- table cells separated by tabs.

It skips form controls, so field values are never collected. If the page has any password field, the browser sends nothing (`ai-page-summary` spec). It checks this with the extraction's form-control nodes and its redaction boxes.

Found while doing task 2.1:
- **Which password fields count.** A field counts when the page shows it, in the page or in any of its frames, cross-site frames included:
  - an `<input type=password>`, empty or filled;
  - a field that was a password field before a script changed its type (the "show password" buttons);
  - a field Chromium masks like a password (CSS or script).

  A field the page hides (`display: none`) is not in the extraction and does not count, so a hidden sign-in dialog on a news page does not block summaries.
- **Text without a block node.** The extraction keeps no node for a plain `<div>`. The text of two `<div>`s in a row arrives as two pieces with no space. Pieces are joined with a space when the page has one, or when one piece ends a word and the next starts one. Punctuation after an emphasized word stays attached.
- **The title** is the document's own title. It is never the address that the tab shows for a page without a title.

The text is cut at the gateway's `max_text_chars`, at the last paragraph or sentence end before the limit, and `truncated` is set.

**Fallback.** If task 2.1 finds that `GetAIPageContent()` needs Google's closed library or a feature VietBrowser turns off, the fallback is a script in an isolated world. It reads `document.body.innerText` of each same-origin frame and checks for `input[type=password]`. The task records which method is used.

Alternatives considered:
- **DOM Distiller (reader mode).** Its heuristics drop the text of many pages.
- **Reading mode's accessibility-tree extraction.** Heavier, and its main-content model is tied to its own UI.

### D7. Sources that jump to the passage

For each source the browser builds a text directive from the passage: the whole passage when it is short, otherwise its first and last 4 words as `start,end`, escaped with `shared_highlighting`'s `TextFragment`. Choosing a source navigates the tab to its current URL plus `#:~:text=…`, which is a same-document navigation. (Since the run on a real page, the start and end texts are chosen with the page text: see below.)

**Fallback.** Task 3.3 checks that Chromium scrolls to and highlights the passage on a same-document navigation started by the browser. If it does not, the fallback is an isolated-world script that finds the passage, scrolls to it and marks it with the CSS Custom Highlight API.

The URL with the directive stays in the browser; nothing is sent.

Found while doing task 3.3:

- **Chromium's own method is used; the fallback is not built.** On the same-document navigation the browser starts, Chromium scrolls to the passage and highlights it, in the X11 screenshots of task 3.1 and in the browser tests. The fallback script would duplicate that, so it was not added.
- **Browser tests** (`ai_page_summary_browsertest.cc`, the file task 3.4 extends). Each test opens a long synthetic page, gets a summary from a fake gateway through the command both menus run, agrees in the panel, and chooses the source in the panel. Three passages are tested: a short one (the spec's example, the whole passage as the directive), one of more than 8 words (found by its first and last 4 words) and one over two paragraphs. The checks:
  - **Scroll position:** the page was at the top, with the passage out of view; afterwards it has scrolled and the passage is wholly in the viewport.
  - **Highlight:** Blink's `TextFragmentReceiver` reports the highlighted text, which must be the passage.
  - **No new document:** the navigation is same-document, the page's script state is still there, the page's server gets no second request, and the panel still shows the summary.
- **Headless.** The headless platform gives a test window no page area, so the tests first give the window a size, as the new tab page tests do.

Found while doing task 5.2:

- **Earlier highlights stayed.** Chromium keeps the highlight of an earlier text directive on a same-document navigation. In the real run, after a few sources were chosen, the page showed every passage chosen so far highlighted, and nothing marked the last one. `SummaryController::OpenSource` now removes the page's highlights before it navigates, so only the passage chosen last is highlighted. The spec's requirement says so, with a new scenario, "Another source moves the highlight".
  - It uses Blink's `TextFragmentReceiver`: `ExtractTextFragmentsMatches`, then `RemoveFragments` only if the page has a highlight, then `ExtractTextFragmentsMatches` again. A pipe's messages are handled in order, so the second answer means the highlights are gone. Only then does the tab navigate.
  - `RemoveFragments` also rewrites the page's address without the directive and fires a `popstate` event at the page, as Chromium's own "Remove highlight" does. That is why it runs only when there is a highlight.
  - A page has one `TextFragmentReceiver` connection at a time; a new one ends the one before. If the connection ends before the answer, the tab still navigates, without removing the highlights.
  - The browser test `AnotherSourceMovesTheHighlight` covers the scenario. With the `RemoveFragments` call taken out, it fails with both passages highlighted.

Found in the runs on a real page (2026-12-15, the Vietnamese Wikipedia article "Tập đoàn FPT", in Windows 11; four runs, the last three after fixes):

- **Highlights from too early.** Chromium highlights from the first match of a directive's start text in the page to the first match of its end text after it. Two passages began with a short block that also comes earlier in the page: "Tập đoàn FPT", also the page's title, and the heading "Lịch sử", also in the table of contents. Their highlights began at the title and at the table of contents, and the page did not scroll. The sources whose first words were their own were highlighted exactly.
- **Chromium compares without case and accents.** Its search for a text directive uses ICU collation at primary strength (`blink::TextSearcherIcu`), so "Lịch sử" also matches "lịch sự" and "LICH SU". It finds a start or end text within one block of the page; table cells are blocks.
- **The fix: start and end texts chosen with the page text** (`source_link.cc`). When the summary arrives, the browser still has the text it sent. For each passage it takes the first words of the passage's first block, 4 or more, until nothing earlier in that text can match them, comparing words as Chromium does. When even the whole block can match earlier, the start moves to the passage's next block. The end text is chosen the same way from the end of the passage, among the words after the start text. Lines and table cells of the text are the blocks. The directives are made once, then the text is dropped as before.
  - So a highlight never begins before its passage. It may begin after the passage's first block: a heading that the table of contents repeats is not highlighted, while its section is.
  - Blocks that read like sentences are tried first, for both texts: 8 words or more, or 4 or more with the end of a sentence. The others are used only when no such block will do. This came from the second run: a start text was taken from Wikipedia's edit links after a heading, "[sửa | sửa mã nguồn]", which the page text has on a line of its own. Chromium finds no text there: the links are inline blocks that cannot be selected. Nothing was highlighted and the tab did not move.
  - A no-break space separates words, as other spaces do. This came from the third run: Wikipedia writes dates as `13<span>&nbsp;</span>tháng 9`, and the page text has the no-break space between two spaces ("13 \u00a0 tháng"). A start text with all three did not match. Chromium compares a no-break space like a space, so "13 tháng" matches.
  - The check is on the text the browser read, which leaves out the labels of buttons and fields; a page that repeats a passage's first words only there may still be highlighted from there.
  - The unit tests (`source_link_unittest.cc`, 15 tests) cover the cases above. The browser test `PassageWhoseFirstWordsComeEarlier` covers the spec's new scenario on a page with a table of contents and Wikipedia-like edit links, and `NoBreakSpaceInThePassage` a paragraph that begins with `13<span>&nbsp;</span>tháng 9`. Each fails without its fix: with the old directives, the highlight begins at the table of contents; without blocks that read like sentences first, and without the no-break space as a separator, nothing is highlighted and the page does not scroll.
  - In the fourth run, all 8 different sources of the 5 points were highlighted within their passages, including the two that begin with a heading and its edit links.
- **Long sources.** Claude's citations cite whole sentences of the plain text sent, and a run of lines without a full stop counts as one sentence: one source was the whole infobox and the first paragraph. Such a source is long in the panel, but it is quoted exactly and its highlight is right. Sending the page as blocks that can be cited one by one would make sources shorter; that is left for later.
- **Words split by emphasis.** The page text puts a space where an emphasized letter meets the rest of its word: "The Corporation for **F**inancing" became "F inancing". The extraction keeps no node for a plain `<div>`, so a page's two `<div>`s in a row look the same as these two pieces, and the space is what keeps the words of two `<div>`s apart. It is left as it is. A start or end text with such a word does not match, and the tab does not move; no source of the run had one.

### D8. Consent per site

**Key.** Consent is stored per schemeful site (scheme and registrable domain, as `net::SchemefulSite`), so it covers `tin-tuc.test` and its subdomains.

**Storage.** A list pref in the profile, `vietbrowser.ai_summary.allowed_sites`. Only sites the user chose to remember are written. A one-time consent lives with the open panel and is gone when the panel closes.

**Settings.** The settings section lists the remembered sites, each with a remove button.

Incognito and guest profiles never show the feature, so they hold no consent.

Found while doing task 3.2:

- **Where the section is.** It is on the AI page of settings (`chrome://settings/ai`), the page the spec calls "the AI section of settings". Chromium shows that page's first view as a card about Google's AI features, whose text says data is sent to Google. VietBrowser offers none of them, so the section takes the card's place as the page's first view. The page is always shown, because the section must say when summaries are unavailable.
- **Patch 0037.** Chromium's side is one call in `settings_ui.cc`, a few lines in the AI page index (the import, the section in the card's place, and the first view), three new files for the section (`vietbrowser_summary_section.ts`, `.html.ts`, `.css`) and two `BUILD.gn` lines: 8 files, +197 −2. It sits clear of patches 0011 and 0029, which change the same two C++ and build files.
- **Data and handler.** `//vietbrowser/browser/ai_summary/summary_settings.cc` adds the section's data, strings and message handler to the settings page. It tells the page whether summaries are available and, when they are not, why: the build has no summary service, or the profile is not a regular one. The handler answers two messages, one that lists the remembered sites and one that removes a site. It watches the pref, so the list follows any change while the page is open.
- **Labels.** A site is shown by its host for `https` and by `scheme://host` otherwise, so an `http` site is not mistaken for its `https` twin. Internationalized domain names are shown in Unicode (`xn--tintc-ye2b.vn` as `tintức.vn`). Unit tests cover the labels.
- **Left as it is.** The AI page has a row from Chromium, "Google Search AI Mode and connected apps", that was there before this change. It is not part of page summaries and this change does not touch it.

### D9. The panel and the menus

**The panel.** A tab-scoped side panel entry, `kVietBrowserSummary`, hosts a WebUI page, `chrome://vietbrowser-summary`. Its page handler runs in the browser process: it does the extraction, the consent and the gateway call. (Task 3.1 made the page plain JavaScript with a `chrome.send` handler instead of Lit and Mojo; see below.)

**Showing the answer safely.**
- The page sets model text with `textContent` only.
- The WebUI's default content security policy and Trusted Types block script.
- The page has no links. Sources are buttons, and the browser builds their URL (D7).

**The menus.** "Tóm tắt trang" is added to the app menu, after "Find and edit", and to the page context menu. Both are shown only when the feature is available for the current page (the `ai-page-summary` spec).

**Patch 0036 holds the Chromium changes.** Each file gets the smallest hook that calls into `//vietbrowser`. The patch is numbered after 0035; 0032 and 0033 stay reserved for `add-vietnamese-text-matching`. The expected files are:
- `chrome/browser/ui/side_panel/side_panel_entry_id.h`;
- `chrome/browser/ui/actions/chrome_action_id.h`, and the action's registration;
- the tab-scoped side panel registration;
- `app_menu_model.cc`;
- `render_view_context_menu.cc`;
- the WebUI config list.

Task 3.1 confirms the files.

**Strings** go in `app/vietbrowser_ui_strings.grd`, with Vietnamese translations.

Found while doing task 3.1:
- **The page and its handler.** The page is plain JavaScript with a `chrome.send` handler, as the new-tab page is, not Lit and Mojo.
  - It builds the page with `textContent` only. The browser sends every text already in the user's language.
  - Its content security policy allows scripts from the page and `chrome://resources`, and styles and fonts from the page. It allows no images, connections or forms.
- **The panel's content** is a plain `views::WebView`, as the About This Site panel is. `SidePanelWebUIView` would need a top-chrome WebUI controller and the page's name in Chromium's histograms list.
- **The entry is registered from `//vietbrowser`.** The first time a tab is summarized, the entry is added to that tab's side panel registry, so no Chromium file needs a hook for it.
- **The state lives in the tab.** A `SummaryController` attached to the tab holds the step: idle, preparing, unavailable, consent, declined, working, done or failed. A panel that is closed and opened again shows the same step and sends nothing. A new page in the tab resets it.
- **Sources are buttons, not links.** The page asks the browser to open a source by its number, and the browser builds the URL (D7).
- **The menus hide the action on a sign-in page.** They use the password manager's list of the forms it saw on the page. That list may be out of date, so the check when the text is read (D6) still decides.
- **The command number.** `IDC_VIETBROWSER_SUMMARIZE_PAGE` is 40900, far from Chromium's numbers.
  - The page context menu records each command in a Chromium histogram, and stops the browser on a command it does not know. The screenshot run found this.
  - Patch 0036 skips that recording for this command. The browser sends no usage metrics, so nothing is lost.
- **The entry's name,** "VietBrowserSummary", is not added to Chromium's histograms list. Only a presubmit check reads that list.
- **Fonts and colour tokens** come from the new-tab page's files, packed again with the panel's page.
- **Colours.** In dark mode the brand's link colour, `vs-primary-strong`, is only 3.36:1 on a card, under 4.5:1. The sources use `vs-secondary` there, as the token file says. `test_brand.py` checks every colour pair of the panel, in light and dark mode.
- **The VietSoft pack's components** (task 3.5, at the owner's request of 2026-12-16). The panel first took only the pack's tokens; it now follows its components as well, at the pack's compact density, which suits a side panel:
  - cards are its Card: `vs-card`, a 1px `vs-border` line, `r-lg`, 20px padding, 10px apart;
  - buttons are its Button: 48px high, its label style. Each step's action is its `.cta`, and "Không gửi" is its `.secondary`, with no border, as in the pack: the label identifies the button;
  - the "only the first part" note, the unavailable step and the failed step are its Message (information, information, error), and "Nothing was sent" its plain Message;
  - the point numbers are its Badge in the information colours; a point's text is in its body style;
  - a source is a quotation block in the link colour on the page colour, with a line on its start side.

  The class names stay those the browser tests use. The lines beside messages and sources carry no information, so the contrast test lists them apart.
- **The files patch 0036 changes** (14):
  - the command, action and entry IDs: `chrome_command_ids.h`, `chrome_action_id.h`, `side_panel_entry_id.h`;
  - the action: `browser_actions.cc`;
  - the command: `browser_command_controller.cc`;
  - the menus: `app_menu_model.cc`, `render_view_context_menu.cc`;
  - the WebUI config list: `chrome_web_ui_configs.cc`;
  - the consent pref: `browser_prefs.cc`;
  - the dependencies: 5 `BUILD.gn` files.

  The resource ID range of the panel's page is in patch 0003.

### D10. Configuration and availability

**The address setting.**
- `config.gni` gets `vietbrowser_ai_gateway_url = ""`, under the same HTTPS assertion as the security server addresses.
- Development builds also take `--vietbrowser-ai-gateway-url=<url>`.

**Availability rule.** The feature is available when an address is set, and the profile is a regular one. For each page it is also available only when:
- the page is `http` or `https`;
- the page is not an error or interstitial page;
- the page has no password field (D6).

**`/v1/info` is fetched only when the user opens the panel,** never in the background. This keeps the feature out of `background-connections`.

**When the gateway does not answer,** the panel shows `unreachable`. The menus still offer the action, so that the user can try again.

### D11. Logging policy of the gateway

This follows `vbsecurity`.
- **The access log** records the time, the endpoint, the status, the request and answer sizes, the model, the token counts and the time taken.
- **Errors** are logged by type and code location only.
- **`log_message` and `log_error` are replaced,** so the client address is never printed.

**Test mode** (`--test-mode`):
- it uses the fake model, which builds points from the first sentences of the text and cites them exactly;
- it records whole requests at `GET /test/requests`;
- it refuses to start if a key is configured.

The gateway binds `127.0.0.1` unless `--bind` is given.

### D12. Tests

- **Gateway unit tests** (`services/ai-gateway/tests/`, `unittest`) inject a fake SDK client and cover:
  - the key file checks and the credential order;
  - the request built for Claude, including model, effort, citations and fallbacks by model;
  - turning answers into points, with uncited points, refusals and markup;
  - limits;
  - the log, which must hold no text, title or address;
  - test mode.

  They make no network call.
- **Browser tests** (`fork/src/vietbrowser/test/ai_page_summary_browsertest.cc`) use an `EmbeddedTestServer` fake gateway and local `.test` pages with synthetic Vietnamese and English text. They cover every scenario of `ai-page-summary`, and check each request the fake receives. They run headless and under X11 on Linux, and in the Windows 11 virtual machine.
- **`verify.py keys`** gets an Anthropic key pattern (`sk-ant-`), so a build that contains a key fails. This covers the `model-gateway` scenario "Build and repository without the key", together with a repository scan in the unit tests.
- **Found while doing task 3.4.** `ai_page_summary_browsertest.cc` has 21 tests: one for each of the 17 scenarios, the page context menu's path, and the two extra source tests of task 3.3.
  - **Language.** The interface is in Vietnamese in every test, and the panel's messages are compared with the Vietnamese strings.
  - **Menus.** The tests use the models the menus show (`AppMenuModel`, and `TestRenderViewContextMenu` through `RenderViewContextMenu::ExecuteCommand`).
  - **Phishing warning.** It comes from Chromium's fake Safe Browsing database. A list server address is configured so that protection is on; nothing answers at that address.
  - **Gateway not running.** The browser asks for the provider before the consent question (D10), so an address that does not answer fails before the question. Nothing of the page is sent.
  - **Headless.** Each window first gets a size, so no test needs a real display and none skips under headless.
- **One manual run with the developer's key** (task 5.2) summarizes two synthetic local pages, one Vietnamese and one English, with the default model. It records the time taken, the token counts and a screenshot.
- **Found while doing tasks 4.1 and 5.2.**
  - **Windows.** The browser tests that cover the scenarios run in the Windows 11 virtual machine, in the desktop session.
  - **The manual run on Windows too.** At the developer's request (2026-12-15), the manual run with the key was also done on Windows and recorded as a video. Task 4.1 had planned it for Linux only.
  - **The key stays on the Linux host.** The gateway runs on the Linux host and holds the key. The browser on Linux runs in a container with no network, and the browser on Windows runs in the virtual machine. Each reaches the gateway only through a unix socket shared with the host and a small byte forwarder at each end. The key file is never read into either.
  - **Driving and recording Windows.** QEMU's VNC server takes the clicks, at screen positions. The same connection records the screen at 8 frames a second.

## Risks / Trade-offs

- **[Page text goes to a third party: Anthropic keeps API data under its own terms]** → consent per site names the provider, nothing is sent without a request, and pages with password fields are excluded. Before any release, the owner answers Q3 and FPT's legal team reviews sending page text abroad.
- **[`GetAIPageContent()` may not work in a non-branded build]** → task 2.1 checks it first; D6's isolated-world fallback is planned.
- **[The text directive may not highlight on a same-document navigation]** → task 3.3 checks it; D7's highlight fallback is planned.
- **[Instructions hidden in the page (prompt injection)]** → a fixed system prompt, plain-text rendering, no links from model text, and every point must cite the page. The worst case left is a misleading summary of a malicious page; phishing warning pages are excluded.
- **[Cost runs away]** → page text limit, hourly request limit and output token cap in the gateway; effort `low`; automated tests never call the provider.
- **[`claude-opus-5-5` is slower than the p50 ≤ 4 s target of the capability map]** → the manual run records the time per model. `ANTHROPIC_MODEL=claude-haiku-5-5` is one line away. The target is checked for release in row 16, not here.
- **[The key leaks through the public repository]** → the file is outside the repository, `.env` files are already ignored, and `verify.py keys` and a repository scan look for `sk-ant-`.
- **[Another local process can use a gateway bound to 127.0.0.1 and spend the developer's credit]** → accepted for a single-developer machine; the hourly limit bounds it. A production gateway needs authentication (row 14).

## Migration Plan

- **Release builds keep `vietbrowser_ai_gateway_url` empty,** so users see the feature as unavailable and nothing changes for them.
- **To turn it on in development:** start the gateway, then launch a `linux-dev` build with `--vietbrowser-ai-gateway-url=http://127.0.0.1:8766`.
- **Rollback:** remove patch 0036 from `series` and the `ai_summary` targets from the overlay. The gateway is a separate service and can simply be stopped.

## Open Questions

- **The default limits** (40,000 characters, 60 requests an hour, 8,000 output tokens) are first guesses. The manual run's token counts may change them; they are settings, so no task changes.
- **Streaming into the panel** is decided after row 16 measures latency for release.
