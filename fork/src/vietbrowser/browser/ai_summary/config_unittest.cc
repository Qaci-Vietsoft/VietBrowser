// Unit tests for the gateway address (add-ai-page-summary, task 2.2, design
// D10). The build check that refuses a plain-HTTP address in a release build
// is a GN assertion, run with gn gen (fork-gates record).

#include "vietbrowser/browser/ai_summary/config.h"

#include <string>

#include "base/command_line.h"
#include "base/test/scoped_command_line.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "vietbrowser/common/buildflags.h"

namespace vietbrowser::ai_summary {
namespace {

std::string From(const char* url, bool release_build = false) {
  const GURL gateway = GatewayUrlFrom(url, release_build);
  return gateway.is_valid() ? gateway.spec() : "(none)";
}

TEST(GatewayUrlTest, PathEndsWithOneSlash) {
  EXPECT_EQ("http://127.0.0.1:8766/", From("http://127.0.0.1:8766"));
  EXPECT_EQ("http://127.0.0.1:8766/", From("http://127.0.0.1:8766///"));
  EXPECT_EQ("https://ai.example.vn/gateway/",
            From("https://ai.example.vn/gateway"));
  EXPECT_EQ("https://ai.example.vn/gateway/",
            From("https://ai.example.vn/gateway/?x=1#y"));
}

TEST(GatewayUrlTest, UnusableAddresses) {
  for (const char* url :
       {"", "not an address", "ftp://ai.example.vn", "file:///tmp/gateway",
        "javascript:alert(1)", "data:text/plain,x", "http://",
        "https://user:secret@ai.example.vn"}) {
    EXPECT_EQ("(none)", From(url)) << url;
  }
}

// covers (browser part): model-gateway/local-by-default-in-development#release-build-with-a-plain-http-address
TEST(GatewayUrlTest, ReleaseBuildsUseHttpsOnly) {
  EXPECT_EQ("(none)", From("http://ai.example.vn", /*release_build=*/true));
  EXPECT_EQ("https://ai.example.vn/",
            From("https://ai.example.vn", /*release_build=*/true));
}

TEST(GatewayUrlTest, Endpoints) {
  EXPECT_EQ(GURL("http://127.0.0.1:8766/v1/info"),
            GatewayEndpoint(GatewayUrlFrom("http://127.0.0.1:8766", false),
                            "v1/info"));
  EXPECT_EQ(
      GURL("https://ai.example.vn/gateway/v1/summary"),
      GatewayEndpoint(GatewayUrlFrom("https://ai.example.vn/gateway", false),
                      "v1/summary"));
  EXPECT_FALSE(GatewayEndpoint(GURL(), "v1/info").is_valid());
}

#if !BUILDFLAG(VIETBROWSER_RELEASE_BUILD)
// covers: ai-page-summary/shown-as-unavailable-without-a-gateway#build-without-a-gateway-address
TEST(GatewayUrlTest, DevelopmentSwitch) {
  base::test::ScopedCommandLine command_line;
  // This build has no gateway address (vietbrowser_ai_gateway_url = "").
  EXPECT_FALSE(GatewayUrl().is_valid());
  command_line.GetProcessCommandLine()->AppendSwitchASCII(
      switches::kAiGatewayUrl, "http://127.0.0.1:8766");
  EXPECT_EQ(GURL("http://127.0.0.1:8766/"), GatewayUrl());
}
#endif

}  // namespace
}  // namespace vietbrowser::ai_summary
