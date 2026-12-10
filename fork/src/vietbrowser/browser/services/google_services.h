#ifndef VIETBROWSER_BROWSER_SERVICES_GOOGLE_SERVICES_H_
#define VIETBROWSER_BROWSER_SERVICES_GOOGLE_SERVICES_H_

#include "base/feature_list.h"

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace variations {
class FeatureOverrides;
}

namespace vietbrowser {

// The Google services boundary (design D4). VietBrowser builds have no Google
// API keys or OAuth client IDs, and without them Chromium already keeps these
// off: browser sign-in and sync, translation, real-time Safe Browsing lookups,
// the Google spelling service, usage statistics and crash upload. The
// defaults below turn off what would still reach Google.

// Default values of profile preferences, set after every service has
// registered its preferences (Chromium's RegisterProfilePrefs). A value the
// user sets still wins.
//   - Browser sign-in off. Chromium already refuses it without an OAuth
//     client; this keeps it off even then (and in Chromium's test suites,
//     which ignore the missing client). Chromium derives "sign-in allowed"
//     from this preference at every startup.
//   - Safe Browsing (Standard protection) on only when the build has a
//     phishing-protection provider, VietBrowser's list server
//     (add-scam-and-login-protection, design D2). Without one it is off, so
//     the browser does not try to download Google's lists, which it cannot
//     use without a key.
//   - Extended reporting cannot be offered: the checkbox on warning pages
//     would send reports about pages to Google.
//   - Offering translation off; translation needs a key.
void OverrideProfilePrefDefaults(user_prefs::PrefRegistrySyncable* registry);

// Default states of features, set with Chromium's own feature overrides
// (ChromeBrowserFieldTrials::RegisterFeatureOverrides). --enable-features on
// the command line still wins. These run before features can be read, so they
// cannot depend on whether the build has an API key (reading the key reads a
// feature): Autofill's form queries are turned off without a key by patch
// 0016 instead.
//   - The new-tab page's Google bar (OneGoogleBar) off: it is fetched from
//     www.google.com.
//   - Google's AI Mode entry points in the address bar and the new-tab page
//     off: their eligibility check asks www.google.com at start-up (patch
//     0013 makes the check depend on this switch). Google's AI Mode website
//     still works as any website.
//   - Preconnecting to the default search engine off: it opens connections to
//     the search engine while the browser is idle.
//   - Safe Browsing's hash-prefix real-time lookups off: Chromium enables
//     them by default, and sends them through a Google relay with keys from
//     www.gstatic.com. VietBrowser checks addresses against on-device lists
//     only (design D2).
//   - Safe Browsing's v5 on-device lists off (also Chromium's default): the
//     list server speaks v4. Disabled explicitly, so that a Chromium update
//     that changes the default is caught.
void OverrideFeatureDefaults(variations::FeatureOverrides& overrides);

// The new-tab page's doodle, fetched from www.google.com when Google is the
// default search engine. Off; the plain Google logo, which is part of the
// browser, still shows. Checked by NewTabPageHandler::GetDoodle (patch 0010).
BASE_DECLARE_FEATURE(kVietBrowserNtpDoodle);

// Fetching address bar suggestions in the background when a new-tab page
// opens (zero-suggest prefetch), from the default search engine. Off:
// suggestions are fetched when the user focuses the address bar or types.
// Checked by OmniboxController::StartZeroSuggestPrefetch (patch 0015).
BASE_DECLARE_FEATURE(kVietBrowserZeroSuggestPrefetch);

// Whether a service a feature depends on is configured in this build. When it
// is not, settings and the browser show the feature as unavailable, with a
// short reason, never as on (background-connections spec, "Unavailable
// services shown as unavailable"; task 3.2).
//   - Phishing protection: a list server configured
//     (vietbrowser_safe_browsing_url, vietbrowser/common/security_services.h),
//     or, as in Chromium, a Google API key.
//   - Translation: Google's translate service needs an API key.
//   - Sync: browser sign-in needs an OAuth client.
bool IsPhishingProtectionAvailable();
bool IsTranslationAvailable();
bool IsSyncAvailable();

// Whether password breach warnings can work: VietBrowser's breach check needs
// a configured server (vietbrowser_breach_check_url). Without one, Chromium's
// leak check of a signed-out user authenticates with the API key, and patch
// 0012 makes it send nothing without a key. Unlike the three functions above,
// this ignores
// ScopedGoogleServicesAvailableForTesting, so settings always agree with the
// service; tests configure a test API key instead.
bool IsPasswordLeakDetectionAvailable();

// For tests of Chromium code that assumes these services exist: while an
// instance lives, the three functions above return true. Not for production.
class ScopedGoogleServicesAvailableForTesting {
 public:
  ScopedGoogleServicesAvailableForTesting();
  ScopedGoogleServicesAvailableForTesting(
      const ScopedGoogleServicesAvailableForTesting&) = delete;
  ScopedGoogleServicesAvailableForTesting& operator=(
      const ScopedGoogleServicesAvailableForTesting&) = delete;
  ~ScopedGoogleServicesAvailableForTesting();

 private:
  const bool previous_;
};

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_SERVICES_GOOGLE_SERVICES_H_
