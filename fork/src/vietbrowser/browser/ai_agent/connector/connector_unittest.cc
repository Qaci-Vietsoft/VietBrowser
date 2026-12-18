// Tests of the connector vietbrowser-agent-mcp (add-ai-agent, design D3,
// task 1.3): finding the channel, and the answers without one.

#include "vietbrowser/browser/ai_agent/connector/connector.h"

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/process/process_handle.h"
#include "base/strings/string_number_conversions.h"
#include "base/test/values_test_util.h"
#include "build/build_config.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "vietbrowser/browser/ai_agent/channel_name.h"

namespace vietbrowser::ai_agent::connector {
namespace {

TEST(ConnectorTest, DefaultUserDataDirectory) {
  const base::CommandLine command_line(base::CommandLine::NO_PROGRAM);
  EXPECT_EQ(UserDataDirFromCommandLine(command_line),
            DefaultUserDataDirectory());
}

TEST(ConnectorTest, UserDataDirSwitch) {
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  base::CommandLine command_line(base::CommandLine::NO_PROGRAM);
  command_line.AppendSwitchPath(kUserDataDirSwitch, dir.GetPath());
  EXPECT_EQ(UserDataDirFromCommandLine(command_line),
            base::MakeAbsoluteFilePath(dir.GetPath()));
}

TEST(ConnectorTest, RelativeUserDataDirIsMadeAbsolute) {
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  base::FilePath current;
  ASSERT_TRUE(base::GetCurrentDirectory(&current));
  ASSERT_TRUE(base::SetCurrentDirectory(dir.GetPath()));
  ASSERT_TRUE(base::CreateDirectory(dir.GetPath().AppendASCII("profile")));
  base::CommandLine command_line(base::CommandLine::NO_PROGRAM);
  command_line.AppendSwitchASCII(kUserDataDirSwitch, "profile");
  const base::FilePath result = UserDataDirFromCommandLine(command_line);
  ASSERT_TRUE(base::SetCurrentDirectory(current));
  EXPECT_TRUE(result.IsAbsolute());
  EXPECT_EQ(result.BaseName().value(), FILE_PATH_LITERAL("profile"));
}

// covers: ai-agent/a-connector-for-mcp-clients#browser-not-running
TEST(ConnectorTest, AnswersInitializeWhenTheBrowserIsNotRunning) {
  const std::string response = NoChannelResponse(
      R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-06-18"}})",
      NoChannelReason::kBrowserNotRunning);
  const base::DictValue dict = base::test::ParseJsonDict(response);
  EXPECT_EQ(*dict.FindString("jsonrpc"), "2.0");
  EXPECT_EQ(dict.FindInt("id"), 0);
  EXPECT_EQ(dict.FindIntByDottedPath("error.code"), -32000);
  const std::string* const message =
      dict.FindStringByDottedPath("error.message");
  ASSERT_TRUE(message);
  EXPECT_NE(message->find("Start VietBrowser"), std::string::npos);
}

// covers: ai-agent/off-until-the-user-turns-it-on#new-profile
TEST(ConnectorTest, NamesTheSettingWhenAgentsAreOff) {
  const std::string response = NoChannelResponse(
      R"({"jsonrpc":"2.0","id":"a","method":"initialize","params":{}})",
      NoChannelReason::kAgentsOff);
  const base::DictValue dict = base::test::ParseJsonDict(response);
  EXPECT_EQ(*dict.FindString("id"), "a");
  EXPECT_NE(dict.FindStringByDottedPath("error.message")
                ->find("Claude điều khiển trình duyệt"),
            std::string::npos);
}

TEST(ConnectorTest, NotificationsNeedNoAnswer) {
  EXPECT_EQ(NoChannelResponse(
                R"({"jsonrpc":"2.0","method":"notifications/initialized"})",
                NoChannelReason::kAgentsOff),
            "");
  EXPECT_EQ(NoChannelResponse("not json", NoChannelReason::kAgentsOff), "");
}

#if BUILDFLAG(IS_POSIX)
TEST(ConnectorTest, BrowserRunningFromTheProcessSingleton) {
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  EXPECT_FALSE(IsBrowserRunning(dir.GetPath()));
  const base::FilePath lock = dir.GetPath().Append("SingletonLock");
  // A live process: this test.
  ASSERT_TRUE(base::CreateSymbolicLink(
      base::FilePath("host-name-" +
                     base::NumberToString(base::GetCurrentProcId())),
      lock));
  EXPECT_TRUE(IsBrowserRunning(dir.GetPath()));
  // A process that has ended.
  ASSERT_TRUE(base::DeleteFile(lock));
  ASSERT_TRUE(
      base::CreateSymbolicLink(base::FilePath("host-2147483646"), lock));
  EXPECT_FALSE(IsBrowserRunning(dir.GetPath()));
}
#endif

}  // namespace
}  // namespace vietbrowser::ai_agent::connector
