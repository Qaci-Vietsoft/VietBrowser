#include "vietbrowser/common/security_services.h"

#include <string_view>

#include "base/command_line.h"
#include "base/strings/string_util.h"
#include "vietbrowser/common/buildflags.h"

namespace vietbrowser {

namespace {

// `url` without trailing slashes, or empty when it is not an http or https
// URL.
std::string Normalize(std::string_view url) {
  if (!base::StartsWith(url, "https://") && !base::StartsWith(url, "http://")) {
    return std::string();
  }
  // A host must follow the scheme: "http://" and "https:///" are not
  // addresses. Checked before the slashes are removed, which would also
  // remove the scheme's own.
  const size_t host = url.find("://") + 3;
  if (url.size() <= host || url[host] == '/') {
    return std::string();
  }
  while (base::EndsWith(url, "/")) {
    url.remove_suffix(1);
  }
  return std::string(url);
}

// The build setting, or in a development build the switch when it is given.
std::string Configured(const char* build_setting, const char* switch_name) {
#if !BUILDFLAG(VIETBROWSER_RELEASE_BUILD)
  if (base::CommandLine::InitializedForCurrentProcess()) {
    const base::CommandLine& command_line =
        *base::CommandLine::ForCurrentProcess();
    if (command_line.HasSwitch(switch_name)) {
      return Normalize(command_line.GetSwitchValueASCII(switch_name));
    }
  }
#endif
  return Normalize(build_setting);
}

}  // namespace

BASE_FEATURE(kVietBrowserGoogleSafeBrowsingPings,
             base::FEATURE_DISABLED_BY_DEFAULT);

std::string SafeBrowsingUrlPrefix() {
  return Configured(BUILDFLAG(VIETBROWSER_SAFE_BROWSING_URL),
                    switches::kSafeBrowsingUrl);
}

std::string BreachCheckUrl() {
  return Configured(BUILDFLAG(VIETBROWSER_BREACH_CHECK_URL),
                    switches::kBreachCheckUrl);
}

}  // namespace vietbrowser
