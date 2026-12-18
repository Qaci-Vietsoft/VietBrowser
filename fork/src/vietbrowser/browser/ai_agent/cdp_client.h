// The browser's own DevTools Protocol session with one agent tab
// (add-ai-agent, design D6). The agent never sends CDP: the tools
// (agent_tools.h) send fixed commands through this client. The client says
// what the session may do, as chrome.debugger does: no local files, no
// unsafe operations, no browser pages (agent_policy.h).

#ifndef VIETBROWSER_BROWSER_AI_AGENT_CDP_CLIENT_H_
#define VIETBROWSER_BROWSER_AI_AGENT_CDP_CLIENT_H_

#include <map>
#include <string>
#include <string_view>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "content/public/browser/devtools_agent_host_client.h"

namespace content {
class DevToolsAgentHost;
class WebContents;
}  // namespace content

namespace vietbrowser::ai_agent {

class CdpClient : public content::DevToolsAgentHostClient {
 public:
  // A command's "result", or its error's message.
  using Result = base::expected<base::DictValue, std::string>;
  using ResultCallback = base::OnceCallback<void(Result)>;
  // An event's method and "params".
  using EventCallback =
      base::RepeatingCallback<void(std::string_view method,
                                   const base::DictValue& params)>;

  // `on_closed` runs when the page's DevTools host goes away, for example
  // when the tab's contents are replaced. The client is detached then.
  CdpClient(EventCallback on_event, base::OnceClosure on_closed);
  CdpClient(const CdpClient&) = delete;
  CdpClient& operator=(const CdpClient&) = delete;
  // Detaches. Commands not answered are dropped without their callbacks.
  ~CdpClient() override;

  // Attaches to `contents`' page. False when DevTools refuses, for example
  // for a browser page.
  bool Attach(content::WebContents& contents);
  bool attached() const { return host_ != nullptr; }

  // Sends `method` with `params`. `done` runs with the result, or with an
  // error when the client is not attached or the host closes first.
  void Send(std::string_view method,
            base::DictValue params,
            ResultCallback done);

  // content::DevToolsAgentHostClient:
  void DispatchProtocolMessage(content::DevToolsAgentHost* agent_host,
                               base::span<const uint8_t> message) override;
  void AgentHostClosed(content::DevToolsAgentHost* agent_host) override;
  bool MayAttachToURL(const GURL& url, bool is_webui) override;
  bool MayAttachToRenderFrameHost(
      content::RenderFrameHost* render_frame_host) override;
  bool IsTrusted() override;
  bool MayReadLocalFiles() override;
  bool MayWriteLocalFiles() override;
  bool AllowUnsafeOperations() override;
  std::string GetTypeForMetrics() override;

 private:
  void FailAll(const std::string& error);

  EventCallback on_event_;
  base::OnceClosure on_closed_;
  scoped_refptr<content::DevToolsAgentHost> host_;
  int next_id_ = 1;
  std::map<int, ResultCallback> pending_;
};

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_CDP_CLIENT_H_
