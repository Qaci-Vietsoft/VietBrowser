# Proposal

## Why

The capability map promises "an AI assistant that understands pages" (section E), and the roadmap plans it as rows 14 (`add-model-gateway`), 15 (`add-ai-safety-policy`) and 16 (`add-ai-page-assistant`). None has started, because owner question Q3 (who pays for AI, and where the model runs) is open. Chromium's own AI features cannot fill the gap:
- the on-device runtime behind the Summarizer API is Google's closed library, built only into Google Chrome (`enable_ml_internal` follows `is_chrome_branded`);
- Chrome's Gemini panel (`chrome/browser/glic/`) needs Google's services, which VietBrowser turns off.

The developer has a Claude API key and wants the feature built and tried now (2026-12-14). Summarizing the current page is the smallest useful slice of rows 14 and 16. It can be built and tested before Q3 is answered, if the key never enters the browser, the installer or the public repository, and if the browser talks to a gateway whose address is configured, as it already does for the security server.

## What Changes

- **"Tóm tắt trang" (Summarize page)** in the app menu and in the page's right-click menu. It opens a side panel that shows a short summary of the current page in Vietnamese, whatever the page's language: at most 5 points.
- **Every point shows where it comes from.** Each point lists the sentences of the page it is based on. Clicking one scrolls the page to that sentence and highlights it (a text fragment, `#:~:text=`). Points without a source in the page are not shown.
- **Nothing leaves the device until the user asks, and the user agrees per site.** The first summary on a site asks for consent and names the provider that will receive the text ("Anthropic (Claude)"). The answer can be remembered for the site, and settings can clear what was remembered.
- **Only the page's text is sent.** That means the visible main text and the title. The URL, cookies, form values and password fields are not sent. Long pages are cut at a fixed size, and the panel says so.
- **Not available** in incognito and guest windows, on browser pages (`chrome://`, `file://`), on error and warning pages, and on pages that contain a password field.
- **A model gateway (development version)** in `services/ai-gateway/`, a small Python service in the style of `services/security-server/`:
  - it holds the provider key and calls the Claude Messages API with Anthropic's official Python SDK;
  - the key comes from a private file outside the repository, `~/.config/vietbrowser-dev/ai.env`, which must be readable by its owner only, or from an `ant auth login` sign-in;
  - the model is set in that file, with `claude-opus-5-5` as the default;
  - it never logs the user's IP address, the page text or the summary;
  - it limits page size and requests per hour.
- **The gateway's address is a build setting**, `vietbrowser_ai_gateway_url`, empty by default. Development builds also take `--vietbrowser-ai-gateway-url`. With no address, the feature is shown as unavailable, as the background-connections spec requires for services that are off.
- **Not in this change:**
  - questions and answers about the page, and chat (row 16);
  - a second provider such as OpenAI or Gemini, and a production gateway with users and billing (row 14, Q3);
  - the AI safety policy engine and the agent (rows 15 and 27);
  - summaries of PDFs, selected text and link previews;
  - shipping the feature to users: release builds keep the address empty until the owner answers Q3 and approves a provider agreement.

## Capabilities

### New Capabilities
- `ai-page-summary`: summarizing the current page on the user's request: where it is offered and where it is not, consent per site, what is sent, the summary's language and length, sources for every point, and errors.
- `model-gateway`: the service between the browser and AI providers: custody of the provider key, the provider and model settings, the logging policy, limits, and what the browser may send it.

### Modified Capabilities
None. No capability has a main spec yet. `background-connections` (in `establish-chromium-fork`) governs background connections; a summary is a request the user makes, and the feature follows that spec's rule for services that are off.

## Impact

- **Browser code** (overlay, `fork/src/vietbrowser/`):
  - a new `browser/ai_summary/`: page text extraction through Chromium's `GetAIPageContent()`, the consent store, and the gateway client;
  - a WebUI page for the side panel;
  - new strings with their Vietnamese translations.
- **Chromium patch:** one new patch, `0036`, registers the side panel entry and its action, the app menu and context menu items, and the WebUI page.
- **Build settings:** `vietbrowser_ai_gateway_url` in `fork/src/vietbrowser/build/config.gni`. Release builds accept only an HTTPS address.
- **New service:** `services/ai-gateway/`, with pinned requirements and its own tests. The tests use a fake model and make no paid calls.
- **Tests:**
  - browser tests against a fake gateway on a local test server, on Linux and in the Windows 11 virtual machine;
  - unit tests for the gateway;
  - one manual run with the developer's key, recorded with its time and token counts.
- **Docs:**
  - a development guide for the key file and the gateway;
  - the capability map's section E and roadmap rows 14 and 16;
  - fork-gates.md.
- **Cost:** every manual run is billed to the developer's own Anthropic account. Automated tests cost nothing.
