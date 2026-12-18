// The `key` tool's presses (add-ai-agent, design D6): "Tab Tab Enter",
// "Control+A", "Shift+ArrowDown". No user interface and no browser state,
// for unit tests; agent_tools.cc sends each press as CDP
// Input.dispatchKeyEvent commands.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_KEY_PRESSES_H_
#define VIETBROWSER_BROWSER_AI_AGENT_KEY_PRESSES_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/types/expected.h"

namespace vietbrowser::ai_agent {

// CDP's modifier bits (Input.dispatchKeyEvent "modifiers").
inline constexpr int kModifierAlt = 1;
inline constexpr int kModifierControl = 2;
inline constexpr int kModifierMeta = 4;
inline constexpr int kModifierShift = 8;

// The most presses one call may send.
inline constexpr size_t kMaxKeyPresses = 50;

// One key, as CDP names it.
struct KeyDefinition {
  // DOM "key", for example "Enter", "a", "A".
  std::string key;
  // DOM "code", for example "Enter", "KeyA".
  std::string code;
  // Windows virtual key code, which Chromium's input uses.
  int key_code = 0;
  // The text the key types, empty for keys that type nothing or when
  // Control, Alt or Meta is held.
  std::string text;
};

struct KeyPress {
  KeyPress();
  KeyPress(const KeyPress&);
  KeyPress& operator=(const KeyPress&);
  ~KeyPress();

  // The modifiers held, in the order given, as their own keys.
  std::vector<KeyDefinition> modifier_keys;
  // The CDP modifier bits of all of them.
  int modifiers = 0;
  KeyDefinition key;
};

// Parses `keys`: presses separated by spaces, each a key name with optional
// modifiers before it, joined by "+" ("Control+Shift+Tab"). Key names are
// single characters (letters, digits, punctuation) or named keys such as
// Enter, Tab, Escape, Backspace, Delete, ArrowUp, Home, PageDown, Space and
// F1 to F12. Modifiers are Control (Ctrl), Shift, Alt and Meta (Command).
// The error is a sentence for the agent.
base::expected<std::vector<KeyPress>, std::string> ParseKeyPresses(
    std::string_view keys);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_KEY_PRESSES_H_
