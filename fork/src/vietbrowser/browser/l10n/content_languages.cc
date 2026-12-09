#include "vietbrowser/browser/l10n/content_languages.h"

#include "base/i18n/rtl.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "components/language/core/browser/pref_names.h"
#include "components/pref_registry/pref_registry_syncable.h"

namespace vietbrowser {

std::string DefaultAcceptLanguages(std::string_view interface_locale) {
  const bool vietnamese =
      interface_locale == "vi" ||
      base::StartsWith(interface_locale, "vi-", base::CompareCase::SENSITIVE) ||
      base::StartsWith(interface_locale, "vi_", base::CompareCase::SENSITIVE);
  return vietnamese ? "vi-VN,vi,en-US,en" : "en-US,en,vi-VN,vi";
}

void SetDefaultAcceptLanguages(user_prefs::PrefRegistrySyncable* registry) {
  // Chromium sets ICU's default locale to the interface language at start-up
  // (l10n_util::GetApplicationLocale), before any profile is created.
  registry->SetDefaultPrefValue(
      language::prefs::kAcceptLanguages,
      base::Value(DefaultAcceptLanguages(base::i18n::GetConfiguredLocale())));
}

}  // namespace vietbrowser
