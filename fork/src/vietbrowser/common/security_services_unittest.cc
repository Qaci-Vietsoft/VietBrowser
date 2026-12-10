// The security server's configuration (add-scam-and-login-protection, task
// 4.1, design D2): what IsPhishingProtectionAvailable() and
// IsPasswordLeakDetectionAvailable() read. With no address, the services are
// not configured, and the browser shows them as unavailable; with one, they
// are configured. The availability functions themselves are checked in both
// states by the browser tests (security_server_browsertest.cc).

#include "vietbrowser/common/security_services.h"

#include "base/command_line.h"
#include "base/test/scoped_command_line.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "vietbrowser/common/buildflags.h"

namespace vietbrowser {
namespace {

// This development build has no address in its build settings
// (vietbrowser_safe_browsing_url and vietbrowser_breach_check_url are empty).
TEST(SecurityServicesTest, NotConfiguredWithoutAnAddress) {
  base::test::ScopedCommandLine command_line;
  EXPECT_EQ(SafeBrowsingUrlPrefix(), "");
  EXPECT_EQ(BreachCheckUrl(), "");
}

#if !BUILDFLAG(VIETBROWSER_RELEASE_BUILD)
TEST(SecurityServicesTest, ConfiguredByTheDevelopmentSwitches) {
  base::test::ScopedCommandLine command_line;
  command_line.GetProcessCommandLine()->AppendSwitchASCII(
      switches::kSafeBrowsingUrl, "https://security.example/v4/");
  command_line.GetProcessCommandLine()->AppendSwitchASCII(
      switches::kBreachCheckUrl, "http://127.0.0.1:8080/breach");
  EXPECT_EQ(SafeBrowsingUrlPrefix(), "https://security.example/v4");
  EXPECT_EQ(BreachCheckUrl(), "http://127.0.0.1:8080/breach");
}

TEST(SecurityServicesTest, PagesOnTheSecurityServer) {
  {
    base::test::ScopedCommandLine command_line;
    EXPECT_EQ(SecurityServerPageUrl("report"), "");
  }
  {
    base::test::ScopedCommandLine command_line;
    command_line.GetProcessCommandLine()->AppendSwitchASCII(
        switches::kSafeBrowsingUrl, "https://security.example/v4");
    EXPECT_EQ(SecurityServerPageUrl("help/safe-browsing"),
              "https://security.example/help/safe-browsing");
  }
  {
    base::test::ScopedCommandLine command_line;
    command_line.GetProcessCommandLine()->AppendSwitchASCII(
        switches::kSafeBrowsingUrl, "http://127.0.0.1:8080/lists/v4/");
    EXPECT_EQ(SecurityServerPageUrl("report"), "http://127.0.0.1:8080/report");
  }
  {
    base::test::ScopedCommandLine command_line;
    command_line.GetProcessCommandLine()->AppendSwitchASCII(
        switches::kSafeBrowsingUrl, "http://security.test:8443");
    EXPECT_EQ(SecurityServerPageUrl("report"), "http://security.test:8443/report");
  }
}

TEST(SecurityServicesTest, OnlyWebAddressesCount) {
  for (const char* value :
       {"", "ftp://security.example/v4", "javascript:alert(1)",
        "security.example/v4", "http://", "https:///", "https:////v4"}) {
    base::test::ScopedCommandLine command_line;
    command_line.GetProcessCommandLine()->AppendSwitchASCII(
        switches::kSafeBrowsingUrl, value);
    EXPECT_EQ(SafeBrowsingUrlPrefix(), "") << value;
  }
}
#endif  // !BUILDFLAG(VIETBROWSER_RELEASE_BUILD)

}  // namespace
}  // namespace vietbrowser
