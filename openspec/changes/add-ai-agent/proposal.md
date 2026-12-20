# Proposal

## Why

The Tiện ích AI panel (`add-ai-side-panel`) lets the user chat with Claude and others about a page, but the AI cannot act on pages: open them, click, type or fill a form. The developer asked on 2026-12-18 for that, starting with Claude. They pointed to two open-source projects cloned into `external/`, `browser-harness` and `open-claude-in-chrome`. Both let Claude Code, running on the user's own computer, drive the browser.

The roadmap has this as `add-ai-agent` (row 27, Future, "very high" risk), after `add-ai-safety-policy` (row 15). The developer chose on 2026-12-18 to start it now, with three decisions:
- **Who runs the model:** Claude Code on the user's machine, under the user's own Claude plan. VietBrowser gives Claude Code a way in; VietSoft pays for nothing and holds no keys.
- **External code:** none of `open-claude-in-chrome` is used. Its `LICENSE` file is PolyForm Noncommercial 1.0.0, although its README says MIT. It is also a copy of Anthropic's extension with Anthropic's site blocklist removed. Its source code was not read; only its README was. VietBrowser's version is written in the overlay from public documents: the Model Context Protocol (MCP) and the DevTools Protocol. `browser-harness` (MIT) is a reference only, credited where an idea is taken from it, and none of its code is shipped. Its telemetry and cloud features are not part of VietBrowser.
- **Safety for the first version:** sensitive sites are blocked; the user is asked before sending a form, a download or a file; the agent stops at CAPTCHAs and sign-ins; a stop control is always visible.

After the first build, the developer found on 2026-12-18 that a terminal command is too hard for ordinary users, and pointed to Anthropic's Claude in Chrome, an extension that needs none. Anthropic supports it officially only in Google Chrome. The developer's test the same day showed that it installs from the Chrome Web Store in VietBrowser, signs in and acts on pages from its side panel. The developer chose to offer it first in the panel, and to keep the Claude Code connector for developers.

## What Changes

- **Claude in Chrome in the panel, first.** With Claude chosen, the Tiện ích AI panel's agent section starts with Anthropic's extension:
  - "Cài Claude in Chrome" opens its Chrome Web Store page when it is not installed or is turned off;
  - "Mở Claude in Chrome" opens its side panel when it is installed and on;
  - a short text says that it needs a paid Claude plan and that Anthropic supports it officially only in Google Chrome.

  The extension acts under Anthropic's rules. VietBrowser's own rules below apply to VietBrowser's own agent.
- **"Claude điều khiển trình duyệt" ("Let Claude control the browser"), a setting that is off by default.** It is in Settings > AI in VietBrowser and in the Tiện ích AI panel when Claude is chosen. While it is off, VietBrowser opens no connection point for agents. It is offered in regular profiles only, not in incognito or guest profiles.
- **A connector for Claude Code**, shipped with the browser: `vietbrowser-agent-mcp`. It is a small program that Claude Code starts (`claude mcp add vietbrowser -- <path>`). It passes Claude Code's MCP messages to the running browser over a local channel that only the same user account can open. The panel shows the command to copy.
- **The user approves each connection.** When Claude Code connects, VietBrowser asks "Claude Code trên máy này muốn điều khiển VietBrowser" with Allow and Deny. Nothing is remembered between sessions in this version.
- **The agent works only in its own tabs.** Each session gets a tab group named "Claude" in one window. The agent sees and acts only in that group's tabs. Every agent tab shows a bar with "Claude đang điều khiển tab này" and a "Dừng" (Stop) button. The toolbar's AI button shows that a session is active. Stop ends the session at once.
- **Tools, a small first set:**
  - list, open, close and navigate the agent's tabs;
  - take a screenshot;
  - read the page as an accessibility tree with element references, read its main text, and find elements;
  - click, type, press keys and scroll;
  - set form values;
  - wait;
  - hand control to the user ("Bạn làm tiếp nhé"), for a sign-in or a CAPTCHA.

  Not in this version: running JavaScript in the page, reading the console or the network, uploading local files, cookies and storage, and the browser's own pages.
- **The browser enforces the rules, not the model:**
  - **Per-site permission:** before the agent reads or acts on a site for the first time in a session, the user allows that site for the session.
  - **Blocked sites:** banks, payment services, e-wallets (for example MoMo, VNPay, ZaloPay) and crypto exchanges come in a list built into the browser. The agent cannot open, read or act on them.
  - **Private fields:** the agent cannot type into or read password and payment-card fields. On a page with a password field it stops and hands over to the user.
  - **Confirm before consequences:** a form submission that loads a page, a download and a file chooser in an agent tab wait until the user allows them.
  - **CAPTCHAs:** the agent cannot click or type in known challenge frames (reCAPTCHA, hCaptcha, Cloudflare Turnstile). Page text it reads is marked as untrusted.
- **Nothing new connects to the internet.** The browser sends page content only to the local Claude Code. Claude Code sends it to Anthropic under the user's own plan and terms. No telemetry is added.
- **Development builds first.** The whole feature is behind `kVietBrowserAiAgent`. It is on in development builds and off in release builds until the owner decides (Q1, the AI agent risk appetite).
- **Not in this change:**
  - shipping, installing or changing Claude in Chrome: VietBrowser links to it and opens it; the user installs it from the store and signs in with their own account;
  - an agent loop run by the browser itself, with an API key or VietSoft's gateway (`add-model-gateway`, Q3);
  - ChatGPT, Codex and other agents: the MCP connector is open to any MCP client, but only Claude Code is tested and described;
  - the full policy engine, the evaluation suite and the red-team prompt-injection suite of roadmap rows 15 and 27. This change builds the browser-side rules listed above, which those rows will extend;
  - turning off Chromium's own remote debugging (`chrome://inspect`), which `browser-harness` uses. It stays as Chromium ships it, behind its own toggle and Allow dialog.

## Capabilities

### New Capabilities
- `ai-agent`: an outside agent, Claude Code first, controlling the browser on request:
  - the off-by-default setting and the connector;
  - connection approval;
  - the agent's own tab group, bar and stop control;
  - the tools;
  - the site permission, blocked sites, private fields, confirmations and challenge frames;
  - where the feature is not offered;
  - its place in the Tiện ích AI panel, with Claude in Chrome offered first;
  - and that nothing new connects.

### Modified Capabilities
None formally: no capability has a main spec yet. `ai-side-panel` (in `add-ai-side-panel`, not archived) keeps its requirements. The agent's status and stop control in the panel are specified in `ai-agent`. `background-connections` (in `establish-chromium-fork`) is unchanged: the agent adds a local channel, not a connection to the internet.

## Impact

- **Browser code** (overlay `fork/src/vietbrowser/`):
  - a new `browser/ai_agent/`: the local channel, the MCP messages, the session and its tab group, the tools (through the browser's internal DevTools sessions), the site rules and their list, the bar, the dialogs and the settings;
  - a new program `vietbrowser_agent_mcp`;
  - reuse of `ai_summary/` (the page text and the password-field check) and `ai_panel/` (the panel header);
  - strings in Vietnamese and English.
- **Chromium patches:** one new patch, for the feature's hooks in Chromium code: the infobar identifier, the navigation throttle hook and the program in the installer's file lists. The design keeps it small.
- **Packaging:** the connector joins the Linux package, the desktop Docker image and the Windows installer.
- **Tests:**
  - unit tests for the messages and the site rules;
  - browser tests driving the browser through the connector with a fake agent, never a real model;
  - browser tests of the panel's Claude in Chrome buttons, with a local test extension standing in for it;
  - a traffic scenario;
  - one manual run with the developer's own Claude Code and plan.
- **Documents:**
  - the roadmap (row 27 starts early; part of row 15);
  - the capability map;
  - a user page in Vietnamese and English;
  - `fork-gates.md` records.
- **Owner:**
  - Q1, the risk appetite, before release builds turn the feature on;
  - Q11, the Chrome Web Store's terms, before release builds offer Claude in Chrome;
  - the final list of blocked sites.
