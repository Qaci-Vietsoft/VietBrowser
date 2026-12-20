# Design

## Context

See proposal.md for why. Today's state, which shapes the approach:
- **The page summary** (`add-ai-page-summary`) lives in `//vietbrowser/browser/ai_summary/`.
  - It is a tab-scoped side panel entry, `kVietBrowserSummary`. The entry holds a plain `views::WebView` with a WebUI page.
  - The entry is reached from the app menu and the page context menu, through patch 0036 (`IDC_VIETBROWSER_SUMMARIZE_PAGE`, 40900).
  - Its `availability`, `page_text` and `consent_store` already decide where page content may be read: not in incognito or guest windows, not on browser or local pages, not on error or warning pages, not on pages with a password field.
- **The Health button** (`add-health-center`) is a pinned toolbar action, `kActionShowVietBrowserHealth`, with the command `IDC_VIETBROWSER_HEALTH` (40901).
  - Patch 0039 adds the action, the command, the app-menu item and the WebUI configs.
  - `frame/frame_defaults.cc` pins it after the download button.
- **Chromium 156 has a window-wide side panel registry** (`BrowserWindowFeatures::side_panel_registry_`). It is used by entries that stay across tabs, such as the reading list.
- **Chromium's Lens results panel** (`chrome/browser/ui/lens/lens_overlay_side_panel_web_view.cc`) is a side panel `views::WebView` that shows a website, not WebUI. Its delegate already:
  - opens the page's links in tabs (`OpenURLFromTab`);
  - handles the page's context menu and keyboard shortcuts;
  - passes media requests on.

  It is the model for the panel's web view.
- **No main spec exists.** `background-connections` (in `establish-chromium-fork`) forbids unlisted background connections. A request the user makes is not a background connection.

## Goals / Non-Goals

**Goals:**
- **The provider's page runs as an ordinary website** in the user's profile, with no VietBrowser bindings and no script of ours in it.
- **The panel's own controls cannot be drawn or covered by the provider's page:** the provider choice, the address shown, "Mở trong tab", the quick actions and the consent request.
- **Small Chromium patches:** the logic stays in `//vietbrowser/browser/ai_panel/`.
- **Reuse the summary's privacy rules** for the quick actions instead of writing new ones.

**Non-Goals:**
- **Reading or changing the provider's page.** Nothing is filled in its input box by script, and its answers are not read.
- **Keeping more than one provider page alive per window.**
- **Making the panel work in incognito.**

## Decisions

### D1. A native feature, not a Chrome extension

The panel is browser code: a toolbar action, a side panel entry, and native views.

Alternatives considered:
- **A bundled (component) MV3 extension.** It would need the "read and change all your data on all websites" permission for the quick actions. The privacy rules of `ai_summary` (in C++) would have to be rewritten in JavaScript. And a page cannot run in the browser's side panel with the extension's own navigation rules.
- **Pointing users to each provider's own extension** in the Chrome Web Store. This is not one feature, the experience differs per provider, and VietBrowser's store access is undecided (Q5).

### D2. The panel: a native header over a web view

```
+--------------------------------------+
| [Claude v]  claude.ai   [Mo trong tab]|  native header (views)
|--------------------------------------|
|                                      |
|   provider website                   |  views::WebView, normal
|   (normal WebContents, profile's     |  WebContents of the profile
|    cookies, no bindings)             |
|                                      |
+--------------------------------------+
```

- **A window-wide side panel entry,** `kVietBrowserAiPanel`, registered in the window's side panel registry. Patch: one line in `side_panel_entry_id.h`.
- **Its view is a vertical container:**
  - a native header (`views`), with:
    - the provider menu button;
    - the current page's host, as plain text: the security indicator for "where am I typing my password";
    - "Mở trong tab" and the close button (the "Tóm tắt trang này" button that was here is gone since task 3.6; see D6);
  - an inline area for the consent request and notices (D7, D8);
  - a `views::WebView` of the provider's page, whose `WebContentsDelegate` is the window's panel controller (modelled on Lens's panel web view).
- **The first opening** shows a provider chooser in the web view's place: native views, a heading, a note on whose terms apply, and one button per provider with its line. It has no page of its own, so it makes no request.
- **Implementation note (2026-12-18, task 1.2):** the chooser was first planned as a small WebUI page, `chrome://vietbrowser-ai-panel`. Native views were used instead: the header is native already, a list of four buttons needs no page, and the patch needs no WebUI config. Chromium's side panel draws its own title and close button above the view.

Alternatives considered:
- **A WebUI page with an `<iframe>` of the provider.** Providers forbid being framed (`X-Frame-Options`, CSP `frame-ancestors`). A frame would also be a third-party context, so its cookies would be partitioned and sign-in would break.
- **The `<webview>` tag.** It is for apps and extensions only.

### D3. Where the panel's page may go

- **Each provider has a list of hosts:**
  - its own hosts, such as `claude.ai`;
  - its sign-in hosts, such as `accounts.google.com`, `appleid.apple.com` and `login.microsoftonline.com`.

  Only `https` is allowed.
- **A navigation throttle on the panel's WebContents checks every navigation and every redirect, in the main frame.**
  - A main-frame navigation to a host outside the list is cancelled and opened in a new foreground tab.
  - Subframes and subresources are not restricted: the provider's page loads what it loads in a tab.
- **The web view's delegate:**
  - `OpenURLFromTab`: a link with a new-tab disposition, or to a host outside the list, opens in a new tab, as Lens's panel does.
  - `AddNewContents` (pop-ups):
    - a pop-up to a sign-in host opens as a normal pop-up window, with its opener kept, because OAuth sign-in in a pop-up reports back through `window.opener`;
    - any other new window opens as a tab.
  - Keyboard shortcuts go to the browser. Context menus are Chromium's default.
- **"Mở trong tab"** opens the panel's last committed URL in a new tab. The conversation itself is kept by the provider, under the user's account.

### D4. The provider list

`browser/ai_panel/providers.json` is compiled into the browser's resources. The owner approves its contents (task 0.1). There is no remote update (spec: "Providers come with the build").

Each entry has:
- id and display name;
- the company;
- one line in Vietnamese and in English;
- the home URL;
- the allowed hosts and the sign-in hosts;
- the prompt URL template with `{prompt}`, or none;
- the largest prompt URL the provider accepts.

The values proposed until task 1.1 checks them [P]:

| Provider | Home | Prompt address [P] | Notes |
|---|---|---|---|
| Claude (Anthropic) | `https://claude.ai/new` | `https://claude.ai/new?q={prompt}` | sign-in: Google, email |
| ChatGPT (OpenAI) | `https://chatgpt.com/` | `https://chatgpt.com/?q={prompt}` | `auth.openai.com`; sign-in: Google, Apple, Microsoft |
| Gemini (Google) | `https://gemini.google.com/app` | none known: clipboard (D6) | a Google site the user chooses; owner decides whether to list it |
| Perplexity | `https://www.perplexity.ai/` | `https://www.perplexity.ai/search?q={prompt}` | sign-in: Google, Apple |

The default largest prompt URL is 8,000 bytes [P]. Servers in front of these sites commonly refuse longer request lines. Vietnamese text grows up to 9 times when percent-encoded, so about 1,000 Vietnamese characters fit.

### D5. Permissions, dialogs, files and downloads

- **Device and permission requests are refused:** media (`RequestMediaAccessPermission`) and every permission request. The panel's WebContents has no permission prompt manager of its own, and a prompt anchored to the tab's address bar would point at the wrong page. The header shows a one-line notice with "Mở trong tab".
- **Known gap (2026-12-18, task 2.3):** the camera and the microphone are always refused in the panel, and a permission the site has not been given is refused without a prompt. But Chromium keeps permissions per site and profile: if the user already allowed, for example, notifications or location to the provider's site in a tab, the panel's page has them too, as the same site in another tab would. Refusing them in the panel only would need a Chromium patch to the permission contexts. The spec's Requirement "What the panel allows" says every such request is refused: the owner decides whether to accept the gap and reword the requirement, or ask for the patch.
- **Known gap (2026-12-18, task 2.2):** the panel's WebContents has no tab helpers, so the password manager and autofill do not fill forms in it. Signing in with a saved password works in a tab; "Mở trong tab" moves there, and the panel then shares the tab's cookies.
- **File chooser:** `RunFileChooser` goes to Chromium's `FileSelectHelper`, as in a tab.
- **Downloads** use the profile's download manager. They show in the toolbar's download button as any download does.
- **JavaScript dialogs** (`alert`, `confirm`) use Chromium's app-modal dialog manager, since the panel is not a tab. To be checked in task 2.2.

### D6. Quick actions

- **[V, task 3.6] The owner's review of 2026-12-21.** The panel's "Tóm tắt trang này" button and the line under it ("Không dùng được trên trang của trình duyệt và tệp trên máy") are removed. Claude in Chrome, offered in the panel with Claude chosen (`add-ai-agent`, D13), reads and summarizes pages itself. The button and its line took a row of the panel from the provider's page for every provider. "Hỏi Tiện ích AI" stays: ChatGPT, Gemini and Perplexity have no such extension. The page-text path of the panel (the summary template and `ai_summary/page_text` for the panel) goes with the button; the development summary (D9) keeps its own. The text below is the design as first built.
- **"Tóm tắt trang này"** (removed in task 3.6) built a prompt in the interface language, from a string template. The Vietnamese template is "Tóm tắt trang sau bằng tiếng Việt, nêu các ý chính" with the title, the address and "Nội dung:". The parts come from the active tab:
  - **Title:** the tab's title.
  - **Address:** the last committed URL with its query and fragment removed. Query strings carry session tokens and search terms.
  - **Text:** `ai_summary/page_text`, the main text from `GetAIPageContent()`. It already leaves out form values and fails on pages with a password field.
- **Cut to fit.** The text is cut at a word boundary, by binary search, until the encoded prompt URL fits the provider's limit. The panel says when the text was cut.
- **"Hỏi Tiện ích AI"** in the selection context menu uses the selection text from the context menu parameters, with the same template minus "Tóm tắt" ("Về đoạn sau:"), the same address and the same cut.
- **Sending** navigates the panel's WebContents to the prompt URL; that host is in the provider's list.
  - Whether the provider fills in the prompt or also sends it is the provider's behaviour. Task 1.1 records it per provider.
  - Without a prompt URL, the prompt goes to the clipboard (`ui::ScopedClipboardWriter`), and the header says to paste it.
- **When quick actions are available** is decided by `ai_summary/availability` for the active tab: incognito, guest, schemes, error pages and the password-field check. When they are unavailable, the context menu does not offer "Hỏi Tiện ích AI". (Until task 3.6, the reason was also shown under the disabled "Tóm tắt trang này".)

### D7. Consent per provider

- **Consent is asked per provider,** not per site as in the summary. The user sees the provider's own page and its terms in the panel, so the question is "may page content go to this company", not "may this site be read".
- **The request is an inline card in the header area, with native views.** The provider's page cannot draw over it.
  - It names the provider and its company.
  - It lists what is sent: the title, the address without query, and the text or the selection.
  - Its choices are "Đồng ý" and "Không", and "Không hỏi lại với <provider>".
- **Remembered answers** are a profile pref: a dictionary from provider id to true.
- **Settings:** the AI section that patch 0037 added gets a list of providers with remembered consent, and "Xóa" for each.

### D8. Lifetime and memory

- **One provider WebContents per window.** It is created when the panel first needs it, and kept, hidden, while the panel is closed, so that reopening shows the same conversation (spec: "One panel for the window").
- **It is destroyed** when the window closes or another provider is chosen.
- **Memory Saver does not apply to it,** since it is not a tab.
- **The provider choice** is a profile pref. Nothing loads at startup (spec: "Nothing connects before the user asks"). The WebContents is created on the first opening after the provider is chosen.

### D9. Entry point and patch

- **One new patch,** numbered after 0042, adds:
  - the action `kActionShowVietBrowserAiPanel`;
  - the command `IDC_VIETBROWSER_AI_PANEL` (40902);
  - the app-menu item;
  - the side panel entry id;
  - the context-menu item for selected text, `IDC_VIETBROWSER_AI_ASK_SELECTION` (40903);
  - the call that adds the panel's navigation throttle (D3), and the registration of the panel's profile prefs.

  As built (2026-12-18), this is `fork/patches/0043-ai-panel-entry-point.patch`, 13 files. There is no WebUI config (D2). The side panel entry is registered in the window's registry by the overlay when the panel first opens, so no side panel helper is patched.
- **Pinning:** `frame/frame_defaults.cc` pins the action after the Health button [P: order and pinning in 0.1].
- **The action is not offered** for incognito and guest profiles.
- **Patch 0036 loses its menu items** while the overlay feature `kVietBrowserAiPanel` is on. With the feature off, they come back. This is the rollback.
- **`IDC_VIETBROWSER_SUMMARIZE_PAGE` stays.** The chooser's "VietBrowser AI (thử nghiệm)" runs it, and it opens the tab-scoped summary entry. Chromium's side panel shows one entry at a time, so choosing a provider again switches back.

### D10. Icon and name

- **The icon:** a Lucide `sparkles` drawing in the VietSoft pack's style (ISC, as the Health icon), added through `fork/branding/icons/` and `brand.py` [P: owner, 0.1].
  - As built (2026-12-18, task 1.3): the VietSoft pack has its own `bot.svg` (Lucide style, ISC) in `design/vietsoft/assets/Icons/`, so the pack's drawing is used, through `fork/branding/icons/manifest.json`, until the owner decides.
- **The name** is "Tiện ích AI" and "AI extension", as the developer asked. Chromium's Vietnamese interface also calls extensions "Tiện ích". So a user may look for it on the extensions page, where it is not. The owner reviews the name (0.1). It is one string, so changing it is cheap.

### D11. Tests

- **Fake providers.**
  - A test-only override of the provider list points at hosts of the embedded test server: `claude.test`, `signin.test` and others, with the host resolver mapping them.
  - A fake provider page echoes its `q` parameter. It can open a sign-in pop-up that posts back to its opener, ask for the microphone, open an off-list link, and offer a file input.
- **Browser tests** cover each scenario of the spec, with `covers:` comments.
- **The traffic test** (`fork/scripts/traffic_test.py`) adds a run with a provider chosen and the panel never opened. It expects no request to any provider host.
- **Manual run on Windows 11 with the real sites,** recorded in `fork-gates.md`:
  - each site loads in the panel;
  - the prompt address works;
  - a link goes to a tab;
  - signed-out use where the site allows it.

  Sign-in with real accounts is done by the developer, with their own accounts; credentials are never recorded. CAPTCHAs are not solved by automation.

## Risks / Trade-offs

- **[Risk] Providers change their prompt address, sign-in hosts or layout.** Quick actions then fail, or sign-in leaves the allowed hosts.
  - Mitigation: the values are data (D4) and are checked again by the manual run before each release.
  - Off-list sign-in pages open in a tab and still work there.
  - "Mở trong tab" is always available.
- **[Risk] A site behaves badly in a narrow panel,** or shows a bot check. This is the same as in a narrow tab. Mitigation: the panel's minimum width, and "Mở trong tab".
- **[Risk] Page content reaches a third party.**
  - Mitigation:
    - consent per provider, naming the company;
    - only on a click;
    - never from private pages;
    - addresses without query or fragment;
    - the user sees the prompt in the provider's own input.
- **[Risk] A page's text tells the provider's assistant to do something** (prompt injection). The provider's assistant may follow it, for example by browsing.
  - Mitigation: the prompt labels the text as page content, and the user starts each send.
  - The user page warns about it.
  - VietBrowser runs no agent here.
- **[Risk] A fake sign-in page in the panel.** Mitigation: only listed `https` hosts load in the panel, and the header always shows the current host.
- **[Risk] Memory.** A provider page uses about 100 to 400 MB [P]. Mitigation: one page per window, destroyed on a provider change. The Health Center shows it (open question below).
- **[Trade-off] Gemini is a Google service** in a browser that turns Google's background services off. Listing it is a user choice of a website, not a background connection. The owner decides (0.1).
- **[Trade-off] Provider names.** They are used to name each service. No provider logo is bundled [P]. The owner, with legal advice, decides on logos.
- **[Trade-off] Development builds lose the "Tóm tắt trang" menu items.** The summary stays one choice away, in the panel.

## Migration Plan

- **The feature flag `kVietBrowserAiPanel` is on by default.** Turning it off hides the button, the panel and the selection menu item, and brings back patch 0036's menu items.
- **New prefs:** the provider choice and the consent dictionary. The summary's per-site consent store is unchanged.
- **The build step updates `add-ai-page-summary`'s Requirement "Summary on request"** and its scenarios, to say the summary is reached from the Tiện ích AI panel. It records the date there.

## Open Questions

- **Should the Health Center show the panel's provider page as its own row,** "Tiện ích AI · Claude"? Without changes it falls under "Các phần khác của trình duyệt". This needs a small change in `add-health-center`'s adapter, and can follow.
- **Should more providers be added,** such as Microsoft Copilot, Mistral Le Chat or DeepSeek? Each is a data entry and a manual check.
