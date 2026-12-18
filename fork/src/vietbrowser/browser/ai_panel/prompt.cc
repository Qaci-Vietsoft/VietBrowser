// The prompt a quick action sends (add-ai-side-panel, design D6). See
// prompt.h.

#include "vietbrowser/browser/ai_panel/prompt.h"

#include <vector>

#include "base/strings/escape.h"
#include "base/strings/string_util.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"

namespace vietbrowser::ai_panel {

namespace {

constexpr char kPromptPlaceholder[] = "{prompt}";
constexpr char kEllipsis[] = "…";

bool IsCodePointStart(char c) {
  return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
}

// The byte offsets where the code points of `text` start, and its size.
std::vector<size_t> CodePointOffsets(std::string_view text) {
  std::vector<size_t> offsets;
  for (size_t i = 0; i < text.size(); ++i) {
    if (IsCodePointStart(text[i])) {
      offsets.push_back(i);
    }
  }
  offsets.push_back(text.size());
  return offsets;
}

// The first `max_chars` code points of `text`.
std::string_view FirstChars(std::string_view text, size_t max_chars) {
  const std::vector<size_t> offsets = CodePointOffsets(text);
  return max_chars + 1 >= offsets.size() ? text
                                         : text.substr(0, offsets[max_chars]);
}

// Moves a cut at byte `cut` of `text` back to the last space, tab or line
// end at or after half of it, if any.
size_t AtWordBoundary(std::string_view text, size_t cut) {
  for (size_t i = cut; i > cut / 2; --i) {
    const char c = text[i - 1];
    if (c == ' ' || c == '\n' || c == '\t') {
      return i - 1;
    }
  }
  return cut;
}

std::string Compose(const PromptWords& words,
                    std::string_view title,
                    std::string_view address,
                    std::string_view text) {
  std::string prompt = words.instruction;
  prompt += "\n\n";
  prompt += base::ReplaceStringPlaceholders(words.title_line,
                                            {std::string(title)}, nullptr);
  prompt += "\n";
  prompt += base::ReplaceStringPlaceholders(words.address_line,
                                            {std::string(address)}, nullptr);
  prompt += "\n\n";
  prompt += words.text_label;
  prompt += "\n";
  prompt += text;
  return prompt;
}

std::string PromptUrl(const Provider& provider, std::string_view prompt) {
  std::string url = provider.prompt_url;
  const size_t at = url.find(kPromptPlaceholder);
  url.replace(at, sizeof(kPromptPlaceholder) - 1,
              base::EscapeQueryParamValue(prompt, /*use_plus=*/false));
  return url;
}

}  // namespace

std::string AddressForPrompt(const GURL& url) {
  if (!url.is_valid()) {
    return std::string();
  }
  GURL::Replacements remove;
  remove.ClearUsername();
  remove.ClearPassword();
  remove.ClearQuery();
  remove.ClearRef();
  return url.ReplaceComponents(remove).spec();
}

BuiltPrompt BuildPrompt(const Provider& provider,
                        const PromptRequest& request) {
  const std::string title(FirstChars(request.title, kMaxTitleChars));
  const std::string address = AddressForPrompt(request.page_url);
  const std::string_view text = request.text;
  BuiltPrompt built;

  if (!provider.has_prompt_url()) {
    const std::string_view first = FirstChars(text, kMaxClipboardTextChars);
    built.truncated = first.size() < text.size();
    built.prompt = Compose(
        request.words, title, address,
        built.truncated
            ? std::string(text.substr(0, AtWordBoundary(text, first.size()))) +
                  kEllipsis
            : std::string(text));
    return built;
  }

  auto fits = [&](std::string_view cut_text, bool cut) {
    std::string prompt = Compose(
        request.words, title, address,
        cut ? std::string(cut_text) + kEllipsis : std::string(cut_text));
    return PromptUrl(provider, prompt).size() <= provider.max_prompt_url_bytes;
  };

  size_t cut = text.size();
  if (!fits(text, false)) {
    built.truncated = true;
    // The longest beginning, in whole code points, whose address fits. The
    // address grows with the text, so a binary search finds it.
    const std::vector<size_t> offsets = CodePointOffsets(text);
    size_t low = 0;
    size_t high = offsets.size() - 1;
    while (low < high) {
      const size_t middle = (low + high + 1) / 2;
      if (fits(text.substr(0, offsets[middle]), true)) {
        low = middle;
      } else {
        high = middle - 1;
      }
    }
    // A shorter cut fits too.
    cut = AtWordBoundary(text, offsets[low]);
  }
  built.prompt =
      Compose(request.words, title, address,
              built.truncated ? std::string(text.substr(0, cut)) + kEllipsis
                              : std::string(text));
  built.url = GURL(PromptUrl(provider, built.prompt));
  return built;
}

}  // namespace vietbrowser::ai_panel
