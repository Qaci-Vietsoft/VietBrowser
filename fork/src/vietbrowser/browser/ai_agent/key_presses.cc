// The `key` tool's presses (add-ai-agent, design D6). See key_presses.h.

#include "vietbrowser/browser/ai_agent/key_presses.h"

#include <optional>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"

namespace vietbrowser::ai_agent {

namespace {

struct NamedKey {
  std::string_view name;
  std::string_view key;
  std::string_view code;
  int key_code;
  std::string_view text;
};

// Named keys, matched without regard to case. Aliases point to the same
// DOM key.
constexpr NamedKey kNamedKeys[] = {
    {"Enter", "Enter", "Enter", 13, "\r"},
    {"Return", "Enter", "Enter", 13, "\r"},
    {"Tab", "Tab", "Tab", 9, ""},
    {"Escape", "Escape", "Escape", 27, ""},
    {"Esc", "Escape", "Escape", 27, ""},
    {"Backspace", "Backspace", "Backspace", 8, ""},
    {"Delete", "Delete", "Delete", 46, ""},
    {"Insert", "Insert", "Insert", 45, ""},
    {"Home", "Home", "Home", 36, ""},
    {"End", "End", "End", 35, ""},
    {"PageUp", "PageUp", "PageUp", 33, ""},
    {"PageDown", "PageDown", "PageDown", 34, ""},
    {"ArrowLeft", "ArrowLeft", "ArrowLeft", 37, ""},
    {"Left", "ArrowLeft", "ArrowLeft", 37, ""},
    {"ArrowUp", "ArrowUp", "ArrowUp", 38, ""},
    {"Up", "ArrowUp", "ArrowUp", 38, ""},
    {"ArrowRight", "ArrowRight", "ArrowRight", 39, ""},
    {"Right", "ArrowRight", "ArrowRight", 39, ""},
    {"ArrowDown", "ArrowDown", "ArrowDown", 40, ""},
    {"Down", "ArrowDown", "ArrowDown", 40, ""},
    {"Space", " ", "Space", 32, " "},
};

struct Punctuation {
  char c;
  std::string_view code;
  int key_code;
};

// US layout punctuation, which CDP's key codes assume.
constexpr Punctuation kPunctuation[] = {
    {'-', "Minus", 189},     {'=', "Equal", 187},
    {',', "Comma", 188},     {'.', "Period", 190},
    {'/', "Slash", 191},     {';', "Semicolon", 186},
    {'\'', "Quote", 222},    {'[', "BracketLeft", 219},
    {']', "BracketRight", 221}, {'\\', "Backslash", 220},
    {'`', "Backquote", 192},
};

struct Modifier {
  std::string_view name;
  int bit;
  std::string_view key;
  std::string_view code;
  int key_code;
};

constexpr Modifier kModifiers[] = {
    {"Control", kModifierControl, "Control", "ControlLeft", 17},
    {"Ctrl", kModifierControl, "Control", "ControlLeft", 17},
    {"Shift", kModifierShift, "Shift", "ShiftLeft", 16},
    {"Alt", kModifierAlt, "Alt", "AltLeft", 18},
    {"Meta", kModifierMeta, "Meta", "MetaLeft", 91},
    {"Command", kModifierMeta, "Meta", "MetaLeft", 91},
    {"Cmd", kModifierMeta, "Meta", "MetaLeft", 91},
};

std::optional<KeyDefinition> FindKey(std::string_view name, int modifiers) {
  const bool shift = modifiers & kModifierShift;
  const bool types = !(modifiers &
                       (kModifierControl | kModifierAlt | kModifierMeta));
  for (const NamedKey& named : kNamedKeys) {
    if (base::EqualsCaseInsensitiveASCII(name, named.name)) {
      return KeyDefinition{std::string(named.key), std::string(named.code),
                           named.key_code,
                           types ? std::string(named.text) : std::string()};
    }
  }
  if (name.size() >= 2 && (name[0] == 'F' || name[0] == 'f')) {
    int number = 0;
    if (base::StringToInt(name.substr(1), &number) && number >= 1 &&
        number <= 12) {
      return KeyDefinition{base::StrCat({"F", base::NumberToString(number)}),
                           base::StrCat({"F", base::NumberToString(number)}),
                           111 + number, std::string()};
    }
  }
  if (name.size() != 1) {
    return std::nullopt;
  }
  const char c = name[0];
  if (base::IsAsciiAlpha(c)) {
    const char lower = base::ToLowerASCII(c);
    const char upper = base::ToUpperASCII(c);
    // A capital letter types a capital, as with Shift.
    const bool capital = shift || base::IsAsciiUpper(c);
    const std::string key(1, capital ? upper : lower);
    return KeyDefinition{key, base::StrCat({"Key", std::string(1, upper)}),
                         upper, types ? key : std::string()};
  }
  if (base::IsAsciiDigit(c)) {
    const std::string key(1, c);
    return KeyDefinition{key, base::StrCat({"Digit", key}), c,
                         types ? key : std::string()};
  }
  for (const Punctuation& punctuation : kPunctuation) {
    if (punctuation.c == c) {
      const std::string key(1, c);
      return KeyDefinition{key, std::string(punctuation.code),
                           punctuation.key_code, types ? key : std::string()};
    }
  }
  return std::nullopt;
}

}  // namespace

KeyPress::KeyPress() = default;
KeyPress::KeyPress(const KeyPress&) = default;
KeyPress& KeyPress::operator=(const KeyPress&) = default;
KeyPress::~KeyPress() = default;

base::expected<std::vector<KeyPress>, std::string> ParseKeyPresses(
    std::string_view keys) {
  const std::vector<std::string_view> presses = base::SplitStringPiece(
      keys, " \t\n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (presses.empty()) {
    return base::unexpected("keys is empty: give keys such as \"Enter\".");
  }
  if (presses.size() > kMaxKeyPresses) {
    return base::unexpected(base::StrCat(
        {"too many keys: at most ", base::NumberToString(kMaxKeyPresses),
         " presses in one call."}));
  }
  std::vector<KeyPress> result;
  for (std::string_view press : presses) {
    // "+" alone, or at the end after a modifier, is the plus key, which
    // this list does not offer: it splits into empty parts and fails below.
    const std::vector<std::string_view> parts = base::SplitStringPiece(
        press, "+", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
    KeyPress key_press;
    bool valid = true;
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
      const Modifier* found = nullptr;
      for (const Modifier& modifier : kModifiers) {
        if (base::EqualsCaseInsensitiveASCII(parts[i], modifier.name)) {
          found = &modifier;
        }
      }
      if (!found) {
        valid = false;
        break;
      }
      if (key_press.modifiers & found->bit) {
        continue;
      }
      key_press.modifiers |= found->bit;
      key_press.modifier_keys.push_back(
          KeyDefinition{std::string(found->key), std::string(found->code),
                        found->key_code, std::string()});
    }
    std::optional<KeyDefinition> key;
    if (valid) {
      key = FindKey(parts.back(), key_press.modifiers);
    }
    if (!key) {
      return base::unexpected(base::StrCat(
          {"unknown key \"", press,
           "\": use names such as Enter, Tab, Escape, Backspace, ArrowDown, "
           "PageDown, Space, F5, single characters, and modifiers such as "
           "Control+A."}));
    }
    key_press.key = *std::move(key);
    result.push_back(std::move(key_press));
  }
  return result;
}

}  // namespace vietbrowser::ai_agent
