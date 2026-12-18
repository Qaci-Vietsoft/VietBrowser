# Spec Delta

## Purpose

Defines how VietBrowser summarizes the page the user is reading, on the user's request: where the summary is offered, what leaves the device and only with consent, the summary's language and length, the source shown for every point, and what the user sees when no summary can be made.

## ADDED Requirements

### Requirement: Summary on request
The system SHALL offer the summary as "VietBrowser AI (thử nghiệm)" in the Tiện ích AI panel (since 2026-12-18, `add-ai-side-panel`), and "Tóm tắt trang" in the app menu and the context menu only while that panel is off. Choosing it SHALL open a side panel for the current tab that shows the page's summary. The system SHALL NOT send any page content to a gateway until the user chooses the action for that page, and SHALL send it again only when the user asks again.

#### Scenario: Summary from the AI panel
- **GIVEN** a gateway is configured, the user has agreed for the site `tin-tuc.test`, and the current tab shows an article on `tin-tuc.test`
- **WHEN** the user opens the Tiện ích AI panel and chooses "VietBrowser AI (thử nghiệm)"
- **THEN** a side panel opens next to the tab and shows a summary of the article
- **AND** the gateway received exactly one summary request

#### Scenario: Reading a page sends nothing
- **GIVEN** a gateway is configured and the user has agreed for `tin-tuc.test`
- **WHEN** the user loads, scrolls and leaves 3 pages of `tin-tuc.test` without choosing the action
- **THEN** the gateway receives no request

### Requirement: Shown as unavailable without a gateway
When no gateway address is configured, the system SHALL show the feature as unavailable in settings, with a short reason, and SHALL NOT offer the action in the Tiện ích AI panel, the app menu or the context menu.

#### Scenario: Build without a gateway address
- **GIVEN** a build with no gateway address and no development switch
- **WHEN** the user opens the app menu, right-clicks a web page, opens the Tiện ích AI panel, and opens the AI section of settings
- **THEN** neither menu offers "Tóm tắt trang" and the panel does not list "VietBrowser AI (thử nghiệm)"
- **AND** settings say that page summaries are unavailable in this version

### Requirement: Consent per site, naming the provider
Before the first summary of a page on a site, the system SHALL ask the user to agree to send the page's text. The request SHALL name the site and the provider that will receive the text, as the gateway reports it. Nothing SHALL be sent if the user declines or closes the panel. The user MAY choose to remember the answer for the site. Settings SHALL list the remembered sites and let the user remove them.

#### Scenario: First summary on a site
- **GIVEN** the gateway reports its provider as "Anthropic (Claude)" and the user has not agreed for `tin-tuc.test`
- **WHEN** the user chooses "Tóm tắt trang" on a page of `tin-tuc.test`
- **THEN** the panel asks for consent, naming `tin-tuc.test` and "Anthropic (Claude)"
- **AND** the gateway has received no summary request

#### Scenario: Declined
- **GIVEN** the panel asks for consent for `tin-tuc.test`
- **WHEN** the user declines
- **THEN** the gateway receives no summary request and the panel says that nothing was sent

#### Scenario: Remembered for the site
- **GIVEN** the user agreed for `tin-tuc.test` and chose to remember it
- **WHEN** the user asks for a summary of another page of `tin-tuc.test`
- **THEN** the summary is requested without asking again
- **AND** a page of `khac.test` still asks first

#### Scenario: Removed in settings
- **GIVEN** `tin-tuc.test` is remembered
- **WHEN** the user removes it in settings and asks for a summary of a page of `tin-tuc.test`
- **THEN** the panel asks for consent again

### Requirement: Only the page's text is sent
A summary request SHALL carry only the page's title, the text of the page as the user sees it, the summary language and a flag saying whether the text was cut. It SHALL NOT carry the page's URL, cookies, form field values or the content of password fields. When the text is longer than the configured limit, the system SHALL send only the beginning and SHALL tell the user that only part of the page was summarized.

#### Scenario: What a request carries
- **GIVEN** a page at `http://tin-tuc.test/bai-viet?id=123` whose text contains the sentence "Hà Nội có mưa lớn vào chiều nay." and which has a search box holding "tim kiem bi mat"
- **WHEN** the user asks for a summary and agrees
- **THEN** the request the gateway receives contains that sentence
- **AND** it does not contain `tin-tuc.test`, `bai-viet`, `id=123` or "tim kiem bi mat"

#### Scenario: Long page
- **GIVEN** a page whose text is three times the configured limit
- **WHEN** the user asks for a summary and agrees
- **THEN** the request holds no more text than the limit and says that the text was cut
- **AND** the panel says that only the first part of the page was summarized

### Requirement: Not offered where the page may be private
The system SHALL NOT offer the action, and SHALL NOT send a request, in incognito and guest windows, on browser and local pages (`chrome://`, `file://`, `data:`), on error and security warning pages, and on pages that contain a password field.

#### Scenario: Incognito window
- **GIVEN** a gateway is configured
- **WHEN** the user right-clicks a web page in an incognito window and opens the app menu there
- **THEN** neither menu offers "Tóm tắt trang"

#### Scenario: Sign-in page
- **GIVEN** a gateway is configured and the user has agreed for `ngan-hang.test`
- **WHEN** the current tab shows a page of `ngan-hang.test` with a password field
- **THEN** the action is unavailable for that page, the panel says why if it is open, and the gateway receives no request

#### Scenario: Warning page
- **GIVEN** a gateway is configured
- **WHEN** the current tab shows a phishing warning page
- **THEN** the action is unavailable and the gateway receives no request

### Requirement: Short summary in Vietnamese
The summary SHALL be in Vietnamese whatever the page's language, and SHALL hold at most 5 points. The panel SHALL show the summary as plain text: model output SHALL NOT be rendered as HTML, and SHALL NOT add links other than the source links of the next requirement.

#### Scenario: English page
- **GIVEN** an English article on `news.test`
- **WHEN** the user asks for a summary and agrees
- **THEN** the panel shows between 1 and 5 points, written in Vietnamese

#### Scenario: Markup and links in the answer
- **GIVEN** the gateway's answer contains `<b>bold</b>`, `<img src=x onerror=alert(1)>` and `https://lua-dao.test`
- **WHEN** the panel shows it
- **THEN** these appear as plain text, no script runs, and the panel has no link to `lua-dao.test`

### Requirement: A source for every point
Every point the panel shows SHALL list at least one passage of the page it is based on, quoted exactly as the page has it. Choosing a passage SHALL scroll the current tab to it and highlight it, without loading another page, and only the passage chosen last SHALL stay highlighted. The highlight SHALL begin and end within the passage, even when the passage's first or last words also appear earlier in the page. A point whose passages are not found in the text that was sent SHALL NOT be shown.

#### Scenario: Jump to the source
- **GIVEN** a summary whose first point is based on the passage "Hà Nội có mưa lớn vào chiều nay."
- **WHEN** the user chooses that passage in the panel
- **THEN** the tab scrolls to that sentence and highlights it, and the page is not reloaded

#### Scenario: Another source moves the highlight
- **GIVEN** the user chose the passage "Hà Nội có mưa lớn vào chiều nay." and the tab highlights it
- **WHEN** the user chooses another passage of the summary
- **THEN** the tab scrolls to the new passage and highlights it, and the first passage is no longer highlighted

#### Scenario: Passage whose first words come earlier
- **GIVEN** a page whose table of contents, at the top, lists "Lịch sử", a section "Lịch sử" further down whose heading is followed by edit links that cannot be selected, as on Wikipedia, and a summary point based on that section, from its heading to the end of its first paragraph
- **WHEN** the user chooses that passage
- **THEN** the tab scrolls to the section and highlights only text of the passage, not the page from the table of contents on

#### Scenario: Point without a source in the page
- **GIVEN** the gateway's answer has 3 points, one of which cites a passage that is not in the text sent
- **WHEN** the panel shows the summary
- **THEN** it shows only the 2 points whose passages are in the page

### Requirement: Clear messages when no summary is made
When the gateway cannot be reached, refuses the request, reports a limit, or returns no point with a source, the panel SHALL say in Vietnamese that no summary was made and why, in words a user understands, and SHALL offer to try again. The panel SHALL NOT show a partial or unsourced summary in that case.

#### Scenario: Gateway not running
- **GIVEN** the configured gateway address does not answer
- **WHEN** the user asks for a summary and agrees
- **THEN** the panel says that the summary service cannot be reached and offers to try again

#### Scenario: Request limit reached
- **GIVEN** the gateway answers that the hourly limit is reached
- **WHEN** the user asks for a summary
- **THEN** the panel says that the limit is reached and when to try again
