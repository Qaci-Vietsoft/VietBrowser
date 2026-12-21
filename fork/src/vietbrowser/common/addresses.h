// VietBrowser addresses for the browser's own pages (change
// rebrand-addresses-and-program-name, design D1 and D2).
//
// The pages keep their chrome:// addresses inside the browser. Users see,
// type, copy and get suggested vietbrowser:// addresses instead, and
// VietBrowser's own pages have short names there (vietbrowser://health for
// chrome://vietbrowser-health). This file is the one place that knows how the
// two forms map. It depends on //base and //url only, so that Chromium's
// url_formatter and omnibox components can call it
// (fork/patches/0045-identity-vietbrowser-addresses.patch).

#ifndef VIETBROWSER_COMMON_ADDRESSES_H_
#define VIETBROWSER_COMMON_ADDRESSES_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "url/gurl.h"

namespace vietbrowser::addresses {

// The scheme users see: vietbrowser://settings.
inline constexpr char kShownScheme[] = "vietbrowser";

// A VietBrowser page with a short name: `short_name` is what users see and
// type; `host` is its chrome:// host, whose "vietbrowser-" prefix keeps it
// clear of Chromium's hosts.
struct OwnPage {
  std::string_view short_name;
  std::string_view host;
};

// VietBrowser's own pages that have a short name.
base::span<const OwnPage> OwnPages();

// Text typed or pasted as an address, rewritten to its chrome:// form:
// "vietbrowser://settings/privacy" (any case, any number of slashes, or none)
// becomes "chrome://settings/privacy", and a short name becomes its host
// ("vietbrowser://health", "chrome://health" or "about:health" becomes
// "chrome://vietbrowser-health"). Returns nothing for any other text, which
// Chromium's own fixup then handles.
std::optional<std::string> TypedToInternal(std::string_view text);

// A chrome:// URL with a short name as its host, with the host it stands for
// (chrome://health/ becomes chrome://vietbrowser-health/). Any other URL is
// returned unchanged.
GURL ToInternalURL(const GURL& url);

// Text that shows a chrome:// address, as users see it: "chrome://settings"
// becomes "vietbrowser://settings", and "chrome://vietbrowser-health"
// becomes "vietbrowser://health". The scheme is matched without regard to
// case; everything after the host is kept. Any other text is returned
// unchanged.
std::u16string ToShownText(std::u16string_view text);

// `url` as users see it: ToShownText of its spec.
std::u16string ToShown(const GURL& url);

// Where the character at `offset` of `text` is in ToShownText(text), for
// moving highlight positions with the text. A position inside "chrome://"
// becomes 0, since "vietbrowser" has no letters of its own to mark; a
// position inside a long own host is clamped to the end of its short name.
// Offsets past the end, and std::u16string::npos, are returned unchanged when
// the text is unchanged.
size_t ShownOffset(std::u16string_view text, size_t offset);

}  // namespace vietbrowser::addresses

#endif  // VIETBROWSER_COMMON_ADDRESSES_H_
