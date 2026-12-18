// Where the local channel is (add-ai-agent, design D3).

#include "vietbrowser/browser/ai_agent/channel_name.h"

#include "base/files/file_path.h"
#include "base/strings/string_util.h"
#include "build/build_config.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser::ai_agent {
namespace {

TEST(ChannelNameTest, SocketLinkIsInTheUserDataDirectory) {
  const base::FilePath dir(FILE_PATH_LITERAL("/home/a/.config/vietbrowser-dev"));
  EXPECT_EQ(AgentSocketLinkPath(dir),
            dir.Append(FILE_PATH_LITERAL("AgentSocket")));
}

TEST(ChannelNameTest, PipeNamePerUserDataDirectory) {
  const std::wstring a =
      AgentPipeName(base::FilePath(FILE_PATH_LITERAL("/data/one")));
  const std::wstring b =
      AgentPipeName(base::FilePath(FILE_PATH_LITERAL("/data/two")));
  EXPECT_NE(a, b);
  EXPECT_TRUE(a.starts_with(L"\\\\.\\pipe\\vietbrowser-agent."));
  EXPECT_EQ(a.size(), std::wstring(L"\\\\.\\pipe\\vietbrowser-agent.").size() + 16);
  // A trailing separator names the same directory.
  EXPECT_EQ(a, AgentPipeName(base::FilePath(FILE_PATH_LITERAL("/data/one/"))));
}

#if BUILDFLAG(IS_WIN)
TEST(ChannelNameTest, PipeNameIgnoresLetterCaseOnWindows) {
  EXPECT_EQ(AgentPipeName(base::FilePath(L"C:\\Users\\A\\User Data")),
            AgentPipeName(base::FilePath(L"c:\\users\\a\\user data")));
}
#endif

TEST(ChannelNameTest, DefaultUserDataDirectory) {
  const base::FilePath dir = DefaultUserDataDirectory();
  ASSERT_FALSE(dir.empty());
#if BUILDFLAG(IS_LINUX)
  EXPECT_EQ(dir.BaseName().value(), "vietbrowser-dev");
#elif BUILDFLAG(IS_MAC)
  EXPECT_EQ(dir.BaseName().value(), "VietBrowser");
#elif BUILDFLAG(IS_WIN)
  EXPECT_EQ(dir.BaseName().value(), L"User Data");
#endif
}

}  // namespace
}  // namespace vietbrowser::ai_agent
