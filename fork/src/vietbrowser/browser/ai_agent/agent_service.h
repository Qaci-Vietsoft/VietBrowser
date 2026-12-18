// The AI agent of one regular profile (add-ai-agent, design D3 to D5):
// - the local channel, open while the feature and the setting
//   "Claude điều khiển trình duyệt" are on;
// - the MCP server of each connection (mcp/mcp_server.h);
// - the approval of a connection, at most one session at a time
//   (agent_session.h), and the downloads held during it.
//
// The service is data of its profile, made when the profile's first normal
// window makes its Tiện ích AI button (ai_panel.cc) or when settings show
// the setting, and shut down when the profile goes. It is not a
// KeyedService: the overlay cannot register factories after Chromium's own
// (design D5, deviation recorded in the gate record).

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_SERVICE_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_SERVICE_H_

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/scoped_observation.h"
#include "base/supports_user_data.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile_observer.h"
#include "components/prefs/pref_change_registrar.h"
#include "vietbrowser/browser/ai_agent/agent_session.h"
#include "vietbrowser/browser/ai_agent/local_channel.h"

class BrowserWindowInterface;
class Profile;

namespace vietbrowser::ai_agent {

class AgentDownloads;
class OpenQuestion;

class AgentService : public base::SupportsUserData::Data,
                     public LocalChannel::Delegate,
                     public AgentSession::Delegate,
                     public ProfileObserver {
 public:
  enum class State {
    // The setting is off: no channel.
    kOff,
    // The channel is open and no session is active.
    kWaiting,
    // A connection waits for the user's approval.
    kAsking,
    // A session is active.
    kActive,
  };

  class Observer : public base::CheckedObserver {
   public:
    // The state, the allowed sites or the hand-over changed.
    virtual void OnAgentStateChanged() = 0;
  };

  // Whether `profile` may have the agent: the feature is on and the profile
  // is a regular one (not incognito, not guest).
  static bool IsOfferedFor(Profile* profile);
  // The service of `profile`, made on first use. Null where it is not
  // offered.
  static AgentService* GetForProfile(Profile* profile);
  // The service if it was made.
  static AgentService* FromProfile(Profile* profile);

  AgentService(const AgentService&) = delete;
  AgentService& operator=(const AgentService&) = delete;
  ~AgentService() override;

  State state() const;
  // The setting.
  bool enabled() const;
  void SetEnabled(bool enabled);
  // The channel is open and accepts connections.
  bool channel_open() const { return channel_open_; }
  // The session, or null.
  AgentSession* session() { return session_.get(); }
  // The sites allowed in the session, as the dialogs name them.
  std::vector<std::u16string> AllowedSites() const;
  // "Dừng" in the panel.
  void Stop();

  // The command that adds the connector to Claude Code (design D3):
  //   claude mcp add vietbrowser -- "<directory>/vietbrowser-agent-mcp"
  // with --user-data-dir="<dir>" when the profile's user data directory is
  // not the build's default.
  std::string ConnectorCommand() const;

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  // LocalChannel::Delegate:
  void OnChannelOpened(bool success) override;
  void OnConnectionOpened(int id) override;
  void OnMessage(int id, std::string message) override;
  void OnMessageTooLarge(int id) override;
  void OnConnectionClosed(int id) override;

  // AgentSession::Delegate:
  void OnSessionEndRequested(AgentSession::EndReason reason) override;
  void OnSessionChanged() override;

  // ProfileObserver:
  void OnProfileWillBeDestroyed(Profile* profile) override;

 private:
  class Connection;

  explicit AgentService(Profile& profile);

  void UpdateChannel();
  void Shutdown();
  Connection* FindConnection(int id);
  // The profile's normal window the user used last, or null.
  BrowserWindowInterface* LastActiveWindow();
  void AskApproval(int connection_id);
  void OnApprovalAnswer(int connection_id, bool allowed);
  void OnAskingWindowClosed(BrowserWindowInterface* window);
  void EndSession(AgentSession::EndReason reason);

  // From a connection's MCP server.
  void OnToolCall(Connection& connection,
                  int call_id,
                  std::string_view tool,
                  const base::DictValue& arguments);
  void OnToolCallCancelled(Connection& connection, int call_id);
  void CompleteCall(int connection_id, int call_id, mcp::ToolResult result);

  void NotifyObservers();

  raw_ptr<Profile> profile_;
  PrefChangeRegistrar pref_registrar_;
  bool shut_down_ = false;

  // One sequence for the channel and the removal of a stale link, in order.
  const scoped_refptr<base::SequencedTaskRunner> channel_task_runner_ =
      LocalChannel::CreateTaskRunner();
  std::unique_ptr<LocalChannel> channel_;
  bool channel_open_ = false;
  std::map<int, std::unique_ptr<Connection>> connections_;

  // The connection waiting for the user's approval, its question and its
  // window.
  int asking_connection_ = -1;
  std::unique_ptr<OpenQuestion> asking_;
  raw_ptr<BrowserWindowInterface> asking_window_ = nullptr;
  base::CallbackListSubscription asking_window_subscription_;

  std::unique_ptr<AgentSession> session_;
  int session_connection_ = -1;
  std::unique_ptr<AgentDownloads> downloads_;

  base::ObserverList<Observer> observers_;
  base::ScopedObservation<Profile, ProfileObserver> profile_observation_{this};
  base::WeakPtrFactory<AgentService> weak_factory_{this};
};

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_SERVICE_H_
