// The browser's local channel for agents on Windows (add-ai-agent, design
// D3): a named pipe, "\\.\pipe\vietbrowser-agent.<hash>", that refuses
// remote clients and whose DACL grants access to the current user only, so
// that the operating system refuses programs of other user accounts.

#include <windows.h>

#include <sddl.h>

#include <map>
#include <memory>
#include <string>
#include <utility>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/strcat_win.h"
#include "base/win/object_watcher.h"
#include "base/win/scoped_handle.h"
#include "base/win/scoped_localalloc.h"
#include "base/win/win_util.h"
#include "vietbrowser/browser/ai_agent/channel_name.h"
#include "vietbrowser/browser/ai_agent/local_channel.h"

namespace vietbrowser::ai_agent {

namespace {

constexpr DWORD kBufferSize = 64 * 1024;

class WinChannelBackend : public ChannelBackend {
 public:
  WinChannelBackend(const base::FilePath& user_data_dir,
                    Events events,
                    Options options)
      : pipe_name_(AgentPipeName(user_data_dir)),
        events_(std::move(events)),
        options_(std::move(options)) {}

  ~WinChannelBackend() override {
    connections_.clear();
    listener_.reset();
  }

  // ChannelBackend:
  void Open() override {
    // Only the current user: a protected DACL with one entry, generic all
    // access for the user's SID.
    std::wstring user_sid;
    if (!base::win::GetUserSidString(&user_sid)) {
      events_.opened.Run(false);
      return;
    }
    const std::wstring sddl = base::StrCat({L"D:P(A;;GA;;;", user_sid, L")"});
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!::ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) {
      PLOG(ERROR) << "VietBrowser agent channel: no security descriptor";
      events_.opened.Run(false);
      return;
    }
    security_descriptor_ = base::win::TakeLocalAlloc(descriptor);
    events_.opened.Run(Listen(/*first=*/true));
  }

  void Send(int id, std::string message) override {
    const auto it = connections_.find(id);
    if (it == connections_.end()) {
      return;
    }
    message.push_back('\n');
    if (!it->second->Write(message)) {
      Drop(id);
    }
  }

  void Close(int id) override {
    // Writes are complete when Send() returns.
    Drop(id);
  }

 private:
  // One pipe instance: listening for a client, then connected.
  class Pipe : public base::win::ObjectWatcher::Delegate {
   public:
    Pipe(WinChannelBackend& backend, base::win::ScopedHandle handle)
        : backend_(backend),
          handle_(std::move(handle)),
          event_(::CreateEventW(nullptr, TRUE, FALSE, nullptr)),
          write_event_(::CreateEventW(nullptr, TRUE, FALSE, nullptr)),
          splitter_(backend.options_.max_message_bytes) {}

    ~Pipe() override {
      watcher_.StopWatching();
      if (handle_.is_valid()) {
        ::CancelIoEx(handle_.get(), nullptr);
        if (io_pending_) {
          DWORD ignored = 0;
          ::GetOverlappedResult(handle_.get(), &overlapped_, &ignored, TRUE);
        }
        // Closing the handle (below) and not DisconnectNamedPipe(): that
        // would discard what the client has not read yet, such as the
        // refusal or "stopped" answer sent just before closing. After the
        // close the client reads what is left, then gets a broken pipe.
      }
    }

    // Waits for a client. Returns false on failure.
    bool StartConnect() {
      overlapped_ = {};
      overlapped_.hEvent = event_.get();
      if (::ConnectNamedPipe(handle_.get(), &overlapped_)) {
        // Completed at once is not expected with overlapped I/O; treat it as
        // connected.
        ::SetEvent(event_.get());
      } else {
        const DWORD error = ::GetLastError();
        if (error == ERROR_PIPE_CONNECTED) {
          ::SetEvent(event_.get());
        } else if (error != ERROR_IO_PENDING) {
          return false;
        }
      }
      io_pending_ = true;
      return watcher_.StartWatchingOnce(event_.get(), this);
    }

    void BecomeConnection(int id) {
      id_ = id;
      StartRead();
    }

    bool Write(const std::string& data) {
      size_t offset = 0;
      while (offset < data.size()) {
        OVERLAPPED overlapped = {};
        overlapped.hEvent = write_event_.get();
        DWORD written = 0;
        const base::span<const char> rest =
            base::span(data).subspan(offset).first(
                std::min<size_t>(data.size() - offset, kBufferSize));
        const DWORD size = static_cast<DWORD>(rest.size());
        if (!::WriteFile(handle_.get(), rest.data(), size, nullptr,
                         &overlapped) &&
            ::GetLastError() != ERROR_IO_PENDING) {
          return false;
        }
        // The sequence may block.
        if (!::GetOverlappedResult(handle_.get(), &overlapped, &written,
                                   TRUE) ||
            written == 0) {
          return false;
        }
        offset += written;
      }
      return true;
    }

   private:
    void StartRead() {
      overlapped_ = {};
      overlapped_.hEvent = event_.get();
      ::ResetEvent(event_.get());
      if (!::ReadFile(handle_.get(), buffer_, sizeof(buffer_), nullptr,
                      &overlapped_) &&
          ::GetLastError() != ERROR_IO_PENDING) {
        backend_->Drop(id_);
        return;
      }
      io_pending_ = true;
      if (!watcher_.StartWatchingOnce(event_.get(), this)) {
        backend_->Drop(id_);
      }
    }

    // base::win::ObjectWatcher::Delegate:
    void OnObjectSignaled(HANDLE object) override {
      DWORD transferred = 0;
      const BOOL ok =
          ::GetOverlappedResult(handle_.get(), &overlapped_, &transferred, FALSE);
      io_pending_ = false;
      if (id_ == 0) {
        // Connected (or failed): the backend makes this pipe a connection
        // and listens again.
        backend_->OnConnected(ok || ::GetLastError() == ERROR_PIPE_CONNECTED);
        return;
      }
      if (!ok || transferred == 0) {
        backend_->Drop(id_);
        return;
      }
      const int id = id_;
      splitter_.Append(
          std::string_view(buffer_, transferred),
          base::BindRepeating(backend_->events_.message, id),
          base::BindRepeating(backend_->events_.message_too_large, id));
      StartRead();
    }

    const raw_ref<WinChannelBackend> backend_;
    base::win::ScopedHandle handle_;
    base::win::ScopedHandle event_;
    base::win::ScopedHandle write_event_;
    base::win::ObjectWatcher watcher_;
    OVERLAPPED overlapped_ = {};
    bool io_pending_ = false;
    int id_ = 0;
    LineSplitter splitter_;
    char buffer_[kBufferSize];
  };

  bool Listen(bool first) {
    SECURITY_ATTRIBUTES attributes = {};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = security_descriptor_.get();
    attributes.bInheritHandle = FALSE;
    base::win::ScopedHandle handle(::CreateNamedPipeW(
        pipe_name_.c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED |
            (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT |
            PIPE_REJECT_REMOTE_CLIENTS,
        PIPE_UNLIMITED_INSTANCES, kBufferSize, kBufferSize, 0, &attributes));
    if (!handle.is_valid()) {
      PLOG(ERROR) << "VietBrowser agent channel: cannot create the pipe";
      return false;
    }
    listener_ = std::make_unique<Pipe>(*this, std::move(handle));
    if (!listener_->StartConnect()) {
      listener_.reset();
      return false;
    }
    return true;
  }

  void OnConnected(bool ok) {
    std::unique_ptr<Pipe> pipe = std::move(listener_);
    if (ok) {
      const int id = next_id_++;
      Pipe* const raw = pipe.get();
      connections_.emplace(id, std::move(pipe));
      events_.connection_opened.Run(id);
      raw->BecomeConnection(id);
    }
    Listen(/*first=*/false);
  }

  void Drop(int id) {
    if (connections_.erase(id)) {
      events_.connection_closed.Run(id);
    }
  }

  const std::wstring pipe_name_;
  const Events events_;
  const Options options_;
  base::win::ScopedLocalAlloc security_descriptor_;
  std::unique_ptr<Pipe> listener_;
  std::map<int, std::unique_ptr<Pipe>> connections_;
  int next_id_ = 1;
};

}  // namespace

// static
void ChannelBackend::RemoveStaleLink(const base::FilePath& user_data_dir) {
  // A named pipe ends with the process; there is no link.
}

// static
std::unique_ptr<ChannelBackend> ChannelBackend::Create(
    const base::FilePath& user_data_dir,
    Events events,
    Options options) {
  return std::make_unique<WinChannelBackend>(user_data_dir, std::move(events),
                                             std::move(options));
}

}  // namespace vietbrowser::ai_agent
