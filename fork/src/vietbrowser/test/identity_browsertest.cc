// Browser tests of VietBrowser's application identity on Linux.
//
// The end-to-end form of #installed-beside-google-chrome (a stock Chromium and
// VietBrowser started one after the other in the same home folder) is
// fork/scripts/identity_check.py; these tests check the identifiers it relies
// on from inside the browser.

#include <memory>
#include <string>

#include "base/command_line.h"
#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/scoped_environment_variable_override.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"
#include "chrome/browser/shell_integration_linux.h"
#include "chrome/common/channel_info.h"
#include "chrome/common/chrome_paths_internal.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/base/l10n/l10n_util.h"

namespace vietbrowser {
namespace {

using IdentityTest = InProcessBrowserTest;

// covers: browser-identity/product-name-in-the-user-interface#about-page
// The product name and the window-title format use the VietBrowser name.
IN_PROC_BROWSER_TEST_F(IdentityTest, ProductNameIsVietBrowser) {
  EXPECT_EQ(l10n_util::GetStringUTF16(IDS_PRODUCT_NAME), u"VietBrowser");
  EXPECT_EQ(l10n_util::GetStringFUTF16(IDS_BROWSER_WINDOW_TITLE_FORMAT, u"Page"),
            u"Page - VietBrowser");
}

#if BUILDFLAG(IS_LINUX)
// covers: browser-identity/separate-application-identity#installed-beside-google-chrome
// VietBrowser's default user-data folder, desktop file (which gives the
// taskbar entry and the default-browser registration) and icon name are its
// own, not Chromium's ("chromium", "chromium-browser") or Google Chrome's.
IN_PROC_BROWSER_TEST_F(IdentityTest, LinuxIdentifiersAreVietBrowsers) {
  base::ScopedEnvironmentVariableOverride no_chrome_config_home(
      "CHROME_CONFIG_HOME");
  base::ScopedEnvironmentVariableOverride no_chrome_desktop("CHROME_DESKTOP");
  base::ScopedEnvironmentVariableOverride config_home("XDG_CONFIG_HOME",
                                                      "/tmp/vb-identity-test");

  base::FilePath user_data;
  ASSERT_TRUE(chrome::GetDefaultUserDataDirectory(&user_data));
  EXPECT_EQ(user_data.value(), "/tmp/vb-identity-test/vietbrowser-dev");

  std::unique_ptr<base::Environment> env = base::Environment::Create();
  EXPECT_EQ(chrome::GetDesktopName(env.get()), "vietbrowser-dev.desktop");
  EXPECT_EQ(shell_integration_linux::GetIconName(), "vietbrowser-dev");
  // The window class as a normal start (no --user-data-dir switch) sets it.
  EXPECT_EQ(shell_integration_linux::internal::GetProgramClassName(
                base::CommandLine(base::CommandLine::NO_PROGRAM),
                chrome::GetDesktopName(env.get())),
            "vietbrowser-dev");
}
#endif  // BUILDFLAG(IS_LINUX)

}  // namespace
}  // namespace vietbrowser
