// The AI agent of one regular profile (add-ai-agent, design D3 to D5). See
// agent_service.h.

#include "vietbrowser/browser/ai_agent/agent_service.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/location.h"
#include "base/path_service.h"
#include "base/strings/strcat.h"
#include "base/task/sequenced_task_runner.h"
#include "base/version_info/version_info.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "components/prefs/pref_service.h"
#include "vietbrowser/browser/ai_agent/agent_dialogs.h"
#include "vietbrowser/browser/ai_agent/agent_downloads.h"
#include "vietbrowser/browser/ai_agent/channel_name.h"
#include "vietbrowser/browser/ai_agent/features.h"
#include "vietbrowser/browser/ai_agent/mcp/mcp_server.h"
#include "vietbrowser/browser/ai_agent/offered.h"
#include "vietbrowser/browser/ai_agent/prefs.h"

namespace vietbrowser::ai_agent {

namespace {

const void* const kUserDataKey = &kUserDataKey;

constexpr char kBusyMessage[] =
    "Another agent session is active in VietBrowser: only one agent may "
    "control the browser at a time. Try again after it ends.";
constexpr char kRefusedMessage[] =
    "the user refused this connection in VietBrowser.";
constexpr char kNoWindowMessage[] =
    "VietBrowser has no open window in which to ask the user: open a window "
    "and connect again.";

}  // namespace

// One connection: its MCP server, and where it stands.
class AgentService::Connection : public mcp::McpServer::Delegate {
 public:
  enum class Stage {
    // Waiting for the user's answer: initialize, ping and tools/list are
    // answered, tools/call is held (design D5).
    kAsking,
    // The session's connection.
    kApproved,
    // Refused, with `refusal`: every request gets it as an error, then the
    // connection closes.
    kRefused,
  };

  struct HeldCall {
    int call_id;
    std::string tool;
    base::DictValue arguments;
  };

  Connection(AgentService& service, int id)
      : service_(service),
        id_(id),
        mcp_(*this, std::string(version_info::GetVersionNumber())) {}
  ~Connection() override = default;

  int id() const { return id_; }
  mcp::McpServer& mcp() { return mcp_; }

  Stage stage = Stage::kAsking;
  std::string refusal;
  std::vector<HeldCall> held;

  // mcp::McpServer::Delegate:
  void SendToClient(std::string json) override {
    if (service_->channel_) {
      service_->channel_->Send(id_, std::move(json));
    }
  }
  void OnToolCall(int call_id,
                  std::string_view tool,
                  const base::DictValue& arguments) override {
    service_->OnToolCall(*this, call_id, tool, arguments);
  }
  void OnToolCallCancelled(int call_id) override {
    service_->OnToolCallCancelled(*this, call_id);
  }

 private:
  const raw_ref<AgentService> service_;
  const int id_;
  mcp::McpServer mcp_;
};

// static
bool AgentService::IsOfferedFor(Profile* profile) {
  return IsAiAgentOfferedFor(profile);
}

// static
AgentService* AgentService::GetForProfile(Profile* profile) {
  if (!IsOfferedFor(profile)) {
    return nullptr;
  }
  if (AgentService* service = FromProfile(profile)) {
    return service;
  }
  auto service = base::WrapUnique(new AgentService(*profile));
  AgentService* const raw = service.get();
  profile->SetUserData(kUserDataKey, std::move(service));
  raw->UpdateChannel();
  if (!raw->channel_) {
    // The link and socket of an earlier run, with the setting on, that ended
    // without its teardown.
    LocalChannel::RemoveStaleLink(profile->GetPath().DirName(),
                                  raw->channel_task_runner_);
  }
  return raw;
}

// static
AgentService* AgentService::FromProfile(Profile* profile) {
  return profile ? static_cast<AgentService*>(profile->GetUserData(kUserDataKey))
                 : nullptr;
}

AgentService::AgentService(Profile& profile) : profile_(&profile) {
  profile_observation_.Observe(&profile);
  pref_registrar_.Init(profile.GetPrefs());
  pref_registrar_.Add(kAiAgentEnabledPref,
                      base::BindRepeating(&AgentService::UpdateChannel,
                                          base::Unretained(this)));
}

AgentService::~AgentService() {
  Shutdown();
}

void AgentService::OnProfileWillBeDestroyed(Profile* profile) {
  Shutdown();
}

void AgentService::Shutdown() {
  if (shut_down_) {
    return;
  }
  shut_down_ = true;
  EndSession(AgentSession::EndReason::kShutdown);
  asking_.reset();
  asking_window_subscription_ = {};
  asking_window_ = nullptr;
  connections_.clear();
  channel_.reset();
  channel_open_ = false;
  pref_registrar_.Reset();
  profile_observation_.Reset();
}

// The setting and the channel.

bool AgentService::enabled() const {
  return !shut_down_ &&
         profile_->GetPrefs()->GetBoolean(kAiAgentEnabledPref);
}

void AgentService::SetEnabled(bool enabled) {
  if (!shut_down_) {
    profile_->GetPrefs()->SetBoolean(kAiAgentEnabledPref, enabled);
  }
}

void AgentService::UpdateChannel() {
  const bool wanted = !shut_down_ && IsAiAgentEnabled() && enabled();
  if (wanted && !channel_) {
    // The user data directory, as the connector finds it (design D3).
    channel_ = std::make_unique<LocalChannel>(
        profile_->GetPath().DirName(), *this, LocalChannel::DefaultOptions(),
        channel_task_runner_);
  } else if (!wanted && channel_) {
    // As "Dừng", and no new connection (spec: turned off during a session).
    EndSession(AgentSession::EndReason::kSettingOff);
    asking_.reset();
    asking_connection_ = -1;
    asking_window_subscription_ = {};
    asking_window_ = nullptr;
    connections_.clear();
    channel_.reset();
    channel_open_ = false;
  }
  NotifyObservers();
}

void AgentService::OnChannelOpened(bool success) {
  channel_open_ = success;
  NotifyObservers();
}

AgentService::State AgentService::state() const {
  if (!channel_) {
    return State::kOff;
  }
  if (session_) {
    return State::kActive;
  }
  if (asking_connection_ >= 0) {
    return State::kAsking;
  }
  return State::kWaiting;
}

std::vector<std::u16string> AgentService::AllowedSites() const {
  return session_ ? session_->AllowedSiteLabels()
                  : std::vector<std::u16string>();
}

void AgentService::Stop() {
  EndSession(AgentSession::EndReason::kStopped);
}

std::string AgentService::ConnectorCommand() const {
  base::FilePath directory;
  base::PathService::Get(base::DIR_MODULE, &directory);
#if BUILDFLAG(IS_WIN)
  const base::FilePath connector =
      directory.Append(FILE_PATH_LITERAL("vietbrowser-agent-mcp.exe"));
#else
  const base::FilePath connector =
      directory.Append(FILE_PATH_LITERAL("vietbrowser-agent-mcp"));
#endif
  std::string command = base::StrCat(
      {"claude mcp add vietbrowser -- \"", connector.AsUTF8Unsafe(), "\""});
  const base::FilePath user_data_dir = profile_->GetPath().DirName();
  if (user_data_dir != DefaultUserDataDirectory()) {
    base::StrAppend(&command, {" --user-data-dir=\"",
                               user_data_dir.AsUTF8Unsafe(), "\""});
  }
  return command;
}

// Connections.

AgentService::Connection* AgentService::FindConnection(int id) {
  auto it = connections_.find(id);
  return it == connections_.end() ? nullptr : it->second.get();
}

void AgentService::OnConnectionOpened(int id) {
  auto connection = std::make_unique<Connection>(*this, id);
  Connection* const raw = connection.get();
  connections_[id] = std::move(connection);
  if (session_ || asking_connection_ >= 0) {
    // One session at a time, without asking (spec).
    raw->stage = Connection::Stage::kRefused;
    raw->refusal = kBusyMessage;
    return;
  }
  AskApproval(id);
}

void AgentService::OnMessage(int id, std::string message) {
  Connection* const connection = FindConnection(id);
  if (!connection) {
    return;
  }
  if (connection->stage == Connection::Stage::kRefused) {
    // The first request learns why, then the connection closes.
    std::optional<base::Value> value = base::JSONReader::Read(
        message, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
    const base::DictValue* dict = value ? value->GetIfDict() : nullptr;
    const base::Value* request_id = dict ? dict->Find("id") : nullptr;
    const std::string* method = dict ? dict->FindString("method") : nullptr;
    if (request_id && method) {
      // A tool call learns it as a tool error, which the model reads.
      channel_->Send(id, *method == "tools/call"
                             ? mcp::ToolErrorResponse(request_id,
                                                      connection->refusal)
                             : mcp::ErrorResponse(request_id,
                                                  mcp::kServerError,
                                                  connection->refusal));
      channel_->Close(id);
    }
    return;
  }
  connection->mcp().HandleMessage(message);
}

void AgentService::OnMessageTooLarge(int id) {
  if (Connection* connection = FindConnection(id)) {
    connection->mcp().HandleTooLargeMessage();
  }
}

void AgentService::OnConnectionClosed(int id) {
  if (session_ && session_connection_ == id) {
    // Claude Code exited (spec: stop always in view, agent disconnects).
    EndSession(AgentSession::EndReason::kDisconnected);
  }
  if (asking_connection_ == id) {
    asking_.reset();
    asking_connection_ = -1;
    asking_window_subscription_ = {};
    asking_window_ = nullptr;
  }
  connections_.erase(id);
  NotifyObservers();
}

BrowserWindowInterface* AgentService::LastActiveWindow() {
  BrowserWindowInterface* found = nullptr;
  ProfileBrowserCollection::GetForProfile(profile_)->ForEach(
      [&found](BrowserWindowInterface* window) {
        if (window->GetType() == BrowserWindowInterface::TYPE_NORMAL) {
          found = window;
          return false;
        }
        return true;
      },
      BrowserCollection::Order::kActivation);
  return found;
}

void AgentService::AskApproval(int connection_id) {
  Connection* const connection = FindConnection(connection_id);
  BrowserWindowInterface* const window = LastActiveWindow();
  if (!window) {
    connection->stage = Connection::Stage::kRefused;
    connection->refusal = kNoWindowMessage;
    return;
  }
  asking_connection_ = connection_id;
  asking_window_ = window;
  asking_window_subscription_ = window->RegisterBrowserDidClose(
      base::BindRepeating(&AgentService::OnAskingWindowClosed,
                          weak_factory_.GetWeakPtr()));
  NotifyObservers();
  std::unique_ptr<OpenQuestion> question = AskInWindow(
      *window, base::BindOnce(&AgentService::OnApprovalAnswer,
                              weak_factory_.GetWeakPtr(), connection_id));
  // A test may have answered already.
  if (asking_connection_ == connection_id) {
    asking_ = std::move(question);
  }
}

void AgentService::OnAskingWindowClosed(BrowserWindowInterface* window) {
  asking_window_ = nullptr;
  if (asking_connection_ >= 0) {
    OnApprovalAnswer(asking_connection_, false);
  }
}

void AgentService::OnApprovalAnswer(int connection_id, bool allowed) {
  if (asking_connection_ != connection_id) {
    return;
  }
  BrowserWindowInterface* const window = asking_window_;
  asking_connection_ = -1;
  asking_window_subscription_ = {};
  asking_window_ = nullptr;
  // Destroyed from a task: the dialog may be running this answer.
  if (asking_) {
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, std::move(asking_));
  }
  Connection* const connection = FindConnection(connection_id);
  if (!connection) {
    NotifyObservers();
    return;
  }
  std::vector<Connection::HeldCall> held = std::move(connection->held);
  connection->held.clear();
  if (!allowed || !window) {
    // The agent is told, then the connection closes (spec: denied): by the
    // held calls, or else by its next request, which may already be on its
    // way. The answer is not remembered.
    connection->stage = Connection::Stage::kRefused;
    connection->refusal = window ? kRefusedMessage : kNoWindowMessage;
    for (Connection::HeldCall& call : held) {
      connection->mcp().CompleteToolCall(
          call.call_id, mcp::ToolResult::Error(connection->refusal));
    }
    if (!held.empty() && channel_) {
      channel_->Close(connection_id);
    }
    NotifyObservers();
    return;
  }
  connection->stage = Connection::Stage::kApproved;
  session_ = std::make_unique<AgentSession>(*window, *this);
  session_connection_ = connection_id;
  downloads_ = std::make_unique<AgentDownloads>(*profile_);
  NotifyObservers();
  for (Connection::HeldCall& call : held) {
    OnToolCall(*connection, call.call_id, call.tool, call.arguments);
  }
}

void AgentService::OnToolCall(Connection& connection,
                              int call_id,
                              std::string_view tool,
                              const base::DictValue& arguments) {
  switch (connection.stage) {
    case Connection::Stage::kAsking:
      // No tool works before Allow (spec).
      connection.held.push_back(
          {call_id, std::string(tool), arguments.Clone()});
      return;
    case Connection::Stage::kRefused:
      connection.mcp().CompleteToolCall(
          call_id, mcp::ToolResult::Error(connection.refusal));
      return;
    case Connection::Stage::kApproved:
      if (!session_ || session_connection_ != connection.id()) {
        connection.mcp().CompleteToolCall(
            call_id, mcp::ToolResult::Error("the session ended."));
        return;
      }
      session_->HandleToolCall(
          call_id, tool, arguments,
          base::BindOnce(&AgentService::CompleteCall,
                         weak_factory_.GetWeakPtr(), connection.id(),
                         call_id));
      return;
  }
}

void AgentService::OnToolCallCancelled(Connection& connection, int call_id) {
  std::erase_if(connection.held, [call_id](const Connection::HeldCall& call) {
    return call.call_id == call_id;
  });
  if (session_ && session_connection_ == connection.id()) {
    session_->CancelCall(call_id);
  }
}

void AgentService::CompleteCall(int connection_id,
                                int call_id,
                                mcp::ToolResult result) {
  if (Connection* connection = FindConnection(connection_id)) {
    connection->mcp().CompleteToolCall(call_id, std::move(result));
  }
}

// The session.

void AgentService::OnSessionEndRequested(AgentSession::EndReason reason) {
  // Not from inside the session's own call stack.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&AgentService::EndSession,
                                weak_factory_.GetWeakPtr(), reason));
}

void AgentService::OnSessionChanged() {
  NotifyObservers();
}

void AgentService::EndSession(AgentSession::EndReason reason) {
  if (!session_) {
    return;
  }
  std::unique_ptr<AgentSession> session = std::move(session_);
  const int connection_id = session_connection_;
  session_connection_ = -1;
  // The calls not answered get the reason; the questions still open are
  // refusals, so that a held form or download goes nowhere.
  session->End(reason);
  downloads_.reset();
  session.reset();
  if (Connection* connection = FindConnection(connection_id)) {
    connection->stage = Connection::Stage::kRefused;
    connection->refusal = "the session ended.";
    if (channel_ && reason != AgentSession::EndReason::kDisconnected) {
      // Design D5: ending the session closes the connection.
      channel_->Close(connection_id);
    }
  }
  NotifyObservers();
}

void AgentService::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void AgentService::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

void AgentService::NotifyObservers() {
  for (Observer& observer : observers_) {
    observer.OnAgentStateChanged();
  }
}

}  // namespace vietbrowser::ai_agent
