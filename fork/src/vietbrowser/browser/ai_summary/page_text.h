// The text of the page a summary is asked for (add-ai-page-summary, design
// D6).
//
// The browser asks the page's renderers for Chromium's annotated page content
// (optimization_guide::GetAIPageContent(), the open-source extraction that
// needs no Google library) and turns it into plain text:
// - text in document order, each heading, paragraph, list item, table row and
//   other block on a line of its own, table cells separated by tabs;
// - no form control: the values typed in fields, the options of lists and the
//   labels of buttons are never collected;
// - no address: links, images and frames give only their visible text.
//
// It also reports whether the page shows a password field, in which case the
// feature sends nothing (spec `ai-page-summary`, "Not offered where the page
// may be private").

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_PAGE_TEXT_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_PAGE_TEXT_H_

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "base/functional/callback_forward.h"

namespace content {
class WebContents;
}

namespace optimization_guide::proto {
class AnnotatedPageContent;
}

namespace vietbrowser::ai_summary {

struct PageText {
  // The document's own title, empty when it has none. Never the address,
  // which WebContents::GetTitle() falls back to.
  std::string title;
  // The whole text, lines separated by "\n". Not cut: see CutText().
  std::string text;
  // True when the page, or one of its frames, shows a password field, filled
  // or not, or a field Chromium hides as it hides passwords.
  bool has_password_field = false;
};

// Builds the page text from an extraction result. Exposed for unit tests;
// ExtractPageText() is the entry point.
PageText PageTextFromContent(
    const optimization_guide::proto::AnnotatedPageContent& content);

struct CutTextResult {
  std::string text;
  // True when `text` is shorter than the text given.
  bool truncated = false;
};

// Returns `text` when it has at most `max_chars` characters (Unicode code
// points, as the gateway counts them). Otherwise returns its beginning, cut at
// the last line end or sentence end within the limit, and sets `truncated`.
// When the last such end is in the first half of the limit, it cuts at the
// last space instead, and when there is none, at the limit itself.
CutTextResult CutText(std::string_view text, size_t max_chars);

// Extracts the text of the primary page of `web_contents`, with all its
// frames. `done` runs with no value when the page cannot be read: no live
// renderer, a renderer that crashed, or a navigation during the extraction.
void ExtractPageText(content::WebContents& web_contents,
                     base::OnceCallback<void(std::optional<PageText>)> done);

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_PAGE_TEXT_H_
