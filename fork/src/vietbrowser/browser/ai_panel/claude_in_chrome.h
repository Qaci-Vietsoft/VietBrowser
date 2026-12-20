// Claude in Chrome, Anthropic's extension, in the agent section of the
// Tiện ích AI panel (add-ai-agent, design D13). VietBrowser links to it and
// opens it; it does not ship, install, configure or read it.

#ifndef VIETBROWSER_BROWSER_AI_PANEL_CLAUDE_IN_CHROME_H_
#define VIETBROWSER_BROWSER_AI_PANEL_CLAUDE_IN_CHROME_H_

#include <string>

#include "url/gurl.h"

class Profile;

namespace vietbrowser::ai_panel {

// The extension's ID in the Chrome Web Store.
inline constexpr char kClaudeInChromeId[] = "fcoeoabgfenejglbffodgkkbkcdhcgfn";

// The ID the panel looks for: kClaudeInChromeId, or a test extension's.
std::string ClaudeInChromeId();

// The extension's page in the Chrome Web Store, always the real extension's.
GURL ClaudeInChromeStoreUrl();

// Whether the extension is installed and turned on in `profile`. An
// extension that is turned off or blocked is not.
bool IsClaudeInChromeEnabled(Profile* profile);

// Replaces the ID that the panel looks for while it lives, for tests that
// load a local extension in its place.
class ScopedClaudeInChromeIdForTesting {
 public:
  explicit ScopedClaudeInChromeIdForTesting(std::string id);
  ScopedClaudeInChromeIdForTesting(const ScopedClaudeInChromeIdForTesting&) =
      delete;
  ScopedClaudeInChromeIdForTesting& operator=(
      const ScopedClaudeInChromeIdForTesting&) = delete;
  ~ScopedClaudeInChromeIdForTesting();

 private:
  std::string previous_;
};

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_CLAUDE_IN_CHROME_H_
