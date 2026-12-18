// The connector vietbrowser-agent-mcp (add-ai-agent, design D3): the program
// an MCP client such as Claude Code starts. It copies MCP's JSON lines
// between its standard input and output and the browser's local channel, both
// ways, and has no MCP logic of its own, so that the rules live in the
// browser only. It depends on //base only and makes no network connection.
//
//   claude mcp add vietbrowser -- "<browser directory>/vietbrowser-agent-mcp"
//   claude mcp add vietbrowser -- ".../vietbrowser-agent-mcp" --user-data-dir=DIR
//
// When there is no channel, it answers the client's first request (MCP's
// initialize) with a JSON-RPC error and exits. There are two errors: the
// browser is not running ("start VietBrowser"), or it runs without the
// setting ("turn on Claude điều khiển trình duyệt").

#ifndef VIETBROWSER_BROWSER_AI_AGENT_CONNECTOR_CONNECTOR_H_
#define VIETBROWSER_BROWSER_AI_AGENT_CONNECTOR_CONNECTOR_H_

#include <string>
#include <string_view>

#include "base/files/file_path.h"

namespace base {
class CommandLine;
}

namespace vietbrowser::ai_agent::connector {

inline constexpr char kUserDataDirSwitch[] = "user-data-dir";

// The user data directory to connect to: --user-data-dir, made absolute,
// else the build's default (channel_name.h).
base::FilePath UserDataDirFromCommandLine(const base::CommandLine& command_line);

enum class NoChannelReason {
  // No browser runs with this user data directory.
  kBrowserNotRunning,
  // The browser runs, without the setting (or the feature).
  kAgentsOff,
};

// Whether a browser runs with `user_data_dir`: its process singleton's
// SingletonLock names a live process (POSIX), or its lockfile is held
// (Windows).
bool IsBrowserRunning(const base::FilePath& user_data_dir);

// The message of the error for `reason`, in English and Vietnamese.
std::string NoChannelMessage(NoChannelReason reason);

// The JSON-RPC error line that answers `request` (a line from the client)
// when there is no channel. Empty when `request` is not a request (a
// notification, or not JSON-RPC), which needs no answer.
std::string NoChannelResponse(std::string_view request, NoChannelReason reason);

// The program: connects and copies, or answers with the error. Returns the
// exit code.
int Run(const base::CommandLine& command_line);

}  // namespace vietbrowser::ai_agent::connector

#endif  // VIETBROWSER_BROWSER_AI_AGENT_CONNECTOR_CONNECTOR_H_
