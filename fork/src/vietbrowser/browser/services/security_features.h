#ifndef VIETBROWSER_BROWSER_SERVICES_SECURITY_FEATURES_H_
#define VIETBROWSER_BROWSER_SERVICES_SECURITY_FEATURES_H_

#include <optional>
#include <string_view>
#include <vector>

#include "base/feature_list.h"
#include "base/memory/raw_ref.h"
#include "build/build_config.h"

namespace variations {
class FeatureOverrides;
}

namespace vietbrowser {

// The reviewed list of security features (fork/security-features.json,
// add-scam-and-login-protection design D6, spec security-feature-parity).
// security_feature_list.cc compiles it in; fork/scripts/security_features.py
// generates that file from the list, so a hand-written override cannot
// disagree with it.

enum class SecurityFeatureSetting {
  kOn,
  kOff,
};

// A setting that differs by platform: the list gives one for Windows and
// macOS, VietBrowser's release platforms, and one for Linux, its development
// platform. Other platforms keep Chromium's default.
constexpr std::optional<SecurityFeatureSetting> PlatformSetting(
    SecurityFeatureSetting on_windows,
    SecurityFeatureSetting on_mac,
    SecurityFeatureSetting on_linux) {
#if BUILDFLAG(IS_WIN)
  return on_windows;
#elif BUILDFLAG(IS_MAC)
  return on_mac;
#elif BUILDFLAG(IS_LINUX)
  return on_linux;
#else
  return std::nullopt;
#endif
}

struct ListedSecurityFeature {
  ListedSecurityFeature(const base::Feature& feature,
                        std::optional<SecurityFeatureSetting> setting)
      : feature(feature), setting(setting) {}

  raw_ref<const base::Feature> feature;
  // No value: Chromium's default (a platform the list does not cover).
  std::optional<SecurityFeatureSetting> setting;
};

// Every listed feature that this build has, with its setting. Generated.
std::vector<ListedSecurityFeature> ListedSecurityFeatures();

// The names of listed features that this build does not have, such as
// Windows-only features on Linux. Generated.
std::vector<std::string_view> ListedSecurityFeaturesNotInThisBuild();

// Applies the list: overrides each listed feature whose setting differs from
// its compiled-in default, so that the build matches the list without a
// command-line switch or a field-trial configuration. Called first by
// OverrideFeatureDefaults, so the list wins over any later override (the
// first override of a feature wins).
void ApplySecurityFeatureList(variations::FeatureOverrides& overrides);

// --vietbrowser-dump-security-features=<file>: writes, as JSON, the state of
// every listed feature in this build and the names of listed features it
// does not have, then the browser exits (status 0, or 1 if the file cannot be
// written). Release verification starts the built browser with it and
// compares the states with the list (fork/scripts/verify.py features).
inline constexpr char kDumpSecurityFeaturesSwitch[] =
    "vietbrowser-dump-security-features";

// Called by ChromeMainDelegate::PostEarlyInitialization once the feature list
// exists (patch 0021). Returns the browser's exit status when the switch is
// given, and nothing otherwise.
std::optional<int> MaybeDumpSecurityFeatures();

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_SERVICES_SECURITY_FEATURES_H_
