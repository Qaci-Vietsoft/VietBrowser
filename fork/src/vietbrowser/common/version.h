// VietBrowser's own version and build type (browser-identity/version-information).

#ifndef VIETBROWSER_COMMON_VERSION_H_
#define VIETBROWSER_COMMON_VERSION_H_

#include <string_view>

namespace vietbrowser {

// VietBrowser's version from fork/src/vietbrowser/VERSION, e.g. "0.1.0".
std::string_view GetVersionNumber();

// True for builds published as releases, false for development builds.
bool IsReleaseBuild();

}  // namespace vietbrowser

#endif  // VIETBROWSER_COMMON_VERSION_H_
