// The browser's local channel for agents on Linux and macOS (add-ai-agent,
// design D3): a Unix domain socket in a private temporary directory, linked
// from "<user data dir>/AgentSocket", as Chromium's SingletonSocket is.

#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/files/file_descriptor_watcher_posix.h"
#include "base/files/file_util.h"
#include "base/files/scoped_file.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/memory/weak_ptr.h"
#include "base/posix/eintr_wrapper.h"
#include "build/build_config.h"
#include "vietbrowser/browser/ai_agent/channel_name.h"
#include "vietbrowser/browser/ai_agent/local_channel.h"

namespace vietbrowser::ai_agent {

namespace {

constexpr char kSocketName[] = "socket";
constexpr char kSocketDirPrefix[] = "vietbrowser-agent.";

std::optional<uid_t> PeerUid(int fd) {
#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_ANDROID)
  struct ucred credentials = {};
  socklen_t size = sizeof(credentials);
  if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &size) != 0 ||
      size != sizeof(credentials)) {
    return std::nullopt;
  }
  return credentials.uid;
#else
  uid_t uid = 0;
  gid_t gid = 0;
  if (getpeereid(fd, &uid, &gid) != 0) {
    return std::nullopt;
  }
  return uid;
#endif
}

bool SetNonBlocking(int fd) {
  const int flags = fcntl(fd, F_GETFL);
  return flags != -1 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

class PosixChannelBackend : public ChannelBackend {
 public:
  PosixChannelBackend(const base::FilePath& user_data_dir,
                      Events events,
                      Options options)
      : user_data_dir_(user_data_dir),
        link_path_(AgentSocketLinkPath(user_data_dir)),
        events_(std::move(events)),
        options_(std::move(options)) {}

  ~PosixChannelBackend() override {
    connections_.clear();
    accept_watcher_.reset();
    listen_fd_.reset();
    if (socket_dir_.empty()) {
      return;
    }
    // Remove the link only while it still points to this socket: another
    // browser with the same user data directory cannot exist (the process
    // singleton), but a test may have replaced it.
    base::FilePath target;
    if (base::ReadSymbolicLink(link_path_, &target) &&
        target == socket_dir_.Append(kSocketName)) {
      base::DeleteFile(link_path_);
    }
    base::DeletePathRecursively(socket_dir_);
  }

  // ChannelBackend:
  void Open() override { events_.opened.Run(OpenSocket()); }

  void Send(int id, std::string message) override {
    const auto it = connections_.find(id);
    if (it == connections_.end()) {
      return;
    }
    Connection& connection = *it->second;
    connection.pending_write.append(message);
    connection.pending_write.push_back('\n');
    Flush(id);
  }

  void Close(int id) override {
    const auto it = connections_.find(id);
    if (it == connections_.end()) {
      return;
    }
    it->second->closing = true;
    Flush(id);
  }

 private:
  struct Connection {
    explicit Connection(size_t max_message_bytes)
        : splitter(max_message_bytes) {}
    base::ScopedFD fd;
    std::unique_ptr<base::FileDescriptorWatcher::Controller> read_watcher;
    std::unique_ptr<base::FileDescriptorWatcher::Controller> write_watcher;
    LineSplitter splitter;
    std::string pending_write;
    bool closing = false;
  };

  bool OpenSocket() {
    ChannelBackend::RemoveStaleLink(user_data_dir_);
    base::FilePath temp_dir;
    if (!base::GetTempDir(&temp_dir) ||
        !base::CreateTemporaryDirInDir(temp_dir, kSocketDirPrefix,
                                       &socket_dir_)) {
      PLOG(ERROR) << "VietBrowser agent channel: no private directory";
      socket_dir_.clear();
      return false;
    }
    // mkdtemp() makes it 0700 already; the umask cannot widen it, but make
    // sure.
    if (chmod(socket_dir_.value().c_str(), S_IRWXU) != 0) {
      return false;
    }
    const base::FilePath socket_path = socket_dir_.Append(kSocketName);
    struct sockaddr_un address = {};
    if (socket_path.value().size() >= sizeof(address.sun_path)) {
      LOG(ERROR) << "VietBrowser agent channel: socket path too long";
      return false;
    }
    address.sun_family = AF_UNIX;
    socket_path.value().copy(address.sun_path, sizeof(address.sun_path) - 1);

    listen_fd_.reset(socket(AF_UNIX, SOCK_STREAM, 0));
    if (!listen_fd_.is_valid() || !SetNonBlocking(listen_fd_.get()) ||
        fcntl(listen_fd_.get(), F_SETFD, FD_CLOEXEC) != 0 ||
        bind(listen_fd_.get(), reinterpret_cast<sockaddr*>(&address),
             sizeof(address)) != 0 ||
        listen(listen_fd_.get(), 4) != 0) {
      PLOG(ERROR) << "VietBrowser agent channel: cannot listen";
      listen_fd_.reset();
      return false;
    }
    // Replace a link left by an earlier run (RemoveStaleLink() took the
    // directory of one that ended without its teardown).
    base::DeleteFile(link_path_);
    if (!base::CreateSymbolicLink(socket_path, link_path_)) {
      PLOG(ERROR) << "VietBrowser agent channel: cannot create the link";
      listen_fd_.reset();
      return false;
    }
    accept_watcher_ = base::FileDescriptorWatcher::WatchReadable(
        listen_fd_.get(),
        base::BindRepeating(&PosixChannelBackend::OnAcceptable,
                            base::Unretained(this)));
    return true;
  }

  void OnAcceptable() {
    while (true) {
      base::ScopedFD fd(HANDLE_EINTR(accept(listen_fd_.get(), nullptr, nullptr)));
      if (!fd.is_valid()) {
        return;
      }
      const std::optional<uid_t> peer =
          options_.peer_uid_for_testing
              ? options_.peer_uid_for_testing.Run(fd.get())
              : PeerUid(fd.get());
      if (!peer || *peer != geteuid()) {
        // Another user account: closed before anything is read.
        LOG(WARNING) << "VietBrowser agent channel: refused a connection "
                        "from another user ID";
        continue;
      }
      if (!SetNonBlocking(fd.get()) ||
          fcntl(fd.get(), F_SETFD, FD_CLOEXEC) != 0) {
        continue;
      }
      const int id = next_id_++;
      auto connection = std::make_unique<Connection>(options_.max_message_bytes);
      connection->read_watcher = base::FileDescriptorWatcher::WatchReadable(
          fd.get(), base::BindRepeating(&PosixChannelBackend::OnReadable,
                                        base::Unretained(this), id));
      connection->fd = std::move(fd);
      connections_.emplace(id, std::move(connection));
      events_.connection_opened.Run(id);
    }
  }

  void OnReadable(int id) {
    const auto it = connections_.find(id);
    if (it == connections_.end()) {
      return;
    }
    Connection& connection = *it->second;
    char buffer[64 * 1024];
    while (true) {
      const ssize_t read_size =
          HANDLE_EINTR(read(connection.fd.get(), buffer, sizeof(buffer)));
      if (read_size > 0) {
        connection.splitter.Append(
            std::string_view(buffer, static_cast<size_t>(read_size)),
            base::BindRepeating(events_.message, id),
            base::BindRepeating(events_.message_too_large, id));
        // The handlers above only post tasks, so `connection` is still
        // valid.
        continue;
      }
      if (read_size < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        return;
      }
      // The other end closed, or an error.
      Drop(id);
      return;
    }
  }

  void Flush(int id) {
    const auto it = connections_.find(id);
    if (it == connections_.end()) {
      return;
    }
    Connection& connection = *it->second;
    while (!connection.pending_write.empty()) {
      const ssize_t written = HANDLE_EINTR(
          send(connection.fd.get(), connection.pending_write.data(),
               connection.pending_write.size(),
#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_ANDROID)
               MSG_NOSIGNAL
#else
               0
#endif
               ));
      if (written > 0) {
        connection.pending_write.erase(0, static_cast<size_t>(written));
        continue;
      }
      if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        if (!connection.write_watcher) {
          connection.write_watcher = base::FileDescriptorWatcher::WatchWritable(
              connection.fd.get(),
              base::BindRepeating(&PosixChannelBackend::OnWritable,
                                  base::Unretained(this), id));
        }
        return;
      }
      Drop(id);
      return;
    }
    connection.write_watcher.reset();
    if (connection.closing) {
      Drop(id);
    }
  }

  void OnWritable(int id) { Flush(id); }

  void Drop(int id) {
    if (connections_.erase(id)) {
      events_.connection_closed.Run(id);
    }
  }

  const base::FilePath user_data_dir_;
  const base::FilePath link_path_;
  const Events events_;
  const Options options_;
  base::FilePath socket_dir_;
  base::ScopedFD listen_fd_;
  std::unique_ptr<base::FileDescriptorWatcher::Controller> accept_watcher_;
  std::map<int, std::unique_ptr<Connection>> connections_;
  int next_id_ = 1;
};

}  // namespace

// static
void ChannelBackend::RemoveStaleLink(const base::FilePath& user_data_dir) {
  const base::FilePath link = AgentSocketLinkPath(user_data_dir);
  base::FilePath target;
  if (!base::ReadSymbolicLink(link, &target)) {
    return;
  }
  // Only what OpenSocket() makes: <temporary directory>/vietbrowser-agent.*/
  // socket. A link to anything else loses the link alone.
  const base::FilePath dir = target.DirName();
  base::FilePath temp_dir;
  if (target.BaseName().value() == kSocketName &&
      dir.BaseName().value().starts_with(kSocketDirPrefix) &&
      base::GetTempDir(&temp_dir) &&
      dir.DirName() == temp_dir.StripTrailingSeparators()) {
    base::DeletePathRecursively(dir);
  }
  // Unless a channel opened meanwhile (the setting turned on at once).
  base::FilePath now;
  if (base::ReadSymbolicLink(link, &now) && now == target) {
    base::DeleteFile(link);
  }
}

// static
std::unique_ptr<ChannelBackend> ChannelBackend::Create(
    const base::FilePath& user_data_dir,
    Events events,
    Options options) {
  return std::make_unique<PosixChannelBackend>(user_data_dir, std::move(events),
                                               std::move(options));
}

}  // namespace vietbrowser::ai_agent
