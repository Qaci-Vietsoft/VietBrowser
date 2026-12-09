### Internal pages: new tab page, history page and settings page.

## New tab page

new-tab-title = New tab
new-tab-search =
    .aria-label = Search the web
    .placeholder = Search or enter address
new-tab-top-sites = Frequently visited
# $title (String) - the title of the site to remove.
new-tab-remove-top-site =
    .aria-label = Remove { $title }

## History page

history-title = History
history-search =
    .aria-label = Search history
    .placeholder = Search history
# Day headings; older days show a formatted date instead.
history-today = Today
history-yesterday = Yesterday
history-empty = Your browsing history is empty.
# $query (String) - the search text.
history-no-results = No history entries match “{ $query }”.
history-delete-entry = Delete from history
# $title (String) - the title of the entry to delete.
history-delete-entry-named =
    .aria-label = Delete { $title } from history
history-delete-range = Delete history
history-range-last-hour = Last hour
history-range-last-day = Last 24 hours
history-range-last-7-days = Last 7 days
history-range-last-4-weeks = Last 4 weeks
history-range-all-time = All time
history-load-more = Show more

## Clear browsing data

clear-data-title = Clear browsing data
clear-data-time-range = Time range
clear-data-history = Browsing history
clear-data-cookies = Cookies and other site data
clear-data-cache = Cached images and files
clear-data-confirm = Clear data
clear-data-done = Browsing data cleared.
clear-data-cancel = Cancel

## Settings page: common

settings-title = Settings
settings-search =
    .aria-label = Search settings
    .placeholder = Search settings
# $query (String) - the search text.
settings-no-results = No settings match “{ $query }”.
settings-reset-section = Reset to defaults
# $section (String) - the name of the settings section.
settings-reset-section-named =
    .aria-label = Reset to defaults: { $section }
settings-reset-confirm = Reset the settings in this section to their defaults?
settings-reset = Reset
settings-cancel = Cancel
settings-restart-required = Restart { -brand-name } to apply this change.
settings-error-generic = This setting could not be saved. Try again.

## Settings page: sections

settings-section-search = Search
settings-section-startup = Startup and home page
settings-section-languages = Languages
settings-section-privacy = Privacy and security

## Settings page: search

settings-search-engine = Search engine
    .description = Used when you search from the address bar.
settings-search-engine-custom = Custom
settings-search-template = Custom search address
    .description = An https address with %s where the search terms go.
    .placeholder = https://example.com/search?q=%s
settings-error-search-template = The address must use https and contain %s where the search terms go.

## Settings page: startup and home page

settings-startup = When { -brand-name } starts
settings-startup-new-tab = Open the new tab page
settings-startup-home-page = Open the home page
settings-home-page = Home page
    .placeholder = https://
settings-error-home-page = Enter a valid http or https address.
settings-new-tab-page = The new tab page shows
settings-new-tab-page-top-sites = Frequently visited sites
settings-new-tab-page-blank = A blank page

## Settings page: languages

settings-ui-language = Display language
    .description = The language of menus, settings and browser pages.
settings-content-languages = Preferred languages for websites
    .description = Websites that offer several languages use the first one they support.
settings-content-languages-auto = Same as the display language
settings-content-languages-vi-en = Tiếng Việt, then English
settings-content-languages-en-vi = English, then Tiếng Việt
# Language names are written in their own language in both catalogs.
language-vi = Tiếng Việt
language-en = English

## Settings page: privacy and security

settings-reputation = Protect against dangerous sites and downloads (Microsoft SmartScreen)
settings-reputation-disclosure = When this is on, information about the pages you visit and the files you download is sent to Microsoft to be checked.
settings-reputation-privacy-link = Microsoft privacy statement
settings-reputation-disable-title = Turn off protection?
settings-reputation-disable-body = Without SmartScreen, { -brand-name } will not warn you about phishing sites and dangerous downloads.
settings-reputation-disable-confirm = Turn off
settings-protection-unavailable = Phishing and malware protection is not available on this platform.
    .description = On this platform, { -brand-name } cannot check the pages you visit against a list of dangerous sites. Be careful when entering personal information.
