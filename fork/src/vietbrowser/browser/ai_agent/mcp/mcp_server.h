// The Model Context Protocol in the browser (add-ai-agent, design D4): one
// McpServer per connection. It reads JSON-RPC messages, one per line, and
// answers initialize, ping and tools/list itself. tools/call goes to its
// delegate, which answers later through CompleteToolCall(). No user
// interface and no browser state, for unit tests on fixed message files.
//
// Messages supported: initialize, notifications/initialized, ping,
// tools/list, tools/call and notifications/cancelled. Any other request gets
// JSON-RPC's "method not found"; other notifications are ignored. Batches
// (arrays) are refused: MCP removed them in 2025-06-18.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_MCP_MCP_SERVER_H_
#define VIETBROWSER_BROWSER_AI_AGENT_MCP_MCP_SERVER_H_

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "base/values.h"

namespace vietbrowser::ai_agent::mcp {

// At most 16 MB per message, line end not counted.
inline constexpr size_t kMaxMessageBytes = 16 * 1024 * 1024;

// JSON-RPC error codes.
inline constexpr int kParseError = -32700;
inline constexpr int kInvalidRequest = -32600;
inline constexpr int kMethodNotFound = -32601;
inline constexpr int kInvalidParams = -32602;
// A server error of this server: a request before initialize, a connection
// the browser does not accept.
inline constexpr int kServerError = -32000;

// The protocol versions this server speaks, oldest first. The last one is
// the newest.
base::span<const std::string_view> SupportedProtocolVersions();

// MCP's version negotiation: the client's version when this server supports
// it, otherwise the newest version this server supports.
std::string_view NegotiateProtocolVersion(std::string_view client_version);

// One item of a tool result's "content".
struct ContentItem {
  enum class Type { kText, kImage };
  Type type = Type::kText;
  // kText: the text.
  std::string text;
  // kImage: the base64 data and the MIME type.
  std::string data;
  std::string mime_type;
};

struct ToolResult {
  ToolResult();
  ToolResult(ToolResult&&);
  ToolResult& operator=(ToolResult&&);
  ~ToolResult();

  static ToolResult Text(std::string text);
  // A refused or failed action: isError is true, and the text is a plain
  // sentence the model can act on. Not a protocol error.
  static ToolResult Error(std::string text);

  std::vector<ContentItem> content;
  bool is_error = false;
};

// A JSON-RPC error response, as one line of JSON. `id` is the request's id,
// or none (null) when it is not known.
std::string ErrorResponse(const base::Value* id,
                          int code,
                          std::string_view message);

// The response to a tools/call that failed, as one line of JSON: one text
// item and "isError": true. For a call that never reached a McpServer.
std::string ToolErrorResponse(const base::Value* id, std::string_view text);

class McpServer {
 public:
  class Delegate {
   public:
    virtual ~Delegate() = default;
    // A message for the client: one line of JSON, without the line end.
    // (Not named SendMessage: Windows defines that name as a macro.)
    virtual void SendToClient(std::string json) = 0;
    // A tools/call of a known tool, with its arguments (an empty dictionary
    // when it gave none). Answered through CompleteToolCall(call_id).
    virtual void OnToolCall(int call_id,
                            std::string_view tool,
                            const base::DictValue& arguments) = 0;
    // notifications/cancelled for a call that has not been answered. The
    // call is answered no more: CompleteToolCall() for it does nothing.
    virtual void OnToolCallCancelled(int call_id) = 0;
  };

  // `server_version` is the browser's version, for "serverInfo".
  McpServer(Delegate& delegate, std::string server_version);
  McpServer(const McpServer&) = delete;
  McpServer& operator=(const McpServer&) = delete;
  ~McpServer();

  // One message, without its line end.
  void HandleMessage(std::string_view line);
  // A message longer than kMaxMessageBytes, which the channel dropped.
  void HandleTooLargeMessage();

  // Answers a tools/call. Does nothing when the call was cancelled or is
  // already answered.
  void CompleteToolCall(int call_id, ToolResult result);

  // The calls not answered yet.
  std::vector<int> PendingCallIds() const;

  // initialize has been answered.
  bool initialized() const { return initialized_; }
  // The version agreed in initialize; empty before it.
  const std::string& protocol_version() const { return protocol_version_; }
  // The client's name and version, from initialize, for the record.
  const std::string& client_name() const { return client_name_; }
  const std::string& client_version() const { return client_version_; }

 private:
  void HandleRequest(const base::Value& id,
                     std::string_view method,
                     const base::DictValue* params);
  void HandleNotification(std::string_view method,
                          const base::DictValue* params);
  void SendResult(const base::Value& id, base::DictValue result);
  void SendError(const base::Value* id, int code, std::string_view message);

  const raw_ref<Delegate> delegate_;
  const std::string server_version_;
  bool initialized_ = false;
  std::string protocol_version_;
  std::string client_name_;
  std::string client_version_;
  int next_call_id_ = 1;
  // The calls not answered yet: the internal id, and the request's id.
  std::map<int, base::Value> pending_calls_;
};

}  // namespace vietbrowser::ai_agent::mcp

#endif  // VIETBROWSER_BROWSER_AI_AGENT_MCP_MCP_SERVER_H_
