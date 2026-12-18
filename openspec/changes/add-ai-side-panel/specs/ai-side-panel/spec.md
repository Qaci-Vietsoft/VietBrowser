# Spec Delta

## Purpose

Defines "Tiện ích AI": a toolbar button and a window-wide side panel that show an AI provider's own website. It covers how the user chooses a provider and signs in with their own account, where the panel's pages may go, what the panel allows, and how the current page or a selection is sent to the provider only on request and with consent. It also covers where the feature is not offered, and that nothing connects before the user asks.

## ADDED Requirements

### Requirement: AI button on the toolbar
The system SHALL show a "Tiện ích AI" ("AI extension") button on the toolbar of normal browser windows, pinned by default. Pressing it SHALL open the AI panel, or close it when it is open. The user SHALL be able to unpin the button; the panel SHALL stay reachable from the app menu.

#### Scenario: Opening from the toolbar
- **GIVEN** a new profile in a normal window
- **WHEN** the user presses the Tiện ích AI button
- **THEN** a side panel opens on the window's side, with the button shown as pressed

#### Scenario: Unpinned button
- **GIVEN** the user unpinned the Tiện ích AI button
- **WHEN** the user chooses "Tiện ích AI" in the app menu
- **THEN** the panel opens and the button shows on the toolbar while the panel is open

### Requirement: One panel for the window
The AI panel SHALL belong to the window, not to a tab. Switching tabs SHALL keep the panel and its provider page as they are. Closing and reopening the panel in the same window SHALL show the same provider page, without loading it again.

#### Scenario: Switching tabs
- **GIVEN** the panel shows a conversation with Claude
- **WHEN** the user switches to another tab of the same window
- **THEN** the panel still shows the same conversation

#### Scenario: Closed and reopened
- **GIVEN** the panel shows a conversation with ChatGPT
- **WHEN** the user closes the panel and opens it again in the same window
- **THEN** the same conversation is shown and the provider page was not loaded again

### Requirement: Choosing a provider
The first time the panel opens, it SHALL list the providers with their names and one line each. It SHALL say that the conversation is with the chosen provider, under that provider's terms. The system SHALL remember the choice for the profile. A control at the top of the panel SHALL let the user change provider at any time.

#### Scenario: First opening
- **GIVEN** a new profile
- **WHEN** the user opens the panel
- **THEN** the panel lists Claude, ChatGPT, Gemini and Perplexity, and no provider page is loaded

#### Scenario: Choice remembered
- **GIVEN** the user chose Perplexity and restarted the browser
- **WHEN** the user opens the panel
- **THEN** the panel shows Perplexity's website without asking again

#### Scenario: Changing provider
- **GIVEN** the panel shows Claude
- **WHEN** the user chooses Gemini from the control at the top of the panel
- **THEN** the panel shows Gemini's website and Gemini is remembered

### Requirement: Providers come with the build
The providers listed SHALL be the ones in the build's provider list. The system SHALL NOT download a list of providers or change it remotely.

#### Scenario: No list from the network
- **GIVEN** a new profile with the network watched
- **WHEN** the user opens the panel and reads the provider list
- **THEN** no request was made to fetch the list

### Requirement: The real provider website and account
The panel SHALL show the chosen provider's own website, where the user signs in with their own account. The panel SHALL use the profile's normal cookies and site data. The system SHALL NOT read, store or send the content of the provider's pages, nor keep any sign-in data beyond the site's own cookies and storage.

#### Scenario: Already signed in on a tab
- **GIVEN** the user is signed in to `chatgpt.com` in a tab of the same profile
- **WHEN** the user opens the panel with ChatGPT chosen
- **THEN** the panel shows the user signed in

#### Scenario: Signed out in the panel
- **GIVEN** the user signed out of Claude in the panel
- **WHEN** the user opens `claude.ai` in a tab of the same profile
- **THEN** the tab shows the user signed out

### Requirement: Sign-in through another company
When a provider's sign-in goes through an address in its list of sign-in addresses, such as Google, Apple or Microsoft sign-in, the system SHALL allow it in the panel or in a pop-up window. After sign-in, the user SHALL be back on the provider's website in the panel.

#### Scenario: Sign in with Google
- **GIVEN** the panel shows Perplexity's sign-in page
- **WHEN** the user chooses to continue with Google and completes Google's sign-in
- **THEN** the panel shows Perplexity with the user signed in

### Requirement: Other sites open in a tab
The panel SHALL show only the chosen provider's website and its sign-in addresses. A link or a navigation to any other address SHALL open in a new tab of the window instead.

#### Scenario: Link in an answer
- **GIVEN** the panel shows an answer from Perplexity with a link to `tin-tuc.test`
- **WHEN** the user clicks the link
- **THEN** `tin-tuc.test` opens in a new tab and the panel still shows Perplexity

### Requirement: Open in a tab
The panel SHALL offer "Mở trong tab" ("Open in a tab"). It SHALL open the panel's current provider address in a new tab of the window.

#### Scenario: Moving a conversation to a tab
- **GIVEN** the panel shows a conversation with Claude
- **WHEN** the user chooses "Mở trong tab"
- **THEN** a new tab opens on the same Claude address

### Requirement: What the panel allows
The panel SHALL allow file upload through the system's file chooser and downloads through the browser's downloads. It SHALL refuse camera, microphone, location, notifications and other device or permission requests from the provider page. It SHALL say that they work after "Mở trong tab".

#### Scenario: Uploading a file
- **GIVEN** the panel shows ChatGPT
- **WHEN** the user attaches a file
- **THEN** the system's file chooser opens and the chosen file is uploaded

#### Scenario: Microphone asked for
- **GIVEN** the panel shows Gemini
- **WHEN** the page asks for the microphone
- **THEN** the request is refused without a permission prompt, and the panel says that voice works in a tab

### Requirement: Nothing connects before the user asks
The system SHALL NOT make any request to an AI provider at startup, while the panel has not been opened, or before a provider is chosen. It SHALL NOT load a provider page ahead of time.

#### Scenario: Idle browser
- **GIVEN** a profile with Claude chosen and the panel closed since startup, with the network watched
- **WHEN** the browser runs idle for 5 minutes with 3 tabs open
- **THEN** no request reached any address in the provider list

### Requirement: Summarize this page
The panel SHALL offer "Tóm tắt trang này" ("Summarize this page"). On a click, the system SHALL build a prompt in the interface language. The prompt SHALL hold the page's title, its address without query or fragment, and its main text, cut to fit the provider's prompt address. The system SHALL open that address in the panel, and SHALL say when the text was cut.

#### Scenario: Article summarized with Claude
- **GIVEN** Claude is chosen, consent was given for Claude, and the current tab shows an article on `tin-tuc.test`
- **WHEN** the user chooses "Tóm tắt trang này"
- **THEN** the panel opens Claude's prompt address with a prompt holding the article's title, its address and its text

#### Scenario: Long page
- **GIVEN** the current tab shows an article longer than the provider's limit
- **WHEN** the user chooses "Tóm tắt trang này"
- **THEN** only the beginning of the text is sent, and the panel says that the page was too long to send whole

#### Scenario: Address with a query
- **GIVEN** the current tab's address is `https://tin-tuc.test/bai?id=5&token=abc#doan-2`
- **WHEN** the user chooses "Tóm tắt trang này"
- **THEN** the prompt holds `https://tin-tuc.test/bai` and neither `token=abc` nor `doan-2`

### Requirement: Ask about the selected text
The context menu of selected text on a web page SHALL offer "Hỏi Tiện ích AI" ("Ask the AI extension"). Choosing it SHALL open the panel and send the selection to the chosen provider, in the same way as "Tóm tắt trang này".

#### Scenario: Selection sent
- **GIVEN** ChatGPT is chosen and consent was given for ChatGPT
- **WHEN** the user selects a paragraph and chooses "Hỏi Tiện ích AI"
- **THEN** the panel opens and ChatGPT receives a prompt holding the paragraph

### Requirement: Provider without a prompt address
For a provider that has no prompt address in the provider list, a quick action SHALL put the prompt on the clipboard instead of sending it. The panel SHALL say to paste it into the provider's input.

#### Scenario: Copy instead of send
- **GIVEN** the chosen provider has no prompt address
- **WHEN** the user chooses "Tóm tắt trang này"
- **THEN** the prompt is on the clipboard, nothing was sent, and the panel says to paste it

### Requirement: Consent before page content goes to a provider
Before a quick action first sends page content to a provider, the system SHALL ask for consent. The request SHALL name the provider and its company, and list what is sent. The user SHALL be able to have the answer remembered for that provider. Settings SHALL be able to clear what was remembered.

#### Scenario: First quick action with a provider
- **GIVEN** the user never gave consent for Perplexity
- **WHEN** the user chooses "Tóm tắt trang này" with Perplexity chosen
- **THEN** the panel asks for consent, naming "Perplexity", and lists the title, the address without query and the page's text

#### Scenario: Declined
- **WHEN** the user declines consent
- **THEN** nothing is sent and the panel stays on the provider's page

#### Scenario: Cleared in settings
- **GIVEN** consent for Claude was remembered
- **WHEN** the user clears it in settings and then chooses "Tóm tắt trang này" with Claude
- **THEN** the panel asks for consent again

### Requirement: Not offered where pages may be private
The system SHALL NOT show the Tiện ích AI button or panel in incognito and guest windows. The quick actions SHALL be unavailable, with the reason shown, on browser and local pages (`chrome://`, `file://`, `data:`), on error and security warning pages, and on pages that contain a password field.

#### Scenario: Incognito window
- **WHEN** the user opens an incognito window
- **THEN** its toolbar has no Tiện ích AI button and its app menu has no Tiện ích AI item

#### Scenario: Sign-in page
- **GIVEN** the panel is open and the current tab shows a page with a password field
- **WHEN** the user looks at "Tóm tắt trang này"
- **THEN** the action is unavailable, the panel says why, and the context menu of selected text on that page does not offer "Hỏi Tiện ích AI"

### Requirement: The development summary in the panel
The system SHALL NOT offer "Tóm tắt trang" in the app menu or in the context menu of a page. In a build with an AI gateway configured, the provider list SHALL add "VietBrowser AI (thử nghiệm)", which opens the page summary with its sources for the current tab. A build without a gateway SHALL NOT list it.

#### Scenario: Release build
- **GIVEN** a build with no gateway address
- **WHEN** the user opens the app menu, right-clicks a page and opens the provider list
- **THEN** none of them offers "Tóm tắt trang" or "VietBrowser AI (thử nghiệm)"

#### Scenario: Development build with a gateway
- **GIVEN** a build with a gateway address
- **WHEN** the user chooses "VietBrowser AI (thử nghiệm)" in the provider list
- **THEN** the side panel shows the page summary of the current tab, as `ai-page-summary` defines it

### Requirement: Keyboard and screen reader
The button, the provider list, the panel's top controls, the quick actions and the consent request SHALL be reachable with the keyboard alone. Each SHALL have a name that a screen reader announces in the interface language.

#### Scenario: Keyboard only
- **WHEN** the user opens the panel, chooses a provider and runs "Tóm tắt trang này" with the keyboard alone
- **THEN** every step can be done, and focus moves into the provider page after it loads
