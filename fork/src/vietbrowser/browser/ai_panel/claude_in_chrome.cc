// Claude in Chrome in the Tiện ích AI panel (add-ai-agent, design D13). See
// claude_in_chrome.h.

#include "vietbrowser/browser/ai_panel/claude_in_chrome.h"

#include <utility>

#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "chrome/browser/profiles/profile.h"
#include "extensions/browser/extension_registry.h"

namespace vietbrowser::ai_panel {

namespace {

std::string& IdForTesting() {
  static base::NoDestructor<std::string> id;
  return *id;
}

}  // namespace

std::string ClaudeInChromeId() {
  const std::string& for_testing = IdForTesting();
  return for_testing.empty() ? std::string(kClaudeInChromeId) : for_testing;
}

GURL ClaudeInChromeStoreUrl() {
  return GURL(base::StrCat(
      {"https://chromewebstore.google.com/detail/claude/", kClaudeInChromeId}));
}

bool IsClaudeInChromeEnabled(Profile* profile) {
  extensions::ExtensionRegistry* const registry =
      profile ? extensions::ExtensionRegistry::Get(profile) : nullptr;
  return registry && registry->enabled_extensions().Contains(ClaudeInChromeId());
}

ScopedClaudeInChromeIdForTesting::ScopedClaudeInChromeIdForTesting(
    std::string id)
    : previous_(std::exchange(IdForTesting(), std::move(id))) {}

ScopedClaudeInChromeIdForTesting::~ScopedClaudeInChromeIdForTesting() {
  IdForTesting() = std::move(previous_);
}

}  // namespace vietbrowser::ai_panel
