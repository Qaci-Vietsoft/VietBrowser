# Proposal

## Why

VietBrowser's only AI feature is "Tóm tắt trang" (`add-ai-page-summary`). It goes through VietSoft's development gateway, so it is in development builds only, and it waits for owner question Q3: who pays for AI. Release builds have no AI at all.

The developer asked on 2026-12-18 for AI on the toolbar, in the place of the summary in the menus, named "Tiện ích AI" ("AI extension"). It should let the user choose between Claude, ChatGPT and others, sign in with their own account, and write their own prompts. It should be a native feature, not a Chrome extension. The developer chose to open each provider's own website in a side panel, as Firefox's AI chatbot sidebar does, instead of building a gateway. With this approach:
- VietSoft pays for nothing and holds no keys.
- No provider agreement is needed: users use each provider's own site, under that provider's terms.
- The feature can ship in release builds before Q3 is answered.

## What Changes

- **A "Tiện ích AI" button on the toolbar**, pinned by default as the Health button is. It opens a side panel for the whole window, so the panel stays open when the user switches tabs.
- **The user chooses a provider.** The first time, the panel lists the providers: Claude (Anthropic), ChatGPT (OpenAI), Gemini (Google) and Perplexity. Each provider has one line, and a note says that the conversation is with that provider, under its own terms. The panel remembers the choice. A menu at the top of the panel changes it.
- **The panel shows the provider's own website.** The user signs in there with their own account, free or paid, including with Google, Apple or Microsoft sign-in. The panel uses the profile's normal cookies, so a user already signed in on a tab is signed in in the panel as well. VietBrowser does not read the provider page and keeps nothing beyond the website's own cookies and storage.
- **The panel stays on its provider.** A link to another site opens in a new tab. "Mở trong tab" ("Open in a tab") moves the conversation to a full tab at any time. Camera, microphone, location and notifications are not offered in the panel; the panel points to "Mở trong tab" for them. File upload and downloads work.
- **A selection goes to the chosen provider, only on a click:** "Hỏi Tiện ích AI" ("Ask the AI extension") in the context menu of selected text sends the selection, with the page's title and address, cut to fit. It opens the provider's prompt address in the panel. A provider without one gets the prompt on the clipboard, and the panel says so. The first time page content goes to a provider, the panel asks for consent and names the provider. The answer can be remembered, and Settings can clear it.
  - The panel itself has no "Tóm tắt trang này" ("Summarize this page") button since the owner's review of 2026-12-21 (task 3.6): Claude in Chrome reads pages itself (`add-ai-agent`), and the button and its "unavailable here" line took room from the provider's page.
- **Not offered where pages may be private.** The button is not shown in incognito and guest windows. "Hỏi Tiện ích AI" is not offered on browser and local pages, on error and warning pages, and on pages with a password field.
- **Nothing connects early.** No request goes to a provider until the user opens the panel with a provider chosen. Nothing is loaded at startup or ahead of time.
- **BREAKING (development builds):** "Tóm tắt trang" leaves the app menu and the page context menu. In builds with a gateway, the panel's provider list adds "VietBrowser AI (thử nghiệm)", which opens the existing summary with its sources. Release builds have no gateway and do not list it.
- **Not in this change:**
  - a VietSoft account or gateway with several providers, and the user's own API keys (Q3; `add-model-gateway`);
  - chat with VietBrowser's own UI and citations (`add-ai-page-assistant`);
  - an agent that acts on pages, like Claude in Chrome (`add-ai-agent`);
  - voice input in the panel;
  - the panel in incognito windows.

## Capabilities

### New Capabilities
- `ai-side-panel`: the toolbar button and the window-wide panel that shows an AI provider's own website:
  - the choice of provider;
  - signing in with the user's own account;
  - where the panel's pages may go;
  - what the panel allows;
  - the quick actions that send the page or a selection on request, with consent;
  - where the feature is not offered;
  - and that nothing connects before the user asks.

### Modified Capabilities
None formally: no capability has a main spec yet. This change affects one unarchived capability, `ai-page-summary` (in `add-ai-page-summary`), Requirement "Summary on request". That requirement says the system SHALL offer "Tóm tắt trang" in the app menu and in the context menu of a web page. Under this change, the summary is reached from the Tiện ích AI panel instead, in builds that have a gateway. The build step updates that requirement's text and scenarios in `add-ai-page-summary`, as `add-vietbrowser-frame` did for `visual-identity`. Its other requirements stay as written: consent per site, what is sent, sources, and where it is not offered.

`background-connections` (in `establish-chromium-fork`) is unchanged. The panel makes no background connection: every request it makes follows the user's choice.

## Impact

- **Browser code** (overlay `fork/src/vietbrowser/`):
  - a new `browser/ai_panel/`: the provider list, the panel's native header and web view, the navigation and permission rules, the quick actions and consent;
  - strings in Vietnamese and English;
  - a new toolbar icon in the VietSoft style;
  - the `ai_summary/` menu hooks are removed, and its panel is opened from the new panel instead.
- **Chromium patch:** one new patch registers:
  - the action and command;
  - the window-wide side panel entry;
  - the context menu item for selected text.

  Patch 0036 loses its menu items.
- **Data:** the provider list (name, home address, the sign-in addresses each provider uses, the prompt address if any) is a checked-in file. The owner approves which providers are listed.
- **Network:** user-initiated page loads to the chosen provider only. `fork/connection-list.json` is unchanged; the traffic test checks that an idle browser, and an unopened panel, contact no provider.
- **Tests:**
  - browser tests with fake providers on a local test server, on Linux and in the Windows 11 VM;
  - a manual run with each real provider, to check sign-in and the prompt address, on Windows 11.
- **Docs:**
  - a user page in `docs/help/`;
  - the capability map's section E;
  - the roadmap;
  - `fork-gates.md`.
- **Cost:** none to VietSoft. Each provider's own terms and prices apply to the user.
