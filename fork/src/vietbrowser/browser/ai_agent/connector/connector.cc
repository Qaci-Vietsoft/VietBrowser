// The connector vietbrowser-agent-mcp (add-ai-agent, design D3). See
// connector.h.

#include "vietbrowser/browser/ai_agent/connector/connector.h"

#include <optional>
#include <string>
#include <utility>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/raw_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/threading/platform_thread.h"
#include "base/values.h"
#include "build/build_config.h"
#include "vietbrowser/browser/ai_agent/channel_name.h"

#if BUILDFLAG(IS_POSIX)
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#include "base/files/scoped_file.h"
#include "base/posix/eintr_wrapper.h"
#endif

#if BUILDFLAG(IS_WIN)
#include <windows.h>

#include "base/win/scoped_handle.h"
#endif

namespace vietbrowser::ai_agent::connector {

namespace {

// The JSON-RPC code of a server error.
constexpr int kServerError = -32000;

#if BUILDFLAG(IS_POSIX)
using Channel = base::ScopedFD;
using NativeIo = int;
constexpr NativeIo kStdin = STDIN_FILENO;
constexpr NativeIo kStdout = STDOUT_FILENO;

bool IsValid(const Channel& channel) {
  return channel.is_valid();
}

NativeIo IoOf(const Channel& channel) {
  return channel.get();
}

// Reads at most `size` bytes. Returns 0 at the end, -1 on an error.
long ReadSome(NativeIo io, char* buffer, size_t size) {
  return HANDLE_EINTR(read(io, buffer, size));
}

bool WriteAll(NativeIo io, std::string_view data) {
  while (!data.empty()) {
    const ssize_t written = HANDLE_EINTR(write(io, data.data(), data.size()));
    if (written <= 0) {
      return false;
    }
    data.remove_prefix(static_cast<size_t>(written));
  }
  return true;
}

void EndWriting(const Channel& channel) {
  shutdown(channel.get(), SHUT_WR);
}

// Connects to "<user data dir>/AgentSocket", through the socket path the
// link points to, which is short enough for a socket address.
Channel ConnectToChannel(const base::FilePath& user_data_dir) {
  base::FilePath socket_path;
  if (!base::ReadSymbolicLink(AgentSocketLinkPath(user_data_dir),
                              &socket_path)) {
    return Channel();
  }
  struct sockaddr_un address = {};
  if (socket_path.value().size() >= sizeof(address.sun_path)) {
    return Channel();
  }
  address.sun_family = AF_UNIX;
  socket_path.value().copy(address.sun_path, sizeof(address.sun_path) - 1);
  // A Unix domain socket only: the connector never opens a network socket.
  Channel channel(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
  if (!channel.is_valid() ||
      HANDLE_EINTR(connect(channel.get(),
                           reinterpret_cast<sockaddr*>(&address),
                           sizeof(address))) != 0) {
    return Channel();
  }
  return channel;
}
#endif  // BUILDFLAG(IS_POSIX)

#if BUILDFLAG(IS_WIN)
using Channel = base::win::ScopedHandle;
using NativeIo = HANDLE;

bool IsValid(const Channel& channel) {
  return channel.is_valid();
}

NativeIo IoOf(const Channel& channel) {
  return channel.get();
}

// Overlapped reads and writes, waited for at once, so that a read and a
// write of the same pipe can run on two threads.
long ReadSome(NativeIo io, char* buffer, size_t size) {
  OVERLAPPED overlapped = {};
  base::win::ScopedHandle event(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
  overlapped.hEvent = event.get();
  DWORD read_size = 0;
  if (!::ReadFile(io, buffer, static_cast<DWORD>(size), nullptr, &overlapped)) {
    const DWORD error = ::GetLastError();
    if (error == ERROR_BROKEN_PIPE || error == ERROR_HANDLE_EOF) {
      return 0;
    }
    if (error != ERROR_IO_PENDING) {
      return -1;
    }
  }
  if (!::GetOverlappedResult(io, &overlapped, &read_size, TRUE)) {
    const DWORD error = ::GetLastError();
    return error == ERROR_BROKEN_PIPE || error == ERROR_HANDLE_EOF ? 0 : -1;
  }
  return static_cast<long>(read_size);
}

bool WriteAll(NativeIo io, std::string_view data) {
  while (!data.empty()) {
    OVERLAPPED overlapped = {};
    base::win::ScopedHandle event(
        ::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    overlapped.hEvent = event.get();
    DWORD written = 0;
    if (!::WriteFile(io, data.data(), static_cast<DWORD>(data.size()), nullptr,
                     &overlapped) &&
        ::GetLastError() != ERROR_IO_PENDING) {
      return false;
    }
    if (!::GetOverlappedResult(io, &overlapped, &written, TRUE) ||
        written == 0) {
      return false;
    }
    data.remove_prefix(written);
  }
  return true;
}

void EndWriting(const Channel& channel) {
  // A pipe cannot be closed for writing only; the program exits instead.
  ::ExitProcess(0);
}

Channel ConnectToChannel(const base::FilePath& user_data_dir) {
  const std::wstring name = AgentPipeName(user_data_dir);
  for (int attempt = 0; attempt < 3; ++attempt) {
    Channel channel(::CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE,
                                  0, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_OVERLAPPED |
                                      SECURITY_SQOS_PRESENT |
                                      SECURITY_IDENTIFICATION,
                                  nullptr));
    if (channel.is_valid()) {
      return channel;
    }
    if (::GetLastError() != ERROR_PIPE_BUSY ||
        !::WaitNamedPipeW(name.c_str(), 5000)) {
      break;
    }
  }
  return Channel();
}
#endif  // BUILDFLAG(IS_WIN)

#if BUILDFLAG(IS_WIN)
NativeIo StdinIo() {
  return ::GetStdHandle(STD_INPUT_HANDLE);
}

NativeIo StdoutIo() {
  return ::GetStdHandle(STD_OUTPUT_HANDLE);
}
#endif

// Reads standard input with plain synchronous reads.
long ReadStdin(char* buffer, size_t size) {
#if BUILDFLAG(IS_WIN)
  DWORD read_size = 0;
  if (!::ReadFile(StdinIo(), buffer, static_cast<DWORD>(size), &read_size,
                  nullptr)) {
    return ::GetLastError() == ERROR_BROKEN_PIPE ? 0 : -1;
  }
  return static_cast<long>(read_size);
#else
  return ReadSome(kStdin, buffer, size);
#endif
}

bool WriteStdout(std::string_view data) {
#if BUILDFLAG(IS_WIN)
  while (!data.empty()) {
    DWORD written = 0;
    if (!::WriteFile(StdoutIo(), data.data(), static_cast<DWORD>(data.size()),
                     &written, nullptr) ||
        written == 0) {
      return false;
    }
    data.remove_prefix(written);
  }
  return true;
#else
  return WriteAll(kStdout, data);
#endif
}

// Copies standard input to the channel until the input ends.
class InputPump : public base::PlatformThread::Delegate {
 public:
  explicit InputPump(const Channel& channel) : channel_(channel) {}

  void ThreadMain() override {
    char buffer[64 * 1024];
    while (true) {
      const long read_size = ReadStdin(buffer, sizeof(buffer));
      if (read_size <= 0 ||
          !WriteAll(IoOf(*channel_),
                    std::string_view(buffer, static_cast<size_t>(read_size)))) {
        break;
      }
    }
    // The client is done: the browser sees the end, closes the connection,
    // and the main thread's copy ends.
    EndWriting(*channel_);
  }

 private:
  const raw_ref<const Channel> channel_;
};

// Answers the first request read from standard input with the error, then
// returns.
int AnswerWithoutChannel(NoChannelReason reason) {
  std::string pending;
  char buffer[64 * 1024];
  while (true) {
    const long read_size = ReadStdin(buffer, sizeof(buffer));
    if (read_size <= 0) {
      return 1;
    }
    pending.append(buffer, static_cast<size_t>(read_size));
    size_t end;
    while ((end = pending.find('\n')) != std::string::npos) {
      const std::string line = pending.substr(0, end);
      pending.erase(0, end + 1);
      const std::string response = NoChannelResponse(line, reason);
      if (!response.empty()) {
        WriteStdout(response + "\n");
        return 1;
      }
    }
  }
}

}  // namespace

base::FilePath UserDataDirFromCommandLine(
    const base::CommandLine& command_line) {
  base::FilePath dir = command_line.GetSwitchValuePath(kUserDataDirSwitch);
  if (dir.empty()) {
    return DefaultUserDataDirectory();
  }
  // As the browser does with its own --user-data-dir: an absolute path, so
  // that both name the same channel.
  const base::FilePath absolute = base::MakeAbsoluteFilePath(dir);
  return absolute.empty() ? dir : absolute;
}

bool IsBrowserRunning(const base::FilePath& user_data_dir) {
#if BUILDFLAG(IS_POSIX)
  // Chromium's process singleton: "SingletonLock" links to "<host>-<pid>".
  base::FilePath lock;
  if (!base::ReadSymbolicLink(user_data_dir.Append("SingletonLock"), &lock)) {
    return false;
  }
  const std::string& value = lock.value();
  const size_t dash = value.rfind('-');
  int pid = 0;
  if (dash == std::string::npos ||
      !base::StringToInt(std::string_view(value).substr(dash + 1), &pid) ||
      pid <= 0) {
    return false;
  }
  return kill(pid, 0) == 0 || errno == EPERM;
#elif BUILDFLAG(IS_WIN)
  // The browser holds "lockfile" open, deleted when it closes.
  const base::FilePath lock = user_data_dir.Append(FILE_PATH_LITERAL("lockfile"));
  base::win::ScopedHandle handle(::CreateFileW(
      lock.value().c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
      FILE_ATTRIBUTE_NORMAL, nullptr));
  if (handle.is_valid()) {
    return false;
  }
  return ::GetLastError() == ERROR_SHARING_VIOLATION;
#else
  return false;
#endif
}

std::string NoChannelMessage(NoChannelReason reason) {
  switch (reason) {
    case NoChannelReason::kBrowserNotRunning:
      return "VietBrowser is not running. Start VietBrowser, then reconnect "
             "this MCP server (in Claude Code: /mcp). / VietBrowser chưa "
             "chạy: hãy mở VietBrowser rồi kết nối lại.";
    case NoChannelReason::kAgentsOff:
      return "VietBrowser does not accept agents. Turn on \"Claude điều "
             "khiển trình duyệt\" (Let Claude control the browser) in "
             "VietBrowser's Settings > AI, then reconnect this MCP server (in "
             "Claude Code: /mcp). / VietBrowser chưa cho phép: hãy bật "
             "\"Claude điều khiển trình duyệt\" trong Cài đặt > AI.";
  }
}

std::string NoChannelResponse(std::string_view request,
                              NoChannelReason reason) {
  std::optional<base::Value> message =
      base::JSONReader::Read(request, base::JSON_PARSE_RFC);
  const base::DictValue* const dict = message ? message->GetIfDict() : nullptr;
  const base::Value* const id = dict ? dict->Find("id") : nullptr;
  if (!dict || !dict->FindString("method") || !id ||
      !(id->is_string() || id->is_int() || id->is_double())) {
    return std::string();
  }
  return base::WriteJson(
             base::Value(base::DictValue()
                             .Set("jsonrpc", "2.0")
                             .Set("id", id->Clone())
                             .Set("error", base::DictValue()
                                               .Set("code", kServerError)
                                               .Set("message",
                                                    NoChannelMessage(reason)))))
      .value_or(std::string());
}

int Run(const base::CommandLine& command_line) {
#if BUILDFLAG(IS_POSIX)
  // A client that goes away is an end, not a crash.
  signal(SIGPIPE, SIG_IGN);
#endif
  const base::FilePath user_data_dir = UserDataDirFromCommandLine(command_line);
  Channel channel = ConnectToChannel(user_data_dir);
  if (!IsValid(channel)) {
    return AnswerWithoutChannel(IsBrowserRunning(user_data_dir)
                                    ? NoChannelReason::kAgentsOff
                                    : NoChannelReason::kBrowserNotRunning);
  }
  InputPump input_pump(channel);
  if (!base::PlatformThread::CreateNonJoinable(0, &input_pump)) {
    return 1;
  }
  char buffer[64 * 1024];
  while (true) {
    const long read_size = ReadSome(IoOf(channel), buffer, sizeof(buffer));
    if (read_size <= 0) {
      // The browser closed the connection: the session ended, or the
      // browser exited.
      return 0;
    }
    if (!WriteStdout(std::string_view(buffer, static_cast<size_t>(read_size)))) {
      return 0;
    }
  }
}

}  // namespace vietbrowser::ai_agent::connector
