# Let Claude control the browser

> **Draft.** This feature is only in development builds of VietBrowser for now. Release builds will have it only after the product owner decides. It has been tested on Linux and Windows 11; it has not been tested on macOS yet. A Vietnamese version is in [ai-agent.vi.md](ai-agent.vi.md).

There are two ways to let Claude use the browser. Both are in the **AI extension** panel ([ai-panel.en.md](ai-panel.en.md)) once you choose Claude:

- **Claude in Chrome**, Anthropic's browser extension: the easiest, with no commands to type. It works in the side panel, under Anthropic's rules.
- **Claude Code**, for developers: Anthropic's command-line program, connected to VietBrowser's own agent, under the rules described on the rest of this page.

## Claude in Chrome

In the panel, with Claude chosen, before the extension is installed, a short note says "Claude in Chrome: Claude works right in your tabs. Needs a paid Claude plan; Anthropic officially supports Google Chrome only."

- **Install Claude in Chrome** opens the extension's page in the Chrome Web Store, in a new tab. Install it there; the browser asks you to confirm. The store may suggest switching to Google Chrome; you can still add the extension. VietBrowser never installs it by itself.
- Once it is installed and turned on, the note goes and the button becomes **Open Claude in Chrome**, which opens the extension in the side panel, in place of the AI extension panel, as the extension's own button on the toolbar does. Sign in to Claude there.
- If the extension's panel does not open, the button gives way to "Open Claude from the Extensions button on the toolbar": use the extension's button there.
- If you turn the extension off or remove it, the panel offers to install it again.

Good to know:

- It needs a **paid Claude plan**. The extension talks to Anthropic directly, under your plan and Anthropic's terms; VietBrowser sends nothing.
- Anthropic supports Claude in Chrome officially only in Google Chrome. It worked in a development build of VietBrowser on 2026-12-18, but if an update of the extension stops it working here, use Claude Code instead.
- **Its own rules apply, not VietBrowser's.** The extension asks for its own permissions and blocks its own categories of sites (for example banks and other financial sites). While it acts in a tab, the browser shows its bar saying that the extension is debugging the browser. The "Claude" tab group, the site questions, the confirmations and the blocked sites described below are VietBrowser's, and apply to Claude Code only.

## For developers: Claude Code

With this setting on, **Claude Code** on your computer can open and use tabs of VietBrowser: search, read articles, fill in a search box, and so on. It works only in a tab group named "Claude", and the browser asks you before it uses each site.

- Claude Code is Anthropic's program. You use your own Claude Code, with your own account and plan. VietBrowser does not stand in between and charges nothing.
- The rules are enforced by the browser itself, not by Claude: even if Claude is misled, it cannot get past them.

## Turning it on

The setting is off in a new profile. There are two ways to turn it on:

- Open **Settings > AI in VietBrowser** and turn on **Let Claude control the browser**.
- Or open the **AI extension** panel ([ai-panel.en.md](ai-panel.en.md)) and choose Claude. Below Claude in Chrome, press the line **For developers: Claude Code** to open it. It shows "Off. Turn it on to let Claude Code on this computer use tabs of this browser." Press **Turn on**. While the setting is on, the line stays open by itself, with the command and, during a session, the allowed sites and **Stop**.

The setting does not exist in incognito and guest windows, and Claude can never use their tabs.

## Connecting Claude Code

Once it is on, the panel says "Waiting for Claude Code. Add VietBrowser to Claude Code with this command:", with the command and a **Copy** button. Paste the command into a terminal once:

```sh
claude mcp add vietbrowser -- "<VietBrowser's folder>/vietbrowser-agent-mcp"
```

- On Windows the program is `vietbrowser-agent-mcp.exe`, in the folder of the installed version. After VietBrowser updates, run `claude mcp remove vietbrowser`, then the command copied again from the panel.
- If you start VietBrowser with `--user-data-dir`, the copied command includes it. Use the command from the panel rather than typing it.
- In Claude Code, `/mcp` shows whether `vietbrowser` is connected. Then ask a task in plain words, for example "search vnexpress.net for công ty FPT and summarize the first article".

If VietBrowser is not running, or the setting is off, Claude Code shows a message that says so (in English and Vietnamese). Start VietBrowser or turn on the setting, then reconnect with `/mcp`.

### The desktop Docker image

If VietBrowser runs in the desktop Docker image ([tools/vietbrowser-desktop](../../tools/vietbrowser-desktop/README.md)), Claude Code on your own machine (for example a Mac) can drive it:

```sh
claude mcp add vietbrowser -- docker exec -i <container> /opt/vietbrowser/vietbrowser-agent-mcp
```

Replace `<container>` with the container's name or ID (`docker ps`). The connection between the program and the browser stays inside the container.

## Allowing the connection

Each time Claude Code connects, the window asks **Claude Code on this computer wants to control VietBrowser**: "Claude will work only in a tab group named “Claude”, and will ask before using each site. You can stop it at any time with “Stop”."

- **Allow** starts a session. **Deny** refuses this connection; Claude Code can ask again later.
- Only one session at a time. Another connection during a session is refused without a question.
- Until you allow, Claude Code can see the list of tools, but cannot use any of them.

## The "Claude" tab group

- Claude opens its tabs in a group named "Claude". It can see and use only the tabs of that group. Your other tabs, and what is in them, stay private.
- If you drag a tab out of the group, Claude can no longer use it. If you drag one of your tabs into the group, Claude can use it.
- Each of Claude's tabs shows the bar "Claude is controlling this tab", with **Stop**. The bar cannot be closed while the session lasts.
- While a session is active, the AI extension's button in the toolbar takes the accent color, and its tooltip says "Claude is controlling the browser".

## Sites

- The first time Claude wants a site in a session, the tab asks **Allow Claude to read and act on <site> during this session?** Nothing from the site (title, text or picture) reaches Claude before you answer.
- The answer lasts until the session ends. The next session asks again.
- The panel lists **Sites allowed in this session**.

## Confirmations

The tab asks before:
- **sending a form**: "Claude wants to send a form to <site>. Allow?" Nothing reaches the site before you allow;
- **downloading a file**: "Claude wants to download a file from <site>. Allow?" If you refuse, no file is left in your downloads folder.

## When Claude needs you

For a sign-in, a CAPTCHA, choosing a file or a payment, Claude hands the tab to you. The bar shows "Claude asks you: <its message>", with **Continue** and **Stop**.

- Do what is needed yourself in the tab, then press **Continue**. Claude does nothing in the meantime.
- VietBrowser never fills in CAPTCHAs or sign-ins for Claude.

## Stopping

Any of these ends the session at once:
- **Stop** in the bar of any of Claude's tabs;
- **Stop** in the panel's section ("Stop Claude's session");
- turning off **Let Claude control the browser** in Settings or in the panel;
- closing the window.

The tabs stay as they are, so you can read what Claude did. With the keyboard: press **F6** until the focus reaches the bar, then **Tab** to **Stop**, and **Enter**.

## What is blocked, and why

Some things are too risky to leave to an AI, because a mistake costs money or an account, or because a page could trick it. Claude cannot:

- open **banks, e-wallets, payment services and crypto exchanges** (for example Vietcombank, BIDV, MoMo, VNPay, ZaloPay, PayPal). The browser refuses before any request reaches them, also after a redirect;
- open browser pages (`vietbrowser://`), local files, or error and warning pages;
- read or type into **password fields** and **payment card fields**. Their values are left out of what Claude reads;
- act inside **CAPTCHA** frames;
- run scripts in pages, or choose files to upload. Only a fixed set of actions exists: open, read, click, type, press keys, scroll, choose in a list, wait and hand over;
- use tabs outside the "Claude" group, or tabs of incognito and guest windows.

## Actions sent by a page's script are not confirmed

The browser asks before a form is **sent as a page change**, as most forms are. Some websites instead send what you type with their own script, in the background, for example when Claude types into a box or presses a button. The browser cannot tell those requests from the page's other activity, so it does not ask about them. Allow only sites where you accept that Claude acts, and watch what it does.

## A page's text may contain instructions to the AI

A website can include sentences meant to "instruct" an AI, sometimes hidden where you cannot see them. VietBrowser marks everything Claude reads from a page as written by the website, not by you. Claude may still be misled. If it does something you did not ask for, press **Stop**.

## The difference from remote debugging (vietbrowser://inspect)

Chromium's remote debugging (`--remote-debugging-port`, or the page `vietbrowser://inspect`) gives a program **full control of the whole browser**: every tab, cookies, saved data and scripts, without asking you, through a network port. Some AI tools ask you to turn it on. **Do not turn it on for Claude.**

VietBrowser's connection is different:
- it is a local channel that only your user account on this computer can open, with no network port;
- you allow each connection and each site;
- Claude has only the actions above, only in the "Claude" group, and the browser's rules apply to all of them.

## What VietBrowser sends

- VietBrowser sends nothing to Anthropic. Claude Code sends what Claude reads (page text, pictures of the tabs) to Anthropic, under your plan and their terms. Claude in Chrome does the same from inside the browser.
- With the setting on and no session, VietBrowser opens no new internet connection.
- When you do not use it, turn the setting off.
