#include "vietbrowser/browser/omnibox/vietnamese_retype.h"

#include <string_view>

namespace vietbrowser {

namespace {

// Each base letter, then every form of it in the Vietnamese alphabet.
struct LetterForms {
  char16_t base;
  std::u16string_view forms;
};

constexpr LetterForms kLetterForms[] = {
    {u'a', u"aàáảãạăằắẳẵặâầấẩẫậ"},
    {u'A', u"AÀÁẢÃẠĂẰẮẲẴẶÂẦẤẨẪẬ"},
    {u'e', u"eèéẻẽẹêềếểễệ"},
    {u'E', u"EÈÉẺẼẸÊỀẾỂỄỆ"},
    {u'i', u"iìíỉĩị"},
    {u'I', u"IÌÍỈĨỊ"},
    {u'o', u"oòóỏõọôồốổỗộơờớởỡợ"},
    {u'O', u"OÒÓỎÕỌÔỒỐỔỖỘƠỜỚỞỠỢ"},
    {u'u', u"uùúủũụưừứửữự"},
    {u'U', u"UÙÚỦŨỤƯỪỨỬỮỰ"},
    {u'y', u"yỳýỷỹỵ"},
    {u'Y', u"YỲÝỶỸỴ"},
    {u'd', u"dđ"},
    {u'D', u"DĐ"},
};

}  // namespace

char16_t VietnameseBaseLetter(char16_t letter) {
  for (const LetterForms& entry : kLetterForms) {
    if (entry.forms.find(letter) != std::u16string_view::npos) {
      return entry.base;
    }
  }
  return 0;
}

bool IsVietnameseRetypeOf(char16_t before, char16_t inserted) {
  const char16_t base = VietnameseBaseLetter(before);
  return before != inserted && base != 0 &&
         base == VietnameseBaseLetter(inserted);
}

RetypeAfterAutocompletion::RetypeAfterAutocompletion() = default;
RetypeAfterAutocompletion::~RetypeAfterAutocompletion() = default;

void RetypeAfterAutocompletion::OnKeyPressed(ui::KeyboardCode key,
                                             const std::u16string& text,
                                             const gfx::Range& selection,
                                             bool autocompletion_selected) {
  switch (key) {
    case ui::VKEY_BACK:
      OnBackspace(text, selection, autocompletion_selected);
      return;
    case ui::VKEY_LEFT:
    case ui::VKEY_RIGHT:
    case ui::VKEY_UP:
    case ui::VKEY_DOWN:
    case ui::VKEY_HOME:
    case ui::VKEY_END:
    case ui::VKEY_PRIOR:
    case ui::VKEY_NEXT:
    case ui::VKEY_DELETE:
    case ui::VKEY_INSERT:
    case ui::VKEY_RETURN:
    case ui::VKEY_ESCAPE:
    case ui::VKEY_TAB:
      Reset();
      return;
    default:
      return;
  }
}

void RetypeAfterAutocompletion::OnBackspace(const std::u16string& text,
                                            const gfx::Range& selection,
                                            bool autocompletion_selected) {
  if (autocompletion_selected && !selection.is_empty() &&
      selection.GetMax() == text.size()) {
    text_after_backspace_ = text.substr(0, selection.GetMin());
  }
  // Otherwise this is one of the tool's later Backspaces (or the user's), and
  // a noted Backspace stays noted: RangeToReplace checks that only deletions
  // at the end happened since.
}

std::optional<gfx::Range> RetypeAfterAutocompletion::RangeToReplace(
    const std::u16string& text,
    const gfx::Range& selection,
    char16_t inserted) {
  if (!text_after_backspace_) {
    return std::nullopt;
  }
  const std::u16string noted = std::move(*text_after_backspace_);
  text_after_backspace_.reset();
  // The caret is at the end, nothing is selected, and the text is what the
  // Backspace left, or that with more characters deleted from its end.
  if (text.empty() || !selection.is_empty() ||
      selection.start() != text.size() || text.size() > noted.size() ||
      !std::u16string_view(noted).starts_with(text)) {
    return std::nullopt;
  }
  if (!IsVietnameseRetypeOf(text.back(), inserted)) {
    return std::nullopt;
  }
  return gfx::Range(text.size() - 1, text.size());
}

void RetypeAfterAutocompletion::Reset() {
  text_after_backspace_.reset();
}

}  // namespace vietbrowser
