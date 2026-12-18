// Tests of the MCP layer (add-ai-agent, design D4, task 2.1), against fixed
// message files in testdata/: "> " lines go to the server, "< " lines are
// the answers expected, in order.

#include "vietbrowser/browser/ai_agent/mcp/mcp_server.h"

#include <string>
#include <vector>

#include <algorithm>
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/raw_ptr.h"
#include "base/path_service.h"
#include "base/strings/string_split.h"
#include "base/test/values_test_util.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "vietbrowser/browser/ai_agent/local_channel.h"
#include "vietbrowser/browser/ai_agent/mcp/tool_definitions.h"

namespace vietbrowser::ai_agent::mcp {
namespace {

// Answers each tools/call at once with "called <tool> <arguments>", unless
// told to hold the calls.
class FakeDelegate : public McpServer::Delegate {
 public:
  void SendToClient(std::string json) override { sent.push_back(json); }
  void OnToolCall(int call_id,
                  std::string_view tool,
                  const base::DictValue& arguments) override {
    calls.push_back(call_id);
    if (!hold && server) {
      server->CompleteToolCall(
          call_id, ToolResult::Text("called " + std::string(tool) + " " +
                                    base::WriteJson(arguments).value_or("")));
    }
  }
  void OnToolCallCancelled(int call_id) override {
    cancelled.push_back(call_id);
  }

  raw_ptr<McpServer> server = nullptr;
  bool hold = false;
  std::vector<std::string> sent;
  std::vector<int> calls;
  std::vector<int> cancelled;
};

// Whether `actual` is `expected`, where the string "<any>" in `expected`
// matches any value.
bool Matches(const base::Value& expected, const base::Value& actual) {
  if (expected.is_string() && expected.GetString() == "<any>") {
    return true;
  }
  if (expected.is_dict()) {
    if (!actual.is_dict() ||
        expected.GetDict().size() != actual.GetDict().size()) {
      return false;
    }
    for (const auto [key, value] : expected.GetDict()) {
      const base::Value* const other = actual.GetDict().Find(key);
      if (!other || !Matches(value, *other)) {
        return false;
      }
    }
    return true;
  }
  if (expected.is_list()) {
    if (!actual.is_list() ||
        expected.GetList().size() != actual.GetList().size()) {
      return false;
    }
    for (size_t i = 0; i < expected.GetList().size(); ++i) {
      if (!Matches(expected.GetList()[i], actual.GetList()[i])) {
        return false;
      }
    }
    return true;
  }
  return expected == actual;
}

void RunMessageFile(const char* name) {
  SCOPED_TRACE(name);
  base::FilePath root;
  ASSERT_TRUE(base::PathService::Get(base::DIR_SRC_TEST_DATA_ROOT, &root));
  std::string text;
  ASSERT_TRUE(base::ReadFileToString(
      root.AppendASCII("vietbrowser/browser/ai_agent/mcp/testdata")
          .AppendASCII(name),
      &text));

  FakeDelegate delegate;
  McpServer server(delegate, "0.1.0");
  delegate.server = &server;
  size_t answered = 0;
  for (const std::string& line : base::SplitString(
           text, "\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    if (line.starts_with("> ")) {
      // Every answer of the previous message was checked.
      ASSERT_EQ(answered, delegate.sent.size()) << "unexpected answer before: "
                                                << line;
      server.HandleMessage(line.substr(2));
    } else if (line.starts_with("< ")) {
      SCOPED_TRACE(line);
      ASSERT_LT(answered, delegate.sent.size()) << "no answer";
      const base::Value expected = base::test::ParseJson(line.substr(2));
      const std::optional<base::Value> actual = base::JSONReader::Read(
          delegate.sent[answered], base::JSON_PARSE_RFC);
      ASSERT_TRUE(actual) << delegate.sent[answered];
      EXPECT_TRUE(Matches(expected, *actual)) << delegate.sent[answered];
      ++answered;
    }
  }
  EXPECT_EQ(answered, delegate.sent.size());
}

TEST(McpServerTest, Initialize) {
  RunMessageFile("initialize.jsonl");
}

TEST(McpServerTest, VersionNegotiation) {
  RunMessageFile("versions.jsonl");
  EXPECT_EQ(NegotiateProtocolVersion("2025-03-26"), "2025-03-26");
  EXPECT_EQ(NegotiateProtocolVersion("1.0"), SupportedProtocolVersions().back());
}

TEST(McpServerTest, Errors) {
  RunMessageFile("errors.jsonl");
}

// covers: ai-agent/a-connector-for-mcp-clients#claude-code-lists-the-tools
TEST(McpServerTest, ToolsListHasExactlyTheDesignsTools) {
  std::vector<std::string> names;
  for (const base::Value& tool : ToolList()) {
    const base::DictValue& dict = tool.GetDict();
    ASSERT_TRUE(dict.FindString("name"));
    names.push_back(*dict.FindString("name"));
    ASSERT_TRUE(dict.FindString("description"));
    const base::DictValue* const schema = dict.FindDict("inputSchema");
    ASSERT_TRUE(schema);
    EXPECT_EQ(*schema->FindString("type"), "object");
    EXPECT_EQ(schema->FindBool("additionalProperties"), false);
    // Every tool but two takes a tab, and requires it.
    const base::ListValue* const required = schema->FindList("required");
    const bool takes_tab =
        required && std::ranges::contains(*required, base::Value("tab"));
    EXPECT_EQ(takes_tab, ToolTakesTab(names.back())) << names.back();
  }
  EXPECT_EQ(names, (std::vector<std::string>{
                       "tabs_list", "tab_open", "tab_close", "navigate",
                       "screenshot", "read_page", "page_text", "find",
                       "click", "type", "key", "scroll", "set_value", "wait",
                       "hand_over"}));
}

// covers: ai-agent/nothing-beyond-the-listed-tools#no-script
TEST(McpServerTest, NoToolRunsScript) {
  for (const base::Value& tool : ToolList()) {
    const std::string& name = *tool.GetDict().FindString("name");
    for (const char* word :
         {"javascript", "script", "eval", "console", "network", "cookie",
          "storage", "upload", "file"}) {
      EXPECT_EQ(name.find(word), std::string::npos) << name;
    }
  }
}

TEST(McpServerTest, CancelledCallIsNotAnswered) {
  FakeDelegate delegate;
  delegate.hold = true;
  McpServer server(delegate, "0.1.0");
  server.HandleMessage(
      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}})");
  server.HandleMessage(
      R"({"jsonrpc":"2.0","id":"c1","method":"tools/call","params":{"name":"hand_over","arguments":{"tab":1,"message":"x"}}})");
  ASSERT_EQ(delegate.calls.size(), 1u);
  EXPECT_EQ(server.PendingCallIds(), std::vector<int>{delegate.calls[0]});
  server.HandleMessage(
      R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":"c1","reason":"user"}})");
  EXPECT_EQ(delegate.cancelled, delegate.calls);
  EXPECT_TRUE(server.PendingCallIds().empty());
  const size_t sent = delegate.sent.size();
  server.CompleteToolCall(delegate.calls[0], ToolResult::Text("late"));
  EXPECT_EQ(delegate.sent.size(), sent);
}

TEST(McpServerTest, ErrorResultIsAToolResultNotAProtocolError) {
  FakeDelegate delegate;
  delegate.hold = true;
  McpServer server(delegate, "0.1.0");
  server.HandleMessage(
      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}})");
  server.HandleMessage(
      R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"navigate","arguments":{"tab":1,"url":"https://www.vietcombank.com.vn/"}}})");
  server.CompleteToolCall(delegate.calls[0],
                          ToolResult::Error("blocked for the agent: bank"));
  EXPECT_TRUE(Matches(
      base::test::ParseJson(
          R"({"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"text","text":"blocked for the agent: bank"}],"isError":true}})"),
      base::test::ParseJson(delegate.sent.back())));
}

// The same answer for a call refused before it reached a server (a refused
// connection's next request).
TEST(McpServerTest, ToolErrorResponseMatchesAServersErrorResult) {
  const base::Value id(7);
  EXPECT_TRUE(Matches(
      base::test::ParseJson(
          R"({"jsonrpc":"2.0","id":7,"result":{"content":[{"type":"text","text":"refused"}],"isError":true}})"),
      base::test::ParseJson(ToolErrorResponse(&id, "refused"))));
}

TEST(McpServerTest, ImageContent) {
  FakeDelegate delegate;
  delegate.hold = true;
  McpServer server(delegate, "0.1.0");
  server.HandleMessage(
      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}})");
  server.HandleMessage(
      R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"screenshot","arguments":{"tab":1}}})");
  ToolResult result;
  result.content.push_back(
      ContentItem{.type = ContentItem::Type::kImage,
                  .data = "/9j/",
                  .mime_type = "image/jpeg"});
  server.CompleteToolCall(delegate.calls[0], std::move(result));
  EXPECT_TRUE(Matches(
      base::test::ParseJson(
          R"({"jsonrpc":"2.0","id":2,"result":{"content":[{"type":"image","data":"/9j/","mimeType":"image/jpeg"}],"isError":false}})"),
      base::test::ParseJson(delegate.sent.back())));
}

// A message over 16 MB: the channel's splitter drops it and the server
// answers with an error; the next message is read as usual.
TEST(McpServerTest, TooLargeMessage) {
  FakeDelegate delegate;
  McpServer server(delegate, "0.1.0");
  delegate.server = &server;
  LineSplitter splitter(kMaxMessageBytes);
  std::vector<std::string> lines;
  int too_large = 0;
  const auto on_line = base::BindRepeating(
      [](std::vector<std::string>* lines, std::string line) {
        lines->push_back(std::move(line));
      },
      &lines);
  const auto on_too_large =
      base::BindRepeating([](int* count) { ++*count; }, &too_large);

  const std::string big =
      R"({"jsonrpc":"2.0","id":1,"method":"ping","params":{"x":")" +
      std::string(kMaxMessageBytes, 'a') + "\"}}";
  // In pieces, as a socket delivers it.
  for (size_t i = 0; i < big.size(); i += 1 << 20) {
    splitter.Append(std::string_view(big).substr(i, 1 << 20), on_line,
                    on_too_large);
  }
  splitter.Append("\n{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\"}\r\n",
                  on_line, on_too_large);
  EXPECT_EQ(too_large, 1);
  ASSERT_EQ(lines.size(), 1u);
  server.HandleTooLargeMessage();
  server.HandleMessage(lines[0]);
  ASSERT_EQ(delegate.sent.size(), 2u);
  EXPECT_TRUE(Matches(
      base::test::ParseJson(
          R"({"jsonrpc":"2.0","id":null,"error":{"code":-32600,"message":"<any>"}})"),
      base::test::ParseJson(delegate.sent[0])));
  EXPECT_TRUE(Matches(
      base::test::ParseJson(R"({"jsonrpc":"2.0","id":2,"result":{}})"),
      base::test::ParseJson(delegate.sent[1])));
}

TEST(McpServerTest, LineSplitterAcceptsALineOfExactlyTheLimit) {
  LineSplitter splitter(4);
  std::vector<std::string> lines;
  int too_large = 0;
  const auto on_line = base::BindRepeating(
      [](std::vector<std::string>* lines, std::string line) {
        lines->push_back(std::move(line));
      },
      &lines);
  const auto on_too_large =
      base::BindRepeating([](int* count) { ++*count; }, &too_large);
  splitter.Append("abcd\r\nabcde\nab", on_line, on_too_large);
  splitter.Append("c\n", on_line, on_too_large);
  EXPECT_EQ(lines, (std::vector<std::string>{"abcd", "abc"}));
  EXPECT_EQ(too_large, 1);
}

}  // namespace
}  // namespace vietbrowser::ai_agent::mcp
