// The browser's local channel for agents (add-ai-agent, design D3): the
// parts common to every platform. See local_channel.h.

#include "vietbrowser/browser/ai_agent/local_channel.h"

#include <utility>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/task/bind_post_task.h"
#include "base/task/thread_pool.h"
#include "vietbrowser/browser/ai_agent/channel_name.h"
#include "vietbrowser/browser/ai_agent/mcp/mcp_server.h"

namespace vietbrowser::ai_agent {

LineSplitter::LineSplitter(size_t max_bytes) : max_bytes_(max_bytes) {}

LineSplitter::~LineSplitter() = default;

void LineSplitter::Append(
    std::string_view data,
    const base::RepeatingCallback<void(std::string)>& on_line,
    const base::RepeatingClosure& on_too_large) {
  while (!data.empty()) {
    const size_t end = data.find('\n');
    const std::string_view part =
        end == std::string_view::npos ? data : data.substr(0, end);
    if (!discarding_) {
      buffer_.append(part);
      // The line end, and an "\r" that may come before it, are not counted.
      const size_t length =
          buffer_.ends_with('\r') ? buffer_.size() - 1 : buffer_.size();
      if (length > max_bytes_) {
        buffer_.clear();
        discarding_ = true;
        on_too_large.Run();
      }
    }
    if (end == std::string_view::npos) {
      return;
    }
    data.remove_prefix(end + 1);
    if (discarding_) {
      discarding_ = false;
      continue;
    }
    std::string line = std::move(buffer_);
    buffer_.clear();
    if (line.ends_with('\r')) {
      line.pop_back();
    }
    if (!line.empty()) {
      on_line.Run(std::move(line));
    }
  }
}

ChannelBackend::Events::Events() = default;
ChannelBackend::Events::Events(const Events&) = default;
ChannelBackend::Events& ChannelBackend::Events::operator=(const Events&) =
    default;
ChannelBackend::Events::~Events() = default;

ChannelBackend::Options::Options() = default;
ChannelBackend::Options::Options(const Options&) = default;
ChannelBackend::Options& ChannelBackend::Options::operator=(const Options&) =
    default;
ChannelBackend::Options::~Options() = default;

// static
ChannelBackend::Options LocalChannel::DefaultOptions() {
  ChannelBackend::Options options;
  options.max_message_bytes = mcp::kMaxMessageBytes;
  return options;
}

// static
scoped_refptr<base::SequencedTaskRunner> LocalChannel::CreateTaskRunner() {
  // BLOCK_SHUTDOWN: the backend's deletion, which removes the socket, its
  // directory and the link, also runs when the browser quits.
  return base::ThreadPool::CreateSequencedTaskRunner(
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::BLOCK_SHUTDOWN});
}

LocalChannel::LocalChannel(
    const base::FilePath& user_data_dir,
    Delegate& delegate,
    ChannelBackend::Options options,
    scoped_refptr<base::SequencedTaskRunner> task_runner)
    : delegate_(delegate),
      backend_task_runner_(task_runner ? std::move(task_runner)
                                       : CreateTaskRunner()),
      backend_(nullptr, base::OnTaskRunnerDeleter(backend_task_runner_)) {
  scoped_refptr<base::SequencedTaskRunner> owner =
      base::SequencedTaskRunner::GetCurrentDefault();
  const base::WeakPtr<LocalChannel> weak = weak_factory_.GetWeakPtr();
  ChannelBackend::Events events;
  events.opened = base::BindPostTask(
      owner, base::BindRepeating(&LocalChannel::OnOpened, weak));
  events.connection_opened = base::BindPostTask(
      owner, base::BindRepeating(&LocalChannel::OnConnectionOpened, weak));
  events.message = base::BindPostTask(
      owner, base::BindRepeating(&LocalChannel::OnMessage, weak));
  events.message_too_large = base::BindPostTask(
      owner, base::BindRepeating(&LocalChannel::OnMessageTooLarge, weak));
  events.connection_closed = base::BindPostTask(
      owner, base::BindRepeating(&LocalChannel::OnConnectionClosed, weak));
  backend_.reset(ChannelBackend::Create(user_data_dir, std::move(events),
                                        std::move(options))
                     .release());
  // The backend is deleted on its sequence, after every task posted to it,
  // so base::Unretained is safe in the tasks below.
  backend_task_runner_->PostTask(
      FROM_HERE, base::BindOnce(&ChannelBackend::Open,
                                base::Unretained(backend_.get())));
}

LocalChannel::~LocalChannel() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
}

void LocalChannel::Send(int id, std::string message) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  backend_task_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(&ChannelBackend::Send, base::Unretained(backend_.get()),
                     id, std::move(message)));
}

void LocalChannel::Close(int id) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  backend_task_runner_->PostTask(
      FROM_HERE, base::BindOnce(&ChannelBackend::Close,
                                base::Unretained(backend_.get()), id));
}

// static
void LocalChannel::RemoveStaleLink(
    const base::FilePath& user_data_dir,
    scoped_refptr<base::SequencedTaskRunner> task_runner) {
#if BUILDFLAG(IS_POSIX)
  task_runner->PostTask(
      FROM_HERE, base::BindOnce(&ChannelBackend::RemoveStaleLink, user_data_dir));
#endif
}

void LocalChannel::OnOpened(bool success) {
  delegate_->OnChannelOpened(success);
}

void LocalChannel::OnConnectionOpened(int id) {
  delegate_->OnConnectionOpened(id);
}

void LocalChannel::OnMessage(int id, std::string message) {
  delegate_->OnMessage(id, std::move(message));
}

void LocalChannel::OnMessageTooLarge(int id) {
  delegate_->OnMessageTooLarge(id);
}

void LocalChannel::OnConnectionClosed(int id) {
  delegate_->OnConnectionClosed(id);
}

}  // namespace vietbrowser::ai_agent
