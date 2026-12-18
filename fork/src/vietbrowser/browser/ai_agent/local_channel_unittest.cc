// Tests of the local channel (add-ai-agent, design D3, task 1.2).

#include "vietbrowser/browser/ai_agent/local_channel.h"

#include <optional>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/run_loop.h"
#include "base/test/task_environment.h"
#include "base/threading/thread_restrictions.h"
#include "build/build_config.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "vietbrowser/browser/ai_agent/channel_name.h"

#if BUILDFLAG(IS_POSIX)
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "base/files/scoped_file.h"
#include "base/posix/eintr_wrapper.h"
#elif BUILDFLAG(IS_WIN)
#include <windows.h>

#include "base/win/scoped_handle.h"
#endif

namespace vietbrowser::ai_agent {
namespace {

class RecordingDelegate : public LocalChannel::Delegate {
 public:
  void OnChannelOpened(bool success) override {
    opened = success;
    Wake();
  }
  void OnConnectionOpened(int id) override {
    connections.push_back(id);
    Wake();
  }
  void OnMessage(int id, std::string message) override {
    messages.push_back(message);
    Wake();
  }
  void OnMessageTooLarge(int id) override {
    ++too_large;
    Wake();
  }
  void OnConnectionClosed(int id) override {
    closed.push_back(id);
    Wake();
  }

  // Runs until `done` is true.
  void WaitUntil(base::RepeatingCallback<bool()> done) {
    while (!done.Run()) {
      base::RunLoop run_loop;
      quit_ = run_loop.QuitClosure();
      run_loop.Run();
    }
  }

  std::optional<bool> opened;
  std::vector<int> connections;
  std::vector<std::string> messages;
  int too_large = 0;
  std::vector<int> closed;

 private:
  void Wake() {
    if (quit_) {
      std::move(quit_).Run();
    }
  }
  base::OnceClosure quit_;
};

#if BUILDFLAG(IS_POSIX)

base::ScopedFD ConnectTo(const base::FilePath& link) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  base::FilePath socket_path;
  if (!base::ReadSymbolicLink(link, &socket_path)) {
    return base::ScopedFD();
  }
  struct sockaddr_un address = {};
  address.sun_family = AF_UNIX;
  socket_path.value().copy(address.sun_path, sizeof(address.sun_path) - 1);
  base::ScopedFD fd(socket(AF_UNIX, SOCK_STREAM, 0));
  if (connect(fd.get(), reinterpret_cast<sockaddr*>(&address),
              sizeof(address)) != 0) {
    return base::ScopedFD();
  }
  return fd;
}

// Reads until a line end or the end of the stream.
std::string ReadLine(int fd) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  std::string line;
  char c;
  while (HANDLE_EINTR(read(fd, &c, 1)) == 1 && c != '\n') {
    line += c;
  }
  return line;
}

class LocalChannelTest : public testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(user_data_dir_.CreateUniqueTempDir()); }

  base::FilePath link() const {
    return AgentSocketLinkPath(user_data_dir_.GetPath());
  }

  std::unique_ptr<LocalChannel> Open(
      ChannelBackend::Options options = LocalChannel::DefaultOptions(),
      scoped_refptr<base::SequencedTaskRunner> task_runner = nullptr) {
    auto channel = std::make_unique<LocalChannel>(
        user_data_dir_.GetPath(), delegate_, options, std::move(task_runner));
    delegate_.WaitUntil(base::BindRepeating(
        [](RecordingDelegate* d) { return d->opened.has_value(); },
        &delegate_));
    return channel;
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir user_data_dir_;
  RecordingDelegate delegate_;
};

TEST_F(LocalChannelTest, SocketInAPrivateDirectoryLinkedFromUserData) {
  std::unique_ptr<LocalChannel> channel = Open();
  ASSERT_EQ(delegate_.opened, true);
  base::ScopedAllowBlockingForTesting allow_blocking;
  base::FilePath socket_path;
  ASSERT_TRUE(base::ReadSymbolicLink(link(), &socket_path));
  EXPECT_TRUE(base::PathExists(socket_path));
  int mode = 0;
  ASSERT_TRUE(base::GetPosixFilePermissions(socket_path.DirName(), &mode));
  EXPECT_EQ(mode, base::FILE_PERMISSION_USER_MASK);  // 0700
  EXPECT_LT(socket_path.value().size(), sizeof(sockaddr_un::sun_path));
}

TEST_F(LocalChannelTest, CarriesLinesBothWays) {
  std::unique_ptr<LocalChannel> channel = Open();
  base::ScopedFD client = ConnectTo(link());
  ASSERT_TRUE(client.is_valid());
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return !d->connections.empty(); },
      &delegate_));
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    ASSERT_TRUE(base::WriteFileDescriptor(client.get(),
                                          "{\"a\":1}\r\n{\"b\":\"công ty "
                                          "FPT\"}\n{\"c\""));
  }
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return d->messages.size() == 2; },
      &delegate_));
  EXPECT_EQ(delegate_.messages,
            (std::vector<std::string>{"{\"a\":1}", "{\"b\":\"công ty FPT\"}"}));

  channel->Send(delegate_.connections[0], "{\"result\":{}}");
  EXPECT_EQ(ReadLine(client.get()), "{\"result\":{}}");

  // Closing from the browser's end: the client sees the end of the stream.
  channel->Close(delegate_.connections[0]);
  EXPECT_EQ(ReadLine(client.get()), "");
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return !d->closed.empty(); }, &delegate_));
}

TEST_F(LocalChannelTest, ClientClosing) {
  std::unique_ptr<LocalChannel> channel = Open();
  base::ScopedFD client = ConnectTo(link());
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return !d->connections.empty(); },
      &delegate_));
  client.reset();
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return !d->closed.empty(); }, &delegate_));
  EXPECT_EQ(delegate_.closed, delegate_.connections);
}

// covers: ai-agent/a-connector-for-mcp-clients#another-user-account
TEST_F(LocalChannelTest, RefusesAnotherUserId) {
  ChannelBackend::Options options = LocalChannel::DefaultOptions();
  options.peer_uid_for_testing = base::BindRepeating(
      [](int fd) -> std::optional<uid_t> { return geteuid() + 1; });
  std::unique_ptr<LocalChannel> channel = Open(options);
  base::ScopedFD client = ConnectTo(link());
  ASSERT_TRUE(client.is_valid());
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    base::WriteFileDescriptor(client.get(), "{\"jsonrpc\":\"2.0\"}\n");
  }
  // Closed by the browser before anything is read.
  EXPECT_EQ(ReadLine(client.get()), "");
  task_environment_.RunUntilIdle();
  EXPECT_TRUE(delegate_.connections.empty());
  EXPECT_TRUE(delegate_.messages.empty());
}

TEST_F(LocalChannelTest, LinkAndDirectoryRemovedWhenClosed) {
  std::unique_ptr<LocalChannel> channel = Open();
  base::FilePath socket_path;
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    ASSERT_TRUE(base::ReadSymbolicLink(link(), &socket_path));
  }
  channel.reset();
  task_environment_.RunUntilIdle();
  base::ScopedAllowBlockingForTesting allow_blocking;
  EXPECT_FALSE(base::PathExists(link()));
  EXPECT_FALSE(base::IsLink(link()));
  EXPECT_FALSE(base::PathExists(socket_path.DirName()));
}

TEST_F(LocalChannelTest, StaleLinkRemoved) {
  base::FilePath stale_dir;
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    // As the channel makes it (CreateNewTempDirectory() ignores its prefix
    // on POSIX).
    base::FilePath temp_dir;
    ASSERT_TRUE(base::GetTempDir(&temp_dir));
    ASSERT_TRUE(base::CreateTemporaryDirInDir(temp_dir, "vietbrowser-agent.",
                                              &stale_dir));
    ASSERT_TRUE(base::WriteFile(stale_dir.Append("socket"), ""));
    ASSERT_TRUE(base::CreateSymbolicLink(stale_dir.Append("socket"), link()));
  }
  LocalChannel::RemoveStaleLink(user_data_dir_.GetPath(),
                                LocalChannel::CreateTaskRunner());
  task_environment_.RunUntilIdle();
  base::ScopedAllowBlockingForTesting allow_blocking;
  EXPECT_FALSE(base::IsLink(link()));
  EXPECT_FALSE(base::PathExists(stale_dir));
}

// A link to anything but one of the channel's directories loses the link
// alone.
TEST_F(LocalChannelTest, StaleLinkToAnotherDirectoryKeepsIt) {
  base::ScopedTempDir other;
  base::ScopedAllowBlockingForTesting allow_blocking;
  ASSERT_TRUE(other.CreateUniqueTempDir());
  ASSERT_TRUE(base::WriteFile(other.GetPath().Append("socket"), "keep"));
  ASSERT_TRUE(
      base::CreateSymbolicLink(other.GetPath().Append("socket"), link()));
  ChannelBackend::RemoveStaleLink(user_data_dir_.GetPath());
  EXPECT_FALSE(base::IsLink(link()));
  EXPECT_TRUE(base::PathExists(other.GetPath().Append("socket")));
}

// SIGTERM at logout ends the browser without the channel's teardown; the
// next channel removes what is left.
TEST_F(LocalChannelTest, OpeningRemovesTheDirectoryOfAnEarlierRun) {
  base::FilePath stale_dir;
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    // As the channel makes it (CreateNewTempDirectory() ignores its prefix
    // on POSIX).
    base::FilePath temp_dir;
    ASSERT_TRUE(base::GetTempDir(&temp_dir));
    ASSERT_TRUE(base::CreateTemporaryDirInDir(temp_dir, "vietbrowser-agent.",
                                              &stale_dir));
    ASSERT_TRUE(base::WriteFile(stale_dir.Append("socket"), ""));
    ASSERT_TRUE(base::CreateSymbolicLink(stale_dir.Append("socket"), link()));
  }
  std::unique_ptr<LocalChannel> channel = Open();
  ASSERT_EQ(delegate_.opened, true);
  base::ScopedAllowBlockingForTesting allow_blocking;
  EXPECT_FALSE(base::PathExists(stale_dir));
  base::FilePath socket_path;
  ASSERT_TRUE(base::ReadSymbolicLink(link(), &socket_path));
  EXPECT_NE(socket_path.DirName(), stale_dir);
  EXPECT_TRUE(base::PathExists(socket_path));
}

// The service removes a stale link when it starts with the setting off; a
// channel opened right after, on the same sequence, keeps its own socket.
TEST_F(LocalChannelTest, RemovalBeforeOpeningKeepsTheNewSocket) {
  base::FilePath stale_dir;
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    base::FilePath temp_dir;
    ASSERT_TRUE(base::GetTempDir(&temp_dir));
    ASSERT_TRUE(base::CreateTemporaryDirInDir(temp_dir, "vietbrowser-agent.",
                                              &stale_dir));
    ASSERT_TRUE(base::WriteFile(stale_dir.Append("socket"), ""));
    ASSERT_TRUE(base::CreateSymbolicLink(stale_dir.Append("socket"), link()));
  }
  scoped_refptr<base::SequencedTaskRunner> task_runner =
      LocalChannel::CreateTaskRunner();
  LocalChannel::RemoveStaleLink(user_data_dir_.GetPath(), task_runner);
  std::unique_ptr<LocalChannel> channel =
      Open(LocalChannel::DefaultOptions(), task_runner);
  ASSERT_EQ(delegate_.opened, true);
  task_environment_.RunUntilIdle();
  base::ScopedAllowBlockingForTesting allow_blocking;
  EXPECT_FALSE(base::PathExists(stale_dir));
  base::FilePath socket_path;
  ASSERT_TRUE(base::ReadSymbolicLink(link(), &socket_path));
  EXPECT_TRUE(base::PathExists(socket_path));
}

TEST_F(LocalChannelTest, TooLargeMessage) {
  ChannelBackend::Options options = LocalChannel::DefaultOptions();
  options.max_message_bytes = 16;
  std::unique_ptr<LocalChannel> channel = Open(options);
  base::ScopedFD client = ConnectTo(link());
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    base::WriteFileDescriptor(client.get(),
                              "0123456789abcdefg\n{\"small\":1}\n");
  }
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return d->messages.size() == 1; },
      &delegate_));
  EXPECT_EQ(delegate_.too_large, 1);
  EXPECT_EQ(delegate_.messages[0], "{\"small\":1}");
}

// The answer sent just before closing reaches the client: closing does not
// discard what the client has not read yet.
TEST_F(LocalChannelTest, AnswerSentJustBeforeClosingIsRead) {
  std::unique_ptr<LocalChannel> channel = Open();
  base::ScopedFD client = ConnectTo(link());
  ASSERT_TRUE(client.is_valid());
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return !d->connections.empty(); },
      &delegate_));
  channel->Send(delegate_.connections[0], "{\"error\":\"refused\"}");
  channel->Close(delegate_.connections[0]);
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return !d->closed.empty(); }, &delegate_));
  EXPECT_EQ(ReadLine(client.get()), "{\"error\":\"refused\"}");
  EXPECT_EQ(ReadLine(client.get()), "");
}

#elif BUILDFLAG(IS_WIN)

base::win::ScopedHandle ConnectTo(const base::FilePath& user_data_dir) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  const std::wstring name = AgentPipeName(user_data_dir);
  if (!::WaitNamedPipeW(name.c_str(), 5000)) {
    return base::win::ScopedHandle();
  }
  return base::win::ScopedHandle(
      ::CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                    OPEN_EXISTING, 0, nullptr));
}

// Reads until a line end or the end of the stream.
std::string ReadLine(HANDLE pipe) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  std::string line;
  char c;
  DWORD read = 0;
  while (::ReadFile(pipe, &c, 1, &read, nullptr) && read == 1 && c != '\n') {
    line += c;
  }
  return line;
}

class LocalChannelTest : public testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(user_data_dir_.CreateUniqueTempDir()); }

  std::unique_ptr<LocalChannel> Open() {
    auto channel = std::make_unique<LocalChannel>(
        user_data_dir_.GetPath(), delegate_, LocalChannel::DefaultOptions());
    delegate_.WaitUntil(base::BindRepeating(
        [](RecordingDelegate* d) { return d->opened.has_value(); },
        &delegate_));
    return channel;
  }

  // Connects and waits for the browser's end to see the connection.
  base::win::ScopedHandle Connect() {
    base::win::ScopedHandle client = ConnectTo(user_data_dir_.GetPath());
    if (client.is_valid()) {
      delegate_.WaitUntil(base::BindRepeating(
          [](RecordingDelegate* d) { return !d->connections.empty(); },
          &delegate_));
    }
    return client;
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir user_data_dir_;
  RecordingDelegate delegate_;
};

TEST_F(LocalChannelTest, CarriesLinesBothWays) {
  std::unique_ptr<LocalChannel> channel = Open();
  ASSERT_EQ(delegate_.opened, true);
  base::win::ScopedHandle client = Connect();
  ASSERT_TRUE(client.is_valid());
  {
    base::ScopedAllowBlockingForTesting allow_blocking;
    const std::string data = "{\"a\":1}\r\n{\"b\":\"c\xC3\xB4ng ty\"}\n";
    DWORD written = 0;
    ASSERT_TRUE(::WriteFile(client.get(), data.data(),
                            static_cast<DWORD>(data.size()), &written,
                            nullptr));
  }
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return d->messages.size() == 2; },
      &delegate_));
  EXPECT_EQ(delegate_.messages,
            (std::vector<std::string>{"{\"a\":1}",
                                      "{\"b\":\"c\xC3\xB4ng ty\"}"}));
  channel->Send(delegate_.connections[0], "{\"result\":{}}");
  EXPECT_EQ(ReadLine(client.get()), "{\"result\":{}}");
}

TEST_F(LocalChannelTest, ClientClosing) {
  std::unique_ptr<LocalChannel> channel = Open();
  base::win::ScopedHandle client = Connect();
  ASSERT_TRUE(client.is_valid());
  client.Close();
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return !d->closed.empty(); }, &delegate_));
  EXPECT_EQ(delegate_.closed, delegate_.connections);
}

// The answer sent just before closing reaches the client: closing does not
// discard what the client has not read yet (DisconnectNamedPipe would).
TEST_F(LocalChannelTest, AnswerSentJustBeforeClosingIsRead) {
  std::unique_ptr<LocalChannel> channel = Open();
  base::win::ScopedHandle client = Connect();
  ASSERT_TRUE(client.is_valid());
  channel->Send(delegate_.connections[0], "{\"error\":\"refused\"}");
  channel->Close(delegate_.connections[0]);
  delegate_.WaitUntil(base::BindRepeating(
      [](RecordingDelegate* d) { return !d->closed.empty(); }, &delegate_));
  EXPECT_EQ(ReadLine(client.get()), "{\"error\":\"refused\"}");
  EXPECT_EQ(ReadLine(client.get()), "");
}

#endif  // BUILDFLAG(IS_POSIX)

}  // namespace
}  // namespace vietbrowser::ai_agent
