// The agent's tools (add-ai-agent, design D6), as MCP's tools/list gives
// them, and the server's instructions (design D4). VietBrowser's own names
// and schemas, written from the MCP specification.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_MCP_TOOL_DEFINITIONS_H_
#define VIETBROWSER_BROWSER_AI_AGENT_MCP_TOOL_DEFINITIONS_H_

#include <string_view>

#include "base/containers/span.h"
#include "base/values.h"

namespace vietbrowser::ai_agent::mcp {

// The tools' names, in the order tools/list gives them.
base::span<const std::string_view> ToolNames();

bool IsKnownTool(std::string_view name);

// Whether the tool takes a "tab" (every tool except tabs_list and tab_open).
bool ToolTakesTab(std::string_view name);

// The tools of tools/list: each {name, title, description, inputSchema}.
const base::ListValue& ToolList();

// The text of initialize's "instructions", in English.
std::string_view ServerInstructions();

}  // namespace vietbrowser::ai_agent::mcp

#endif  // VIETBROWSER_BROWSER_AI_AGENT_MCP_TOOL_DEFINITIONS_H_
