// Where VietBrowser finds its security services (add-scam-and-login-protection,
// design D1, D2 and D4).
//
// Both services run on VietBrowser's own security server; nothing that
// identifies the user, the page or the password goes to a third party:
//   - Safe Browsing lists: Chromium's v4 client fetches list updates and, only
//     when part of an address matches the on-device lists, full hashes for
//     4-byte prefixes (spec phishing-protection).
//   - Password breach check: the first 5 hexadecimal characters of a
//     password's SHA-1 hash, with padded answers (spec password-breach-check).
//
// Depends on //base only, so that Chromium components can use it.

#ifndef VIETBROWSER_COMMON_SECURITY_SERVICES_H_
#define VIETBROWSER_COMMON_SECURITY_SERVICES_H_

#include <string>
#include <string_view>

#include "base/feature_list.h"

namespace vietbrowser {

namespace switches {

// Development builds only: replace the build settings
// vietbrowser_safe_browsing_url and vietbrowser_breach_check_url, so that
// tests and the scorecard can use local test servers. Release builds ignore
// both switches.
inline constexpr char kSafeBrowsingUrl[] = "vietbrowser-safe-browsing-url";
inline constexpr char kBreachCheckUrl[] = "vietbrowser-breach-check-url";

}  // namespace switches

// The Safe Browsing v4 API prefix of the list server, without a trailing
// slash, e.g. "https://security.example.vn/v4". Empty when no
// phishing-protection provider is configured. Only http and https URLs are
// accepted; anything else counts as not configured.
std::string SafeBrowsingUrlPrefix();

// The breach-check base URL, without a trailing slash: the browser asks
// "<url>/range/<5 hexadecimal characters>". Empty when no breach-check
// provider is configured.
std::string BreachCheckUrl();

// A page on the security server that warning pages link to (design D2):
// "help/safe-browsing" for "Learn more", "report" for "Let us know" about a
// mistake. `path` has no leading slash. The server is the one of
// SafeBrowsingUrlPrefix(), with its scheme, host and port, e.g.
// "https://security.example.vn/report". Empty when no phishing-protection
// provider is configured. Checked by
// fork/patches/0020-services-warning-links-to-vietbrowser.patch.
std::string SecurityServerPageUrl(std::string_view path);

// Safe Browsing's pings and reports to Google: download pings, client-side
// phishing reports and password-reuse reports. Off: each would send an
// address, a file's details or a page's features to Google, and VietBrowser's
// lists come from its own server (design D2). Tests turn it on as a positive
// control, to show that the request they check for would otherwise be sent.
// Checked by
// fork/patches/0018-services-safe-browsing-from-vietbrowser-server.patch.
BASE_DECLARE_FEATURE(kVietBrowserGoogleSafeBrowsingPings);

}  // namespace vietbrowser

#endif  // VIETBROWSER_COMMON_SECURITY_SERVICES_H_
