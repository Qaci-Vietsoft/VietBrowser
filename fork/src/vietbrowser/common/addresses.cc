#include "vietbrowser/common/addresses.h"

#include <algorithm>
#include <array>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"

namespace vietbrowser::addresses {
namespace {

constexpr auto kOwnPages = std::to_array<OwnPage>({
    {"health", "vietbrowser-health"},
    {"summary", "vietbrowser-summary"},
});

constexpr std::string_view kChromeScheme = "chrome";
constexpr std::string_view kAboutScheme = "about";
constexpr std::u16string_view kShownPrefix = u"vietbrowser://";

// The position after "<scheme>:" at the start of `text`, the scheme matched
// without regard to case.
template <typename Char>
std::optional<size_t> AfterScheme(std::basic_string_view<Char> text,
                                  std::string_view scheme) {
  if (text.size() <= scheme.size() || text[scheme.size()] != ':') {
    return std::nullopt;
  }
  for (size_t i = 0; i < scheme.size(); ++i) {
    if (base::ToLowerASCII(text[i]) != scheme[i]) {
      return std::nullopt;
    }
  }
  return scheme.size() + 1;
}

// The length of the host at the start of `rest`, up to the port, path, query
// or fragment.
template <typename Char>
size_t HostLength(std::basic_string_view<Char> rest) {
  size_t length = 0;
  while (length < rest.size() && rest[length] != '/' && rest[length] != '\\' &&
         rest[length] != '?' && rest[length] != '#' && rest[length] != ':') {
    ++length;
  }
  return length;
}

std::optional<std::string_view> HostForShortName(std::string_view name) {
  for (const OwnPage& page : kOwnPages) {
    if (base::EqualsCaseInsensitiveASCII(name, page.short_name)) {
      return page.host;
    }
  }
  return std::nullopt;
}

// A chrome:// address in text, split for showing.
struct ShownParts {
  size_t host_start = 0;      // after "chrome://"
  size_t host_length = 0;     // the host as written
  std::u16string shown_host;  // the host as shown
};

std::optional<ShownParts> SplitChromeAddress(std::u16string_view text) {
  std::optional<size_t> after = AfterScheme(text, kChromeScheme);
  if (!after || !text.substr(*after).starts_with(u"//")) {
    return std::nullopt;
  }
  ShownParts parts;
  parts.host_start = *after + 2;
  std::u16string_view rest = text.substr(parts.host_start);
  parts.host_length = HostLength(rest);
  parts.shown_host = std::u16string(rest.substr(0, parts.host_length));
  const std::string host = base::UTF16ToUTF8(parts.shown_host);
  for (const OwnPage& page : kOwnPages) {
    if (base::EqualsCaseInsensitiveASCII(host, page.host)) {
      parts.shown_host = base::UTF8ToUTF16(page.short_name);
      break;
    }
  }
  return parts;
}

}  // namespace

base::span<const OwnPage> OwnPages() {
  return kOwnPages;
}

std::optional<std::string> TypedToInternal(std::string_view text) {
  const std::string_view trimmed =
      base::TrimWhitespaceASCII(text, base::TRIM_ALL);
  bool shown = true;
  std::optional<size_t> after = AfterScheme(trimmed, kShownScheme);
  if (!after) {
    shown = false;
    after = AfterScheme(trimmed, kChromeScheme);
  }
  if (!after) {
    after = AfterScheme(trimmed, kAboutScheme);
  }
  if (!after) {
    return std::nullopt;
  }
  std::string_view rest = trimmed.substr(*after);
  size_t slashes = 0;
  while (slashes < rest.size() && (rest[slashes] == '/' || rest[slashes] == '\\')) {
    ++slashes;
  }
  rest = rest.substr(slashes);
  const size_t host_length = HostLength(rest);
  const std::string_view host = rest.substr(0, host_length);
  const std::optional<std::string_view> own = HostForShortName(host);
  // chrome: and about: addresses are Chromium's to fix up, unless they use a
  // short name.
  if (!shown && !own) {
    return std::nullopt;
  }
  return base::StrCat(
      {kChromeScheme, "://", own ? *own : host, rest.substr(host_length)});
}

GURL ToInternalURL(const GURL& url) {
  if (!url.SchemeIs(kChromeScheme)) {
    return url;
  }
  const std::optional<std::string_view> own = HostForShortName(url.GetHost());
  if (!own) {
    return url;
  }
  GURL::Replacements replacements;
  replacements.SetHostStr(*own);
  return url.ReplaceComponents(replacements);
}

std::u16string ToShownText(std::u16string_view text) {
  const std::optional<ShownParts> parts = SplitChromeAddress(text);
  if (!parts) {
    return std::u16string(text);
  }
  return base::StrCat(
      {kShownPrefix, parts->shown_host,
       text.substr(parts->host_start + parts->host_length)});
}

std::u16string ToShown(const GURL& url) {
  return ToShownText(base::UTF8ToUTF16(url.possibly_invalid_spec()));
}

size_t ShownOffset(std::u16string_view text, size_t offset) {
  if (offset == std::u16string::npos) {
    return offset;
  }
  const std::optional<ShownParts> parts = SplitChromeAddress(text);
  if (!parts) {
    return offset;  // unchanged text
  }
  if (offset < parts->host_start) {
    // A position inside "chrome://" has no counterpart in "vietbrowser://":
    // letters typed as "chro" are not marked in "vietbrowser".
    return 0;
  }
  const size_t old_host_end = parts->host_start + parts->host_length;
  const size_t new_host_start = kShownPrefix.size();
  const size_t new_host_end = new_host_start + parts->shown_host.size();
  if (offset <= old_host_end) {
    return std::min(new_host_start + (offset - parts->host_start),
                    new_host_end);
  }
  return offset - old_host_end + new_host_end;
}

}  // namespace vietbrowser::addresses
