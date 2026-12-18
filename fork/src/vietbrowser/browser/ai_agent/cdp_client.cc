// The browser's own DevTools Protocol session with one agent tab
// (add-ai-agent, design D6). See cdp_client.h.

#include "vietbrowser/browser/ai_agent/cdp_client.h"

#include <optional>
#include <utility>

#include "base/containers/span.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_agent/agent_policy.h"

namespace vietbrowser::ai_agent {

CdpClient::CdpClient(EventCallback on_event, base::OnceClosure on_closed)
    : on_event_(std::move(on_event)), on_closed_(std::move(on_closed)) {}

CdpClient::~CdpClient() {
  if (host_) {
    host_->DetachClient(this);
    host_ = nullptr;
  }
}

bool CdpClient::Attach(content::WebContents& contents) {
  if (host_) {
    return true;
  }
  scoped_refptr<content::DevToolsAgentHost> host =
      content::DevToolsAgentHost::GetOrCreateFor(&contents);
  if (!host || !host->AttachClient(this)) {
    return false;
  }
  host_ = std::move(host);
  return true;
}

void CdpClient::Send(std::string_view method,
                     base::DictValue params,
                     ResultCallback done) {
  if (!host_) {
    std::move(done).Run(base::unexpected("the tab's page is not available"));
    return;
  }
  const int id = next_id_++;
  base::DictValue command;
  command.Set("id", id);
  command.Set("method", method);
  command.Set("params", std::move(params));
  std::optional<std::string> json = base::WriteJson(command);
  if (!json) {
    std::move(done).Run(base::unexpected("the command could not be written"));
    return;
  }
  pending_.emplace(id, std::move(done));
  // The host may answer at once, and may close: keep it alive meanwhile.
  scoped_refptr<content::DevToolsAgentHost> host = host_;
  host->DispatchProtocolMessage(this, base::as_byte_span(*json));
}

void CdpClient::DispatchProtocolMessage(content::DevToolsAgentHost* agent_host,
                                        base::span<const uint8_t> message) {
  std::optional<base::DictValue> dict = base::JSONReader::ReadDict(
      base::as_string_view(message), base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!dict) {
    return;
  }
  if (std::optional<int> id = dict->FindInt("id")) {
    auto it = pending_.find(*id);
    if (it == pending_.end()) {
      return;
    }
    ResultCallback done = std::move(it->second);
    pending_.erase(it);
    if (const base::DictValue* error = dict->FindDict("error")) {
      const std::string* text = error->FindString("message");
      std::move(done).Run(
          base::unexpected(text ? *text : std::string("the command failed")));
      return;
    }
    base::DictValue* result = dict->FindDict("result");
    std::move(done).Run(result ? std::move(*result) : base::DictValue());
    return;
  }
  const std::string* method = dict->FindString("method");
  if (method && on_event_) {
    const base::DictValue* params = dict->FindDict("params");
    const base::DictValue empty;
    on_event_.Run(*method, params ? *params : empty);
  }
}

void CdpClient::AgentHostClosed(content::DevToolsAgentHost* agent_host) {
  host_ = nullptr;
  FailAll("the tab's page went away");
  if (on_closed_) {
    std::move(on_closed_).Run();
  }
}

bool CdpClient::MayAttachToURL(const GURL& url, bool is_webui) {
  return AgentDevToolsMayAttachTo(url, is_webui);
}

bool CdpClient::MayAttachToRenderFrameHost(
    content::RenderFrameHost* render_frame_host) {
  return render_frame_host &&
         AgentDevToolsMayAttachTo(render_frame_host->GetLastCommittedURL(),
                                  /*is_webui=*/render_frame_host->GetWebUI() !=
                                      nullptr);
}

bool CdpClient::IsTrusted() {
  return false;
}

bool CdpClient::MayReadLocalFiles() {
  return kAgentDevToolsMayReadLocalFiles;
}

bool CdpClient::MayWriteLocalFiles() {
  return kAgentDevToolsMayWriteLocalFiles;
}

bool CdpClient::AllowUnsafeOperations() {
  return kAgentDevToolsAllowsUnsafeOperations;
}

std::string CdpClient::GetTypeForMetrics() {
  return "Other";
}

void CdpClient::FailAll(const std::string& error) {
  std::map<int, ResultCallback> pending = std::move(pending_);
  pending_.clear();
  for (auto& [id, done] : pending) {
    std::move(done).Run(base::unexpected(error));
  }
}

}  // namespace vietbrowser::ai_agent
