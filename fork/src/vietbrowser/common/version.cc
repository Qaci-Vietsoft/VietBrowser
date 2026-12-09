#include "vietbrowser/common/version.h"

#include "vietbrowser/common/buildflags.h"

namespace vietbrowser {

std::string_view GetVersionNumber() {
  return BUILDFLAG(VIETBROWSER_VERSION);
}

bool IsReleaseBuild() {
  return BUILDFLAG(VIETBROWSER_RELEASE_BUILD);
}

}  // namespace vietbrowser
