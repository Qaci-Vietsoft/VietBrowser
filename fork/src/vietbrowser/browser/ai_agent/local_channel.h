// The browser's local channel for agents (add-ai-agent, design D3): the end
// the connector vietbrowser-agent-mcp opens. It carries MCP's JSON lines and
// knows nothing of MCP. Only programs of the same user account can open it:
// - Linux and macOS: a Unix domain socket in a private temporary directory
//   (mode 0700), linked from "<user data dir>/AgentSocket". A connection whose
//   peer has another user ID is closed before anything is read.
// - Windows: a named pipe that refuses remote clients, with a DACL that
//   grants access to the current user only.
//
// The channel's input and output run on a thread pool sequence that may
// block; LocalChannel itself lives on the sequence that creates it (the UI
// thread), and its delegate is called there.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_LOCAL_CHANNEL_H_
#define VIETBROWSER_BROWSER_AI_AGENT_LOCAL_CHANNEL_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/sequence_checker.h"
#include "base/task/sequenced_task_runner.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_POSIX)
#include <sys/types.h>
#endif

namespace vietbrowser::ai_agent {

// Splits a byte stream into lines ("\n", with an optional "\r" before it).
// A line longer than `max_bytes` is dropped, reported once, and the stream
// resumes after its line end.
class LineSplitter {
 public:
  explicit LineSplitter(size_t max_bytes);
  ~LineSplitter();

  // Calls `on_line` for each whole line in `data`, and `on_too_large` for
  // each line that was dropped.
  void Append(std::string_view data,
              const base::RepeatingCallback<void(std::string)>& on_line,
              const base::RepeatingClosure& on_too_large);

 private:
  const size_t max_bytes_;
  std::string buffer_;
  bool discarding_ = false;
};

// Runs on the channel's own sequence. One implementation per platform
// (local_channel_posix.cc, local_channel_win.cc).
class ChannelBackend {
 public:
  // Called on the channel's sequence; LocalChannel posts them back.
  struct Events {
    Events();
    Events(const Events&);
    Events& operator=(const Events&);
    ~Events();

    base::RepeatingCallback<void(bool success)> opened;
    base::RepeatingCallback<void(int id)> connection_opened;
    base::RepeatingCallback<void(int id, std::string message)> message;
    base::RepeatingCallback<void(int id)> message_too_large;
    base::RepeatingCallback<void(int id)> connection_closed;
  };

  struct Options {
    Options();
    Options(const Options&);
    Options& operator=(const Options&);
    ~Options();

    size_t max_message_bytes;
#if BUILDFLAG(IS_POSIX)
    // The user ID of a connection's peer; null for Chromium's own check
    // (SO_PEERCRED, getpeereid). Tests give another user ID.
    base::RepeatingCallback<std::optional<uid_t>(int fd)> peer_uid_for_testing;
#endif
  };

  static std::unique_ptr<ChannelBackend> Create(
      const base::FilePath& user_data_dir,
      Events events,
      Options options);
  // Removes the link in `user_data_dir` left by a browser that ended without
  // closing its channel (SIGTERM at logout skips the teardown), and the
  // private directory it points to when that is one of ours in the
  // temporary directory. Blocking. POSIX only: a named pipe leaves nothing.
  static void RemoveStaleLink(const base::FilePath& user_data_dir);

  virtual ~ChannelBackend() = default;

  virtual void Open() = 0;
  // Sends `message` and a line end.
  virtual void Send(int id, std::string message) = 0;
  // Closes the connection once what was sent is written.
  virtual void Close(int id) = 0;
};

class LocalChannel {
 public:
  class Delegate {
   public:
    virtual ~Delegate() = default;
    // The channel is open (`success`), or could not be opened.
    virtual void OnChannelOpened(bool success) {}
    // A program of this user account connected.
    virtual void OnConnectionOpened(int id) = 0;
    virtual void OnMessage(int id, std::string message) = 0;
    // A message longer than the limit was dropped.
    virtual void OnMessageTooLarge(int id) = 0;
    // The connection closed, from either end.
    virtual void OnConnectionClosed(int id) = 0;
  };

  // Opens the channel of `user_data_dir`. It is open once the delegate's
  // OnChannelOpened(true) runs. Destroying the LocalChannel closes every
  // connection and removes the socket, its directory and the link.
  // `task_runner`, from CreateTaskRunner(), runs the channel's file and
  // socket work; null makes one.
  LocalChannel(const base::FilePath& user_data_dir,
               Delegate& delegate,
               ChannelBackend::Options options = DefaultOptions(),
               scoped_refptr<base::SequencedTaskRunner> task_runner = nullptr);
  LocalChannel(const LocalChannel&) = delete;
  LocalChannel& operator=(const LocalChannel&) = delete;
  ~LocalChannel();

  static ChannelBackend::Options DefaultOptions();

  void Send(int id, std::string message);
  void Close(int id);

  // A thread pool sequence for the channel's work. One user data directory
  // uses one sequence, so that RemoveStaleLink() runs before a channel
  // opened after it, and never removes that channel's socket.
  static scoped_refptr<base::SequencedTaskRunner> CreateTaskRunner();

  // ChannelBackend::RemoveStaleLink() on `task_runner` (POSIX; does nothing
  // on Windows). Opening a channel also does it.
  static void RemoveStaleLink(
      const base::FilePath& user_data_dir,
      scoped_refptr<base::SequencedTaskRunner> task_runner);

 private:
  void OnOpened(bool success);
  void OnConnectionOpened(int id);
  void OnMessage(int id, std::string message);
  void OnMessageTooLarge(int id);
  void OnConnectionClosed(int id);

  SEQUENCE_CHECKER(sequence_checker_);
  const raw_ref<Delegate> delegate_;
  scoped_refptr<base::SequencedTaskRunner> backend_task_runner_;
  std::unique_ptr<ChannelBackend, base::OnTaskRunnerDeleter> backend_;
  base::WeakPtrFactory<LocalChannel> weak_factory_{this};
};

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_LOCAL_CHANNEL_H_
