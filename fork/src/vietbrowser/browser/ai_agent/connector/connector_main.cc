// vietbrowser-agent-mcp: the connector between an MCP client and VietBrowser
// (add-ai-agent, design D3). See connector.h.

#include "base/at_exit.h"
#include "base/command_line.h"
#include "vietbrowser/browser/ai_agent/connector/connector.h"

int main(int argc, char** argv) {
  base::AtExitManager at_exit;
  base::CommandLine::Init(argc, argv);
  return vietbrowser::ai_agent::connector::Run(
      *base::CommandLine::ForCurrentProcess());
}
