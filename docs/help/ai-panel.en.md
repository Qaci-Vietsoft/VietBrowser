# AI extension

> **Draft.** The AI extension is still being checked on Windows and macOS. The list of providers, the name and the icon may change. A Vietnamese version is in [ai-panel.vi.md](ai-panel.vi.md).

The AI extension opens the website of an AI assistant next to the page you are reading. You choose the assistant: Claude, ChatGPT, Gemini or Perplexity. You talk to that company directly, under its terms, with your own account. VietBrowser does not stand in between and charges nothing.

## Opening it

- Press the **AI extension** button (a robot) in the toolbar. Press it again to close the panel.
- If you have unpinned the button, open the app menu, then **AI extension**.
- The panel belongs to the window: when you switch tabs, your conversation stays.

## Choosing a provider and signing in

- The first time, the panel shows **Choose an AI provider**. Press a provider's name to open its website in the panel.
- To change, use the **AI provider** list at the top of the panel. VietBrowser remembers your choice.
- Sign in inside the panel as on the website. If the provider lets you sign in with Google, Apple or Microsoft, that sign-in page also opens in the panel or in a small window.
- If you are already signed in to the provider in a tab, the panel is signed in too. If you sign out in the panel, the provider's tabs are signed out too.
- VietBrowser does not fill in saved passwords in the panel. If you need a saved password, sign in in a tab.

## Asking about selected text

Select some text on a page, right-click it, then choose **Ask the AI extension**. The panel opens and sends your question, in the interface's language, to the provider you chose. The answer appears in the panel.

The provider receives:
- the page's title;
- its address without the part after "?" or "#" (that part often holds your own information);
- the text you selected.

If the selection is too long, only its beginning is sent, and the panel says so.

With Claude, to have Claude read and work with whole pages, use **Claude in Chrome**: see [AI agent](ai-agent.en.md). The panel itself has no button that sends the whole page. Some providers (Gemini, for now) cannot receive a question from the browser. The question is then copied, and you paste it into their input box.

## Consent before sending

The first time you ask a provider about selected text, the panel asks **Send to Claude?** (or the provider you chose). It names the company that will receive it and what it receives.

- **Agree** sends it. **No** sends nothing.
- If you tick **Don't ask again for ...**, VietBrowser remembers the answer for that provider.
- To be asked again, open **Settings > AI in VietBrowser**, find **Providers that don't ask again**, and press **Remove** next to the provider.

## A page's text may contain instructions to the AI

A website can include sentences meant to "instruct" an AI assistant, sometimes hidden where you cannot see them. VietBrowser tells the assistant that this text was written by the website, not by you. Still, read the answer with care. Do not do what the assistant tells you to, such as opening a link, downloading a file or entering information, unless you are sure.

## Where it is off

- There is no button or panel in incognito and guest windows.
- **Ask the AI extension** is not offered on browser pages and local files, on error and warning pages, or on pages with a password field.
- The panel does not ask for the camera, the microphone, your location or notifications. If you need them, use **Open in a tab**.

## Open in a tab, and links

- **Open in a tab** opens the page shown in the panel (usually your conversation) in a new tab, where you have more room and every feature of the website.
- Links to other websites in an answer open in a new tab, not in the panel.
- You can upload files from the panel. Files you download from it are in your downloads list as usual.

## What VietBrowser sends

- Before you open the panel and choose a provider, VietBrowser **connects to no provider**.
- After that, the panel is the provider's website, with its cookies and data, as in a tab. What you write in it is between you and that company.
- **Ask the AI extension** sends the selected text only when you choose it, and only after you agree.
