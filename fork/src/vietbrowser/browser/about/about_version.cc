#include "vietbrowser/browser/about/about_version.h"

#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"
#include "components/version_info/version_info.h"
#include "ui/base/l10n/l10n_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/common/version.h"

namespace vietbrowser {

namespace {

int BuildTypeMessageId() {
  if (IsReleaseBuild()) {
    return IDS_VIETBROWSER_BUILD_TYPE_RELEASE;
  }
#if BUILDFLAG(IS_LINUX)
  // Linux builds are development builds only and say they are not for
  // general use (platform-support/linux-development-builds).
  return IDS_VIETBROWSER_BUILD_TYPE_LINUX_DEVELOPMENT;
#else
  return IDS_VIETBROWSER_BUILD_TYPE_DEVELOPMENT;
#endif
}

}  // namespace

std::u16string GetAboutPageVersionText(const std::u16string& processor_variation) {
  return l10n_util::GetStringFUTF16(
      IDS_VIETBROWSER_ABOUT_PAGE_VERSION,
      base::UTF8ToUTF16(GetVersionNumber()),
      l10n_util::GetStringUTF16(BuildTypeMessageId()),
      base::UTF8ToUTF16(version_info::GetVersionNumber()),
      processor_variation);
}

}  // namespace vietbrowser
