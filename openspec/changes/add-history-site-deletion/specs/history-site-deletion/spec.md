# Spec Delta

## Purpose

Defines how a user removes every visit to one site from VietBrowser's browsing history in a single action, so that none of the site's pages stays in history, in history search or in the address bar's history suggestions.

## ADDED Requirements

### Requirement: Remove all visits to a site from the history page
The history page SHALL offer, for each entry of a web page, an action that removes from history every visit to that entry's site. The site SHALL be exactly what "More from this site" lists for that entry: its domain as the page shows it, and that domain's subdomains.

#### Scenario: More visits than the page has loaded
- **GIVEN** history holds 200 visits to 200 pages of `nhieu-trang.test` and 1 visit to `khac.test`
- **WHEN** the user opens the menu of a `nhieu-trang.test` entry on the history page, chooses "Delete all from this site" and confirms
- **THEN** history holds no visit to any page of `nhieu-trang.test`
- **AND** the visit to `khac.test` is still in history

#### Scenario: Subdomains included
- **GIVEN** history holds visits to `www.vi-du.test/a`, `tin-tuc.vi-du.test/b` and `vi-du.test/c`, and the entry for `www.vi-du.test/a` shows the domain `vi-du.test`
- **WHEN** the user removes all from that entry's site and confirms
- **THEN** history holds no visit to any of the three pages

#### Scenario: Other sites untouched
- **GIVEN** history holds visits to `vi-du.test` and to `vi-du-khac.test`
- **WHEN** the user removes all from the site `vi-du.test` and confirms
- **THEN** the visits to `vi-du-khac.test` are still in history

### Requirement: Confirmation before removal
The action SHALL ask for confirmation in a dialog that names the site and says that the site's pages and its subdomains are removed from history on this device. Nothing SHALL be removed unless the user confirms.

#### Scenario: Cancelled
- **GIVEN** history holds visits to `nhieu-trang.test`
- **WHEN** the user chooses "Delete all from this site" for it and then cancels the dialog
- **THEN** every visit to `nhieu-trang.test` is still in history

#### Scenario: Dialog in Vietnamese
- **GIVEN** the interface language is Vietnamese
- **WHEN** the user chooses the action for an entry of `nhieu-trang.test`
- **THEN** the menu item, the dialog's text and its buttons are in Vietnamese, and the dialog names `nhieu-trang.test`

### Requirement: Removed pages are no longer suggested or found
After the removal, the site's pages SHALL no longer appear in the address bar's history suggestions or learned shortcuts, in history search or in the history page's list. Other data of the site, such as cookies, cache and site settings, SHALL stay.

#### Scenario: Address bar after removal
- **GIVEN** the user removed all from `nhieu-trang.test`, which had been visited 200 times
- **WHEN** the user types `nhieu-trang` in the address bar
- **THEN** no suggestion from history or from learned shortcuts leads to a page of `nhieu-trang.test`

#### Scenario: History search after removal
- **GIVEN** the user removed all from `nhieu-trang.test`, whose pages were titled `Trang số 0` to `Trang số 199`
- **WHEN** the user searches the history page for `Trang số`
- **THEN** no result is shown

#### Scenario: The list updates
- **WHEN** the removal of a site completes
- **THEN** the history page's list no longer shows the site's entries, without a manual reload
- **AND** a screen reader announces that the site's history was removed

#### Scenario: Cookies kept
- **GIVEN** `nhieu-trang.test` has set a cookie
- **WHEN** the user removes all from that site
- **THEN** the cookie is still stored

### Requirement: Only where deleting history is allowed
The action SHALL NOT be shown, and the browser SHALL refuse it, where deleting browsing history is not allowed: when the AllowDeletingBrowserHistory policy or preference is false. It SHALL be shown only for entries of web pages that have a domain.

#### Scenario: Policy forbids deleting history
- **GIVEN** the AllowDeletingBrowserHistory policy is false
- **WHEN** the user opens the menu of an entry on the history page
- **THEN** "Delete all from this site" is not shown
- **AND** a request to remove a site's history sent to the browser anyway removes nothing

#### Scenario: Entry without a domain
- **GIVEN** history holds a visit to a `file:` page
- **WHEN** the user opens that entry's menu
- **THEN** "Delete all from this site" is not shown
