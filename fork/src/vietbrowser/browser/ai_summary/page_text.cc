// The text of the page a summary is asked for (add-ai-page-summary, design
// D6). See page_text.h.

#include "vietbrowser/browser/ai_summary/page_text.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/string_util.h"
#include "components/optimization_guide/content/browser/page_content_proto_provider.h"
#include "components/optimization_guide/proto/features/common_quality_data.pb.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/mojom/content_extraction/ai_page_content.mojom.h"

namespace vietbrowser::ai_summary {

namespace {

namespace proto = optimization_guide::proto;

// True for a field Chromium treats as a password: an <input type=password>,
// one that was a password field before a page script changed its type (the
// "show password" buttons), and fields masked like passwords by CSS or script.
bool IsPasswordLike(const proto::ContentAttributes& attributes) {
  switch (attributes.redaction_decision()) {
    case proto::REDACTION_DECISION_UNREDACTED_EMPTY_PASSWORD:
    case proto::REDACTION_DECISION_REDACTED_HAS_BEEN_PASSWORD:
    case proto::REDACTION_DECISION_UNREDACTED_EMPTY_CUSTOM_PASSWORD:
    case proto::REDACTION_DECISION_REDACTED_CUSTOM_PASSWORD_CSS:
    case proto::REDACTION_DECISION_REDACTED_CUSTOM_PASSWORD_JS:
      return true;
    default:
      break;
  }
  return attributes.has_form_control_data() &&
         attributes.form_control_data().form_control_type() ==
             proto::FORM_CONTROL_TYPE_INPUT_PASSWORD;
}

// Characters that can end a word or a sentence, and start one. Bytes from
// 0x80 are parts of non-ASCII letters (Vietnamese letters among them).
bool EndsWord(char c) {
  return base::IsAsciiAlphaNumeric(c) ||
         static_cast<unsigned char>(c) >= 0x80 ||
         std::string_view(".!?:;,)]\"'").find(c) != std::string_view::npos;
}

bool StartsWord(char c) {
  return base::IsAsciiAlphaNumeric(c) ||
         static_cast<unsigned char>(c) >= 0x80 ||
         std::string_view("([\"'").find(c) != std::string_view::npos;
}

// Assembles lines of text from the pieces of the page in document order.
//
// The extraction keeps no node for a plain <div>: the text of two <div>s in a
// row arrives as two text pieces with no space between them. Within a line,
// a piece is therefore joined to the previous one with a space when the page
// has one between them, or when the previous piece ends a word and the next
// one starts a word. Punctuation after an emphasized word ("<b>Hà Nội</b>,")
// is joined without a space.
class TextBuilder {
 public:
  void AddText(std::string_view piece) {
    const bool leading_space =
        !piece.empty() && base::IsAsciiWhitespace(piece.front());
    const bool trailing_space =
        !piece.empty() && base::IsAsciiWhitespace(piece.back());
    std::string words;
    words.reserve(piece.size());
    bool in_space = false;
    for (char c : piece) {
      if (base::IsAsciiWhitespace(c)) {
        in_space = true;
        continue;
      }
      if (in_space && !words.empty()) {
        words.push_back(' ');
      }
      in_space = false;
      words.push_back(c);
    }
    if (words.empty()) {
      pending_space_ = pending_space_ || leading_space;
      return;
    }
    if (!line_.empty() && line_.back() != '\t') {
      if (pending_space_ || leading_space ||
          (EndsWord(line_.back()) && StartsWord(words.front()))) {
        line_.push_back(' ');
      }
    }
    line_.append(words);
    pending_space_ = trailing_space;
  }

  void StartCell() {
    TrimLine();
    if (!line_.empty()) {
      line_.push_back('\t');
    }
    pending_space_ = false;
  }

  void EndBlock() {
    TrimLine();
    if (!line_.empty()) {
      if (!text_.empty()) {
        text_.push_back('\n');
      }
      text_.append(line_);
      line_.clear();
    }
    pending_space_ = false;
  }

  std::string Finish() {
    EndBlock();
    return std::move(text_);
  }

 private:
  void TrimLine() {
    while (!line_.empty() && base::IsAsciiWhitespace(line_.back())) {
      line_.pop_back();
    }
  }

  std::string text_;
  std::string line_;
  bool pending_space_ = false;
};

// Number of Unicode code points in valid UTF-8 `text`.
size_t CountChars(std::string_view text) {
  size_t count = 0;
  for (char c : text) {
    if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
      ++count;
    }
  }
  return count;
}

// Byte offset of the character `index` of valid UTF-8 `text`, or its size.
size_t ByteOffsetOfChar(std::string_view text, size_t index) {
  size_t count = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
      if (count == index) {
        return i;
      }
      ++count;
    }
  }
  return text.size();
}

// True when `text` ends with the end of a sentence: ".", "!", "?" or an
// ellipsis, possibly followed by closing quotes or brackets.
bool EndsSentence(std::string_view text) {
  static constexpr std::string_view kClosers[] = {
      "\"", "'", ")", "]", "\xE2\x80\x9D" /* ” */, "\xE2\x80\x99" /* ’ */};
  bool stripped = true;
  while (stripped && !text.empty()) {
    stripped = false;
    for (std::string_view closer : kClosers) {
      if (text.ends_with(closer)) {
        text.remove_suffix(closer.size());
        stripped = true;
        break;
      }
    }
  }
  return text.ends_with(".") || text.ends_with("!") || text.ends_with("?") ||
         text.ends_with("\xE2\x80\xA6" /* … */);
}

void OnPageContent(base::OnceCallback<void(std::optional<PageText>)> done,
                   optimization_guide::AIPageContentResultOrError result) {
  if (!result.has_value()) {
    std::move(done).Run(std::nullopt);
    return;
  }
  PageText page = PageTextFromContent(result->proto);
  // Boxes the page's renderers marked for redaction: filled password fields
  // (and fields masked like them), in every frame.
  if (!result->visible_bounding_boxes_for_redaction.empty()) {
    page.has_password_field = true;
  }
  std::move(done).Run(std::move(page));
}

}  // namespace

PageText PageTextFromContent(const proto::AnnotatedPageContent& content) {
  PageText page;
  if (content.has_main_frame_data()) {
    page.title = content.main_frame_data().title();
  }
  if (!content.has_root_node()) {
    return page;
  }

  // An explicit stack rather than recursion: the tree is as deep as the
  // page's own markup.
  struct Step {
    raw_ptr<const proto::ContentNode> node;
    bool end_of_block;
  };
  TextBuilder builder;
  std::vector<Step> stack = {{&content.root_node(), false}};
  while (!stack.empty()) {
    const Step step = stack.back();
    stack.pop_back();
    if (step.end_of_block) {
      builder.EndBlock();
      continue;
    }
    const proto::ContentAttributes& attributes =
        step.node->content_attributes();
    if (IsPasswordLike(attributes)) {
      page.has_password_field = true;
    }
    switch (attributes.attribute_type()) {
      case proto::CONTENT_ATTRIBUTE_TEXT:
        builder.AddText(attributes.text_data().text_content());
        continue;
      case proto::CONTENT_ATTRIBUTE_FORM_CONTROL:
      case proto::CONTENT_ATTRIBUTE_IMAGE:
      case proto::CONTENT_ATTRIBUTE_CANVAS:
      case proto::CONTENT_ATTRIBUTE_VIDEO:
        // A field's value, a list's options and a button's label are never
        // collected; neither are image captions or media.
        continue;
      case proto::CONTENT_ATTRIBUTE_ANCHOR:
        break;
      case proto::CONTENT_ATTRIBUTE_TABLE_CELL:
        builder.StartCell();
        break;
      default:
        // The root, frames, containers, headings, paragraphs, lists, list
        // items, forms, tables and table rows: a line of their own.
        builder.EndBlock();
        stack.push_back({step.node, true});
        break;
    }
    const auto& children = step.node->children_nodes();
    for (auto it = children.rbegin(); it != children.rend(); ++it) {
      stack.push_back({&*it, false});
    }
  }
  page.text = builder.Finish();
  return page;
}

CutTextResult CutText(std::string_view text, size_t max_chars) {
  if (CountChars(text) <= max_chars) {
    return {std::string(text), false};
  }
  // `limit` is a character boundary before the end of `text`: keeping
  // text[0, limit) keeps exactly `max_chars` characters.
  const size_t limit = ByteOffsetOfChar(text, max_chars);
  size_t sentence_end = 0;
  size_t last_space = 0;
  for (size_t p = limit; p > 0; --p) {
    const char c = text[p];
    if (!base::IsAsciiWhitespace(c)) {
      continue;
    }
    if (last_space == 0) {
      last_space = p;
    }
    if (c == '\n' || EndsSentence(text.substr(0, p))) {
      sentence_end = p;
      break;
    }
  }
  size_t cut = limit;
  if (sentence_end >= limit / 2 && sentence_end > 0) {
    cut = sentence_end;
  } else if (last_space >= limit / 2 && last_space > 0) {
    cut = last_space;
  }
  return {std::string(base::TrimWhitespaceASCII(text.substr(0, cut),
                                                base::TRIM_TRAILING)),
          true};
}

void ExtractPageText(content::WebContents& web_contents,
                     base::OnceCallback<void(std::optional<PageText>)> done) {
  // All frames, on the critical path: the user is waiting for the panel.
  blink::mojom::AIPageContentOptionsPtr options =
      optimization_guide::DefaultAIPageContentOptions(
          /*on_critical_path=*/true);
  // Ask the renderers to report filled password fields too.
  options->include_passwords_for_redaction = true;
  optimization_guide::GetAIPageContent(
      &web_contents, std::move(options),
      base::BindOnce(&OnPageContent, std::move(done)));
}

}  // namespace vietbrowser::ai_summary
