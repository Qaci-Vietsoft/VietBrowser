// Where the browser finds the model gateway (add-ai-page-summary, design
// D10). See config.h.

#include "vietbrowser/browser/ai_summary/config.h"

#include <string>
#include <string_view>

#include "base/command_line.h"
#include "base/strings/string_util.h"
#include "vietbrowser/common/buildflags.h"

namespace vietbrowser::ai_summary {

GURL GatewayUrlFrom(std::string_view url, bool release_build) {
  const GURL gurl(url);
  if (!gurl.is_valid() || !gurl.SchemeIsHTTPOrHTTPS() || !gurl.has_host() ||
      (release_build && !gurl.SchemeIs(url::kHttpsScheme)) ||
      gurl.has_username() || gurl.has_password()) {
    return GURL();
  }
  GURL::Replacements replacements;
  replacements.ClearQuery();
  replacements.ClearRef();
  // A path that ends with one slash, for GatewayEndpoint()'s Resolve().
  std::string path(gurl.path());
  while (base::EndsWith(path, "/")) {
    path.pop_back();
  }
  path.push_back('/');
  replacements.SetPathStr(path);
  return gurl.ReplaceComponents(replacements);
}

GURL GatewayUrl() {
  constexpr bool kReleaseBuild = BUILDFLAG(VIETBROWSER_RELEASE_BUILD);
  if constexpr (!kReleaseBuild) {
    if (base::CommandLine::InitializedForCurrentProcess()) {
      const base::CommandLine& command_line =
          *base::CommandLine::ForCurrentProcess();
      if (command_line.HasSwitch(switches::kAiGatewayUrl)) {
        return GatewayUrlFrom(
            command_line.GetSwitchValueASCII(switches::kAiGatewayUrl),
            kReleaseBuild);
      }
    }
  }
  return GatewayUrlFrom(BUILDFLAG(VIETBROWSER_AI_GATEWAY_URL), kReleaseBuild);
}

GURL GatewayEndpoint(const GURL& gateway, std::string_view path) {
  if (!gateway.is_valid()) {
    return GURL();
  }
  return gateway.Resolve(path);
}

}  // namespace vietbrowser::ai_summary
