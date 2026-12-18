#include "vietbrowser/browser/ai_agent/page_content.h"

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"

namespace vietbrowser::ai_agent {

namespace {

constexpr std::string_view kTag = "page-content";

// Escapes "<page-content" and "</page-content", in any letter case.
std::string EscapeTags(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  size_t i = 0;
  while (i < text.size()) {
    if (text[i] == '<') {
      size_t name = i + 1;
      if (name < text.size() && text[name] == '/') {
        ++name;
      }
      if (text.size() - name >= kTag.size() &&
          base::EqualsCaseInsensitiveASCII(text.substr(name, kTag.size()),
                                           kTag)) {
        out += "&lt;";
        ++i;
        continue;
      }
    }
    out += text[i];
    ++i;
  }
  return out;
}

std::string EscapeAttribute(std::string_view value) {
  std::string out;
  for (char c : value) {
    switch (c) {
      case '"':
        out += "&quot;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '&':
        out += "&amp;";
        break;
      default:
        out += c;
    }
  }
  return out;
}

}  // namespace

std::string WrapPageContent(std::string_view site, std::string_view text) {
  return base::StrCat({"<page-content site=\"", EscapeAttribute(site), "\">\n",
                       EscapeTags(text), "\n</page-content>"});
}

}  // namespace vietbrowser::ai_agent
