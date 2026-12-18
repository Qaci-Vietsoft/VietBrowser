// The Model Context Protocol in the browser (add-ai-agent, design D4). See
// mcp_server.h.

#include "vietbrowser/browser/ai_agent/mcp/mcp_server.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "vietbrowser/browser/ai_agent/mcp/tool_definitions.h"

namespace vietbrowser::ai_agent::mcp {

namespace {

constexpr std::string_view kProtocolVersions[] = {
    "2024-11-05",
    "2025-03-26",
    "2025-06-18",
    "2025-11-25",
};

std::string ToJson(const base::Value& value) {
  return base::WriteJson(value).value_or(std::string());
}

bool IsValidId(const base::Value& id) {
  return id.is_string() || id.is_int() || id.is_double();
}

base::DictValue ContentItemValue(const ContentItem& item) {
  switch (item.type) {
    case ContentItem::Type::kText:
      return base::DictValue().Set("type", "text").Set("text", item.text);
    case ContentItem::Type::kImage:
      return base::DictValue()
          .Set("type", "image")
          .Set("data", item.data)
          .Set("mimeType", item.mime_type);
  }
}

}  // namespace

base::span<const std::string_view> SupportedProtocolVersions() {
  return kProtocolVersions;
}

std::string_view NegotiateProtocolVersion(std::string_view client_version) {
  const base::span<const std::string_view> versions(kProtocolVersions);
  const auto it = std::ranges::find(versions, client_version);
  return it != versions.end() ? *it : versions.back();
}

ToolResult::ToolResult() = default;
ToolResult::ToolResult(ToolResult&&) = default;
ToolResult& ToolResult::operator=(ToolResult&&) = default;
ToolResult::~ToolResult() = default;

// static
ToolResult ToolResult::Text(std::string text) {
  ToolResult result;
  result.content.push_back(
      ContentItem{.type = ContentItem::Type::kText, .text = std::move(text)});
  return result;
}

// static
ToolResult ToolResult::Error(std::string text) {
  ToolResult result = Text(std::move(text));
  result.is_error = true;
  return result;
}

std::string ErrorResponse(const base::Value* id,
                          int code,
                          std::string_view message) {
  return ToJson(base::Value(
      base::DictValue()
          .Set("jsonrpc", "2.0")
          .Set("id", id ? id->Clone() : base::Value())
          .Set("error",
               base::DictValue().Set("code", code).Set("message", message))));
}

std::string ToolErrorResponse(const base::Value* id, std::string_view text) {
  return ToJson(base::Value(
      base::DictValue()
          .Set("jsonrpc", "2.0")
          .Set("id", id ? id->Clone() : base::Value())
          .Set("result",
               base::DictValue()
                   .Set("content",
                        base::ListValue().Append(ContentItemValue(
                            ToolResult::Error(std::string(text))
                                .content.front())))
                   .Set("isError", true))));
}

McpServer::McpServer(Delegate& delegate, std::string server_version)
    : delegate_(delegate), server_version_(std::move(server_version)) {}

McpServer::~McpServer() = default;

void McpServer::HandleMessage(std::string_view line) {
  std::optional<base::Value> message =
      base::JSONReader::Read(line, base::JSON_PARSE_RFC);
  if (!message) {
    SendError(nullptr, kParseError, "Parse error: the line is not JSON.");
    return;
  }
  if (message->is_list()) {
    SendError(nullptr, kInvalidRequest,
              "Invalid request: batches are not supported.");
    return;
  }
  base::DictValue* const dict = message->GetIfDict();
  const std::string* const jsonrpc =
      dict ? dict->FindString("jsonrpc") : nullptr;
  if (!dict || !jsonrpc || *jsonrpc != "2.0") {
    SendError(nullptr, kInvalidRequest,
              "Invalid request: not a JSON-RPC 2.0 message.");
    return;
  }
  const base::Value* const id = dict->Find("id");
  const std::string* const method = dict->FindString("method");
  if (!method) {
    // A response from the client. This server sends no requests, so there
    // is nothing to match it with.
    if (!id || (!dict->Find("result") && !dict->Find("error"))) {
      SendError(id && IsValidId(*id) ? id : nullptr, kInvalidRequest,
                "Invalid request: no method.");
    }
    return;
  }
  const base::Value* const params_value = dict->Find("params");
  if (params_value && !params_value->is_dict()) {
    if (id && IsValidId(*id)) {
      SendError(id, kInvalidParams, "Invalid params: params is not an object.");
    }
    return;
  }
  const base::DictValue* const params =
      params_value ? params_value->GetIfDict() : nullptr;
  if (!id) {
    HandleNotification(*method, params);
    return;
  }
  if (!IsValidId(*id)) {
    SendError(nullptr, kInvalidRequest,
              "Invalid request: the id is not a string or a number.");
    return;
  }
  HandleRequest(*id, *method, params);
}

void McpServer::HandleTooLargeMessage() {
  SendError(nullptr, kInvalidRequest,
            "Invalid request: the message is larger than 16 MB.");
}

void McpServer::HandleRequest(const base::Value& id,
                              std::string_view method,
                              const base::DictValue* params) {
  if (method == "initialize") {
    const std::string* const client_version =
        params ? params->FindString("protocolVersion") : nullptr;
    if (!client_version) {
      SendError(&id, kInvalidParams,
                "Invalid params: initialize needs protocolVersion.");
      return;
    }
    protocol_version_ = std::string(NegotiateProtocolVersion(*client_version));
    if (const base::DictValue* const client_info =
            params->FindDict("clientInfo")) {
      if (const std::string* const name = client_info->FindString("name")) {
        client_name_ = *name;
      }
      if (const std::string* const version =
              client_info->FindString("version")) {
        client_version_ = *version;
      }
    }
    initialized_ = true;
    SendResult(
        id,
        base::DictValue()
            .Set("protocolVersion", protocol_version_)
            .Set("capabilities",
                 base::DictValue().Set(
                     "tools", base::DictValue().Set("listChanged", false)))
            .Set("serverInfo", base::DictValue()
                                   .Set("name", "vietbrowser")
                                   .Set("title", "VietBrowser")
                                   .Set("version", server_version_))
            .Set("instructions", ServerInstructions()));
    return;
  }
  if (method == "ping") {
    SendResult(id, base::DictValue());
    return;
  }
  if (method == "tools/list" || method == "tools/call") {
    if (!initialized_) {
      SendError(&id, kServerError, "Not initialized: send initialize first.");
      return;
    }
  }
  if (method == "tools/list") {
    SendResult(id, base::DictValue().Set("tools", ToolList().Clone()));
    return;
  }
  if (method == "tools/call") {
    const std::string* const name = params ? params->FindString("name") : nullptr;
    if (!name) {
      SendError(&id, kInvalidParams, "Invalid params: tools/call needs name.");
      return;
    }
    if (!IsKnownTool(*name)) {
      SendError(&id, kInvalidParams, "Unknown tool: " + *name);
      return;
    }
    const base::Value* const arguments = params->Find("arguments");
    if (arguments && !arguments->is_dict()) {
      SendError(&id, kInvalidParams,
                "Invalid params: arguments is not an object.");
      return;
    }
    const int call_id = next_call_id_++;
    pending_calls_.emplace(call_id, id.Clone());
    static const base::NoDestructor<base::DictValue> kNoArguments;
    delegate_->OnToolCall(call_id, *name,
                          arguments ? arguments->GetDict() : *kNoArguments);
    return;
  }
  SendError(&id, kMethodNotFound, "Method not found: " + std::string(method));
}

void McpServer::HandleNotification(std::string_view method,
                                   const base::DictValue* params) {
  if (method != "notifications/cancelled" || !params) {
    // notifications/initialized needs nothing; others are ignored.
    return;
  }
  const base::Value* const request_id = params->Find("requestId");
  if (!request_id) {
    return;
  }
  for (auto it = pending_calls_.begin(); it != pending_calls_.end(); ++it) {
    if (it->second == *request_id) {
      const int call_id = it->first;
      pending_calls_.erase(it);
      delegate_->OnToolCallCancelled(call_id);
      return;
    }
  }
}

void McpServer::CompleteToolCall(int call_id, ToolResult result) {
  const auto it = pending_calls_.find(call_id);
  if (it == pending_calls_.end()) {
    return;
  }
  const base::Value id = std::move(it->second);
  pending_calls_.erase(it);
  base::ListValue content;
  for (const ContentItem& item : result.content) {
    content.Append(ContentItemValue(item));
  }
  SendResult(id, base::DictValue()
                     .Set("content", std::move(content))
                     .Set("isError", result.is_error));
}

std::vector<int> McpServer::PendingCallIds() const {
  std::vector<int> ids;
  for (const auto& [call_id, request_id] : pending_calls_) {
    ids.push_back(call_id);
  }
  return ids;
}

void McpServer::SendResult(const base::Value& id, base::DictValue result) {
  delegate_->SendToClient(ToJson(base::Value(base::DictValue()
                                                .Set("jsonrpc", "2.0")
                                                .Set("id", id.Clone())
                                                .Set("result", std::move(result)))));
}

void McpServer::SendError(const base::Value* id,
                          int code,
                          std::string_view message) {
  delegate_->SendToClient(ErrorResponse(id, code, message));
}

}  // namespace vietbrowser::ai_agent::mcp
