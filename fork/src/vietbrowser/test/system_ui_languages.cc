#include "vietbrowser/test/system_ui_languages.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/strings/string_split.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>

#include <algorithm>

#include "base/i18n/language_tag.h"
#include "base/i18n/win/preferred_languages.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#endif

namespace vietbrowser {

#if BUILDFLAG(IS_WIN)

namespace {

// Whether Windows lists `requested` ("vi", "vi-VN") among `listed`: the same
// tag, or one of the two is the other with a region added.
bool IsListed(std::string_view requested,
              const std::vector<base::i18n::LanguageTag>& listed) {
  return std::ranges::any_of(
      listed, [requested](const base::i18n::LanguageTag& tag) {
        const std::string_view listed_tag = tag.tag_string();
        return base::EqualsCaseInsensitiveASCII(listed_tag, requested) ||
               base::StartsWith(listed_tag, std::string(requested) + "-",
                                base::CompareCase::INSENSITIVE_ASCII) ||
               base::StartsWith(requested, std::string(listed_tag) + "-",
                                base::CompareCase::INSENSITIVE_ASCII);
      });
}

}  // namespace

ScopedSystemUiLanguages::ScopedSystemUiLanguages(std::string_view languages) {
  // Windows takes the names with hyphens, each ended by a terminator, the
  // list ended by an empty name.
  std::vector<std::string> names;
  std::wstring buffer;
  for (std::string_view language : base::SplitStringPiece(
           languages, ":", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    std::string name(language);
    std::ranges::replace(name, '_', '-');
    buffer += base::ASCIIToWide(name);
    buffer.push_back(L'\0');
    names.push_back(std::move(name));
  }
  buffer.push_back(L'\0');
  CHECK(!names.empty()) << "no language in \"" << languages << "\"";

  ULONG count = 0;
  PCHECK(::SetThreadPreferredUILanguages(MUI_LANGUAGE_NAME, buffer.c_str(),
                                         &count))
      << "SetThreadPreferredUILanguages(" << languages << ")";

  const std::vector<base::i18n::LanguageTag> listed =
      base::i18n::GetThreadPreferredUILanguageList();
  for (const std::string& name : names) {
    CHECK(IsListed(name, listed))
        << "Windows does not list " << name
        << " among the preferred UI languages: install its language pack "
           "(tools/windows-vm/guest/install-vietnamese.ps1 for Vietnamese)";
  }
}

ScopedSystemUiLanguages::~ScopedSystemUiLanguages() {
  // An empty list clears the thread's languages.
  ::SetThreadPreferredUILanguages(MUI_LANGUAGE_NAME, nullptr, nullptr);
}

#else  // BUILDFLAG(IS_WIN)

ScopedSystemUiLanguages::ScopedSystemUiLanguages(std::string_view languages)
    : environment_(base::Environment::Create()) {
  CHECK(!base::SplitStringPiece(languages, ":", base::TRIM_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY)
             .empty())
      << "no language in \"" << languages << "\"";
  environment_->SetVar("LANGUAGE", std::string(languages));
}

ScopedSystemUiLanguages::~ScopedSystemUiLanguages() {
  environment_->UnSetVar("LANGUAGE");
}

#endif  // BUILDFLAG(IS_WIN)

}  // namespace vietbrowser
