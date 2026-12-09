### Error pages, renderer failure pages, start-up failures, the certificate
### interstitial, the HTTPS-first warning, the reputation warning, the external
### application prompt, permission names and browser notices.

## Navigation error pages
## Each message is the page heading; .description explains the error.
## $host (String) - the host name the browser tried to reach.

error-retry = Try again
# $code (String) - a technical error code.
error-code = Error code: { $code }
error-name-not-resolved = This site can't be reached
    .description = The address { $host } could not be found. Check it for typing errors.
error-connection-refused = This site can't be reached
    .description = { $host } refused to connect.
error-timed-out = This site can't be reached
    .description = { $host } took too long to respond.
error-offline = No internet connection
    .description = Check your network cables, modem, router or Wi-Fi, then try again.
error-connection-failed = This site can't be reached
    .description = The connection to { $host } failed.
error-blocked-by-policy = This site is blocked
    .description = Access to { $host } was blocked.
error-other = This page can't be loaded
    .description = Something went wrong while loading { $host }.

## Renderer failure pages

error-renderer-crashed = This page stopped working
    .description = Something went wrong while displaying this page. Reload it to try again.
error-renderer-unresponsive = This page is not responding
    .description = You can wait for it to respond or reload it.
error-reload = Reload
error-wait = Wait

## Start-up failures (native messages)
## $engine (String) - the name of the rendering engine runtime.

# $required (String) - the minimum version; $installed (String) - the installed version.
runtime-update-required = { -brand-name } needs a newer version of its web engine
    .description = { $engine } { $required } or later is required, but { $installed } is installed. Update it, then start { -brand-name } again.
runtime-missing = { -brand-name } cannot find its web engine
    .description = Install { $engine }, then start { -brand-name } again.
startup-failed = { -brand-name } could not start
    .description = Its profile data or its web engine could not be opened. Start { -brand-name } again; if this keeps happening, the diagnostics log has the details.

## Certificate error interstitial
## $host (String) - the host whose certificate is not valid.

cert-error-title = Your connection is not private
cert-error-intro = Attackers might be trying to steal your information from { $host }, for example passwords, messages or card numbers.
cert-error-expired = The security certificate of { $host } has expired.
cert-error-not-yet-valid = The security certificate of { $host } is not valid yet. The date and time on your computer may be wrong.
cert-error-untrusted-issuer = The security certificate of { $host } was not issued by a trusted authority.
cert-error-hostname-mismatch = The security certificate was issued for a different site, not { $host }.
cert-error-revoked = The security certificate of { $host } has been revoked.
cert-error-invalid = The security certificate of { $host } is not valid.
cert-error-back = Back to safety
cert-error-advanced = Advanced
cert-error-proceed = Continue to { $host } (unsafe)
cert-error-hsts = You cannot continue to { $host } because this site requires a secure connection.

## HTTPS-first warning
## $host (String) - the host that does not support HTTPS.

https-first-title = Secure connection not available
https-first-body = { $host } does not support a secure connection. Others could read or change the information you send or receive on this site.
https-first-continue = Continue to site
https-first-back = Go back

## Reputation (SmartScreen) warning page
## $host (String) - the flagged host.

reputation-warning-title = Dangerous site
reputation-warning-phishing = { $host } may try to trick you into doing something dangerous, such as installing software or revealing personal information.
reputation-warning-malware = { $host } may try to install dangerous programs on your computer.
reputation-warning-back = Back to safety
reputation-warning-proceed = Continue to { $host } (unsafe)

## External application prompt
## $origin (String) - the page that asked; $app (String) - the application to open.

external-protocol-title = Open { $app }?
external-protocol-body = { $origin } wants to open this link with { $app }.
external-protocol-open = Open { $app }
external-protocol-cancel = Cancel
# Used as $app when the operating system does not name the application.
external-protocol-default-mail = the default email application
external-protocol-unknown-app = an external application

## Permission names (shown in the permission indicator)

permission-camera = Camera
permission-microphone = Microphone
permission-geolocation = Location
permission-notifications = Notifications
permission-clipboard-read = Clipboard
permission-midi-sysex = MIDI devices
permission-window-management = Window management
permission-local-fonts = Local fonts
permission-other = Other permission

## Browser notices

notice-settings-reset = Your settings could not be read and were reset to their defaults. A backup of the previous settings was kept.
notice-history-reset = Your browsing history could not be read and was reset. A backup of the previous history was kept.
notice-tab-creation-failed = A new tab could not be opened. Try again.
notice-recovery-stopped = Web pages stopped working several times, so { -brand-name } stopped reopening them. Restart { -brand-name } to continue.
notice-restart = Restart
notice-dismiss = Dismiss
