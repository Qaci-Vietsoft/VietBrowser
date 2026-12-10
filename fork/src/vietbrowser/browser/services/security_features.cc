#include "vietbrowser/browser/services/security_features.h"

#include <string>
#include <utility>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/metrics/field_trial.h"
#include "base/values.h"
#include "base/version_info/version_info.h"
#include "components/variations/feature_overrides.h"
#include "vietbrowser/browser/services/buildflags.h"

namespace vietbrowser {

namespace {

bool EnabledByDefault(const base::Feature& feature) {
  return feature.default_state == base::FEATURE_ENABLED_BY_DEFAULT;
}

const char* PlatformName() {
#if BUILDFLAG(IS_WIN)
  return "windows";
#elif BUILDFLAG(IS_MAC)
  return "mac";
#elif BUILDFLAG(IS_LINUX)
  return "linux";
#else
  return "other";
#endif
}

}  // namespace

void ApplySecurityFeatureList(variations::FeatureOverrides& overrides) {
  const std::vector<ListedSecurityFeature> features = ListedSecurityFeatures();
#if BUILDFLAG(VIETBROWSER_CONTRADICTING_FEATURE_OVERRIDE_FOR_TESTING)
  // Test builds only (spec security-feature-parity, "Feature marked on but
  // off in the build"): turn off the first feature the list marks as on.
  // This override comes first, so it wins, and release verification must
  // fail and name the feature.
  for (const ListedSecurityFeature& listed : features) {
    if (listed.setting == SecurityFeatureSetting::kOn) {
      LOG(WARNING) << "Test build: turning off " << listed.feature->name
                   << ", which the security feature list marks as on";
      overrides.DisableFeature(*listed.feature);
      break;
    }
  }
#endif
  for (const ListedSecurityFeature& listed : features) {
    if (!listed.setting) {
      continue;
    }
    const bool on = *listed.setting == SecurityFeatureSetting::kOn;
    if (on == EnabledByDefault(*listed.feature)) {
      continue;
    }
    if (on) {
      overrides.EnableFeature(*listed.feature);
    } else {
      overrides.DisableFeature(*listed.feature);
    }
  }
}

std::optional<int> MaybeDumpSecurityFeatures() {
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  if (!command_line.HasSwitch(kDumpSecurityFeaturesSwitch)) {
    return std::nullopt;
  }
  const base::FilePath path =
      command_line.GetSwitchValuePath(kDumpSecurityFeaturesSwitch);
  if (path.empty()) {
    LOG(ERROR) << "--" << kDumpSecurityFeaturesSwitch << " needs a file name";
    return 1;
  }

  base::FeatureList* feature_list = base::FeatureList::GetInstance();
  base::ListValue features;
  for (const ListedSecurityFeature& listed : ListedSecurityFeatures()) {
    base::DictValue feature;
    feature.Set("name", listed.feature->name);
    feature.Set("enabled", base::FeatureList::IsEnabled(*listed.feature));
    feature.Set("default_enabled", EnabledByDefault(*listed.feature));
    feature.Set("from_command_line",
                feature_list && feature_list->IsFeatureOverriddenFromCommandLine(
                                    listed.feature->name));
    if (base::FieldTrial* trial =
            base::FeatureList::GetFieldTrial(*listed.feature)) {
      feature.Set("field_trial", trial->trial_name());
    }
    features.Append(std::move(feature));
  }
  base::ListValue not_in_this_build;
  for (std::string_view name : ListedSecurityFeaturesNotInThisBuild()) {
    not_in_this_build.Append(name);
  }

  base::DictValue dump;
  dump.Set("platform", PlatformName());
  dump.Set("chromium_version", version_info::GetVersionNumber());
  dump.Set("features", std::move(features));
  dump.Set("not_in_this_build", std::move(not_in_this_build));
  std::string json;
  if (!base::JSONWriter::WriteWithOptions(
          dump, base::JSONWriter::OPTIONS_PRETTY_PRINT, &json) ||
      !base::WriteFile(path, json)) {
    LOG(ERROR) << "Could not write " << path;
    return 1;
  }
  return 0;
}

}  // namespace vietbrowser
