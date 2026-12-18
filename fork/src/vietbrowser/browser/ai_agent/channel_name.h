// Where the browser's local channel for agents is (add-ai-agent, design D3).
// Shared by the browser and the connector vietbrowser-agent-mcp, so it
// depends on //base only.
//
// - Linux and macOS: a Unix domain socket in a private temporary directory
//   (mode 0700), linked from "<user data dir>/AgentSocket", as Chromium's
//   SingletonSocket is. The link keeps the socket's own path short, under the
//   108-byte limit of socket addresses.
// - Windows: the named pipe "\\.\pipe\vietbrowser-agent.<hash>", where <hash>
//   is the first 16 hexadecimal digits of the SHA-1 of the user data
//   directory's path, so that two user data directories have two pipes.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_CHANNEL_NAME_H_
#define VIETBROWSER_BROWSER_AI_AGENT_CHANNEL_NAME_H_

#include <string>

#include "base/files/file_path.h"
#include "build/build_config.h"

namespace vietbrowser::ai_agent {

// The name of the link in the user data directory (POSIX).
inline constexpr base::FilePath::CharType kAgentSocketLinkName[] =
    FILE_PATH_LITERAL("AgentSocket");

// "<user data dir>/AgentSocket".
base::FilePath AgentSocketLinkPath(const base::FilePath& user_data_dir);

// The pipe's name for `user_data_dir` (Windows; also built elsewhere, for
// unit tests).
std::wstring AgentPipeName(const base::FilePath& user_data_dir);

// The browser's default user data directory, as Chromium's
// chrome::GetDefaultUserDataDirectory() gives it for VietBrowser (patch 0002):
// - Linux: $CHROME_CONFIG_HOME, else $XDG_CONFIG_HOME, else ~/.config, then
//   "vietbrowser-dev" (Linux builds are development builds);
// - macOS: ~/Library/Application Support/VietBrowser;
// - Windows: %LOCALAPPDATA%\Chromium\User Data, until the Windows install
//   identity is decided (establish-chromium-fork, decision 0.4(b)).
// Empty when it cannot be found.
base::FilePath DefaultUserDataDirectory();

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_CHANNEL_NAME_H_
