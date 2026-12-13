#ifndef VIETBROWSER_TEST_SYSTEM_UI_LANGUAGES_H_
#define VIETBROWSER_TEST_SYSTEM_UI_LANGUAGES_H_

#include <memory>
#include <string_view>

#include "build/build_config.h"

#if !BUILDFLAG(IS_WIN)
#include "base/environment.h"
#endif

namespace vietbrowser {

// The operating system's preferred interface languages, as a browser that a
// test starts reads them. With no interface language chosen in settings,
// Chromium picks the first of these that has a locale pack (en-US
// otherwise).
//
// `languages` is a colon-separated list in the form of the LANGUAGE
// environment variable: "vi", "vi_VN", "fr:vi:en".
//
// - Linux: sets LANGUAGE, which Chromium reads first of the locale
//   variables.
// - Windows: sets the thread's preferred UI languages. Chromium reads the
//   thread's list, merged with the user's and the system's, when the browser
//   starts (l10n_util::OverrideLocaleWithUILanguageList); the browser of an
//   in-process browser test starts on the test's thread. Windows lists a
//   language there only when its language pack is installed: the test
//   machine has the Vietnamese one (tools/windows-vm/guest/
//   install-vietnamese.ps1), and the constructor fails a test that asks for
//   a language Windows leaves out.
//
// Create it in the test fixture's constructor, before the browser starts.
// The destructor clears what it set.
class ScopedSystemUiLanguages {
 public:
  explicit ScopedSystemUiLanguages(std::string_view languages);
  ScopedSystemUiLanguages(const ScopedSystemUiLanguages&) = delete;
  ScopedSystemUiLanguages& operator=(const ScopedSystemUiLanguages&) = delete;
  ~ScopedSystemUiLanguages();

 private:
#if !BUILDFLAG(IS_WIN)
  std::unique_ptr<base::Environment> environment_;
#endif
};

}  // namespace vietbrowser

#endif  // VIETBROWSER_TEST_SYSTEM_UI_LANGUAGES_H_
