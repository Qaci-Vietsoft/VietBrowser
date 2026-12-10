#include "vietbrowser/browser/services/google_services.h"

#include "base/values.h"
#include "chrome/browser/navigation_predictor/search_engine_preconnector.h"
#include "components/omnibox/browser/aim_eligibility_service_features.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/safe_browsing/core/common/safe_browsing_prefs.h"
#include "components/search/ntp_features.h"
#include "components/signin/public/base/signin_pref_names.h"
#include "components/translate/core/browser/translate_pref_names.h"
#include "components/variations/feature_overrides.h"
#include "google_apis/google_api_keys.h"
#include "vietbrowser/browser/appearance/appearance_defaults.h"
#include "vietbrowser/browser/frame/frame_defaults.h"
#include "vietbrowser/browser/l10n/content_languages.h"
#include "vietbrowser/browser/services/security_features.h"
#include "vietbrowser/common/security_services.h"

namespace vietbrowser {

namespace {
bool g_available_for_testing = false;
}  // namespace

BASE_FEATURE(kVietBrowserNtpDoodle, base::FEATURE_DISABLED_BY_DEFAULT);
BASE_FEATURE(kVietBrowserZeroSuggestPrefetch,
             base::FEATURE_DISABLED_BY_DEFAULT);

bool IsPhishingProtectionAvailable() {
  return g_available_for_testing || !SafeBrowsingUrlPrefix().empty() ||
         google_apis::HasAPIKeyConfigured();
}

bool IsTranslationAvailable() {
  return g_available_for_testing || google_apis::HasAPIKeyConfigured();
}

bool IsSyncAvailable() {
  return g_available_for_testing || google_apis::HasOAuthClientConfigured();
}

bool IsPasswordLeakDetectionAvailable() {
  return !BreachCheckUrl().empty() || google_apis::HasAPIKeyConfigured();
}

ScopedGoogleServicesAvailableForTesting::
    ScopedGoogleServicesAvailableForTesting()
    : previous_(g_available_for_testing) {
  g_available_for_testing = true;
}

ScopedGoogleServicesAvailableForTesting::
    ~ScopedGoogleServicesAvailableForTesting() {
  g_available_for_testing = previous_;
}

void OverrideProfilePrefDefaults(user_prefs::PrefRegistrySyncable* registry) {
  registry->SetDefaultPrefValue(prefs::kSigninAllowedOnNextStartup,
                                base::Value(false));
  registry->SetDefaultPrefValue(prefs::kSafeBrowsingEnabled,
                                base::Value(!SafeBrowsingUrlPrefix().empty()));
  registry->SetDefaultPrefValue(
      prefs::kSafeBrowsingExtendedReportingOptInAllowed, base::Value(false));
  registry->SetDefaultPrefValue(translate::prefs::kOfferTranslateEnabled,
                                base::Value(false));
  // Not a Google service, but set through the same hook: the default
  // content-language list follows the interface language (task 4.4).
  SetDefaultAcceptLanguages(registry);
  // Not a Google service either: VietBrowser's default browser colour
  // (add-vietsoft-visual-identity, design D4).
  OverrideAppearancePrefDefaults(registry);
  // Nor this: the toolbar's default buttons (add-vietbrowser-frame, design
  // D5).
  OverrideFramePrefDefaults(registry);
}

void OverrideFeatureDefaults(variations::FeatureOverrides& overrides) {
  // First, so that the reviewed list wins over any override below.
  ApplySecurityFeatureList(overrides);
  overrides.DisableFeature(ntp_features::kNtpOneGoogleBar);
  overrides.DisableFeature(omnibox::kAimEnabled);
  overrides.DisableFeature(features::kPreconnectToSearch);
}

}  // namespace vietbrowser
