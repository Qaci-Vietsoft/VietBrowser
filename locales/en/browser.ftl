### Browser chrome: brand, tab strip, navigation controls, omnibox, security
### indicator and site information, permission indicator, menu, browser notices
### shown over the page, and browser-owned script dialogs.

## Brand

-brand-name = VietBrowser
# The application name: window title and accessible name of the main area.
app-name = { -brand-name }

## Window regions (F6 focus regions)

chrome-toolbar =
    .aria-label = Browser toolbar
content-area =
    .aria-label = Web page content

## Tab strip

tab-strip =
    .aria-label = Tabs
tab-new = New tab
tab-close = Close tab
# $title (String) - the title of the tab to close.
tab-close-named =
    .aria-label = Close { $title }
tab-untitled = Untitled
tab-loading = Loading…
tab-crashed = This tab stopped working
tab-unresponsive = This tab is not responding
# $count (Number) - the number of open tabs.
tab-count =
    { $count ->
        [one] { $count } tab
       *[other] { $count } tabs
    }
tab-reopen-closed = Reopen closed tab
# Announced to screen readers after a keyboard reorder.
# $position (Number) - the new position; $total (Number) - the number of tabs.
tab-moved = Tab moved to position { $position } of { $total }

## Navigation controls

nav-back = Back
nav-forward = Forward
nav-reload = Reload
nav-stop = Stop loading
nav-home = Home page

## Omnibox

omnibox =
    .aria-label = Address and search bar
    .placeholder = Search or enter address
omnibox-suggestions =
    .aria-label = Suggestions
# $engine (String) - the name of the default search engine.
omnibox-search-with = Search with { $engine }
omnibox-suggestion-history = From history
omnibox-suggestion-url = Go to address
omnibox-remove-suggestion = Remove from history

## Search engines (proper names, the same in both catalogs)

search-engine-google = Google
search-engine-bing = Bing
search-engine-coccoc = Cốc Cốc
search-engine-custom = custom search engine

## Security indicator and site information

security-indicator =
    .aria-label = View site information
# $state (String) - the name of the current security state, for example “Secure”.
security-indicator-named =
    .aria-label = { $state }. View site information
security-neutral = Site information
    .description = { -brand-name } has no security information for this page yet.
security-secure = Secure
    .description = Your connection to this site is secure.
security-not-secure = Not secure
    .description = Your connection to this site is not secure. Do not enter sensitive information such as passwords or card numbers on this site.
security-broken-https = Not secure
    .description = This site uses HTTPS, but the connection has problems, for example an invalid certificate or insecure content.
security-internal = { -brand-name } page
    .description = This page is built into { -brand-name }.
security-local-file = File
    .description = You are viewing a local or shared file.
cert-details-title = Certificate
cert-subject = Issued to
cert-issuer = Issued by
cert-valid-from = Valid from
cert-valid-until = Valid until
cert-fingerprint = SHA-256 fingerprint
cert-details-unavailable = Certificate details are not available for this page.

## Permission indicator

# $origin (String) - the origin whose permission requests were blocked.
permission-blocked-indicator =
    .aria-label = Permissions blocked for { $origin }
permission-blocked-title = Blocked on this site
# $permissions (String) - the names of the blocked permissions, separated by commas.
permission-blocked-summary = Blocked: { $permissions }
# $origin (String) - the embedded origin; $embedder (String) - the top-level origin.
permission-blocked-embedded = { $origin } embedded in { $embedder }

## Menu

menu =
    .aria-label = Menu
menu-new-tab = New tab
menu-new-window = New window
menu-reopen-closed-tab = Reopen closed tab
menu-history = History
menu-settings = Settings
menu-fullscreen = Full screen
menu-about = About { -brand-name }
menu-exit = Exit

## Full screen, pop-ups and downloads

# $origin (String) - the origin of the page; $key (String) - the key that exits full screen.
fullscreen-notice = { $origin } is now full screen. Press { $key } to exit.
fullscreen-exit = Exit full screen
# The name of the Escape key in the full screen notice.
fullscreen-key-escape = Esc
popup-blocked = Pop-up blocked
    .description = This site tried to open a pop-up window.
# $file (String) - the name of the downloaded file.
download-saved = { $file } was saved to your Downloads folder.

## Browser-owned script dialogs

# $origin (String) - the origin of the page that opened the dialog.
dialog-origin-says = { $origin } says
dialog-ok = OK
dialog-cancel = Cancel
dialog-prompt-input =
    .aria-label = Your answer
dialog-leave-page-title = Leave this page?
dialog-leave-page-body = Changes you made may not be saved.
dialog-leave = Leave
dialog-stay = Stay
