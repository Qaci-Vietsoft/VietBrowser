// VietBrowser's default content-language list (task 4.4, spec
// localization/content-language-preference).

#ifndef VIETBROWSER_BROWSER_L10N_CONTENT_LANGUAGES_H_
#define VIETBROWSER_BROWSER_L10N_CONTENT_LANGUAGES_H_

#include <string>
#include <string_view>

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace vietbrowser {

// The content languages asked for until the user changes them: the interface
// language first, the other supported language second. Chromium's own
// defaults come from each locale's catalog: "vi-VN,vi,fr-FR,fr,en-US,en" for
// Vietnamese (French before English) and "en-US,en" for English (no
// Vietnamese).
std::string DefaultAcceptLanguages(std::string_view interface_locale);

// Sets the default of the accept-languages preference from the interface
// language the browser started with. Called after every service has
// registered its profile preferences.
void SetDefaultAcceptLanguages(user_prefs::PrefRegistrySyncable* registry);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_L10N_CONTENT_LANGUAGES_H_
