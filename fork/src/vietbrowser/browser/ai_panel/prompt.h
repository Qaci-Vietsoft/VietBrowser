// The prompt a quick action sends to the chosen provider (add-ai-side-panel,
// design D6; spec ai-side-panel, "Summarize this page", "Ask about the
// selected text" and "Provider without a prompt address").
//
// A pure function of its inputs, for unit tests: the panel gives it the
// words in the interface language, the page's title, address and text (or
// the selection), and the provider.

#ifndef VIETBROWSER_BROWSER_AI_PANEL_PROMPT_H_
#define VIETBROWSER_BROWSER_AI_PANEL_PROMPT_H_

#include <cstddef>
#include <string>
#include <string_view>

#include "url/gurl.h"

namespace vietbrowser::ai_panel {

struct Provider;

// The longest title sent, in characters (Unicode code points).
inline constexpr size_t kMaxTitleChars = 200;
// The longest text copied for a provider without a prompt address, in
// characters.
inline constexpr size_t kMaxClipboardTextChars = 20000;

// The words of a prompt, in the interface language.
struct PromptWords {
  // What to do: "Summarize this web page in English and list its main
  // points."
  std::string instruction;
  // "Title: $1".
  std::string title_line;
  // "Address: $1".
  std::string address_line;
  // The line before the text, which says that the text comes from the page.
  std::string text_label;
};

struct PromptRequest {
  PromptWords words;
  std::string title;
  GURL page_url;
  // The page's text, or the selected text.
  std::string text;
};

struct BuiltPrompt {
  std::string prompt;
  // The provider's prompt address with the prompt; empty for a provider
  // without one.
  GURL url;
  // True when the text was cut to fit.
  bool truncated = false;
};

// The page's address as a prompt shows it: no user name or password, no
// query and no fragment, which may hold session tokens and search words.
std::string AddressForPrompt(const GURL& url);

// Builds the prompt for `provider`. With a prompt address, the text is cut
// so that the address is at most provider.max_prompt_url_bytes long; without
// one, to kMaxClipboardTextChars. A cut text ends at a word boundary when
// one is in its second half, and is followed by "…". The title is cut to
// kMaxTitleChars.
BuiltPrompt BuildPrompt(const Provider& provider, const PromptRequest& request);

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_PROMPT_H_
