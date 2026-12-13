// Vietnamese typed with a "backspace and retype" input tool, in a text field
// that shows inline autocompletion as selected text (establish-chromium-fork,
// task 4.5, design D6).
//
// Unikey and EVKey on Windows, ibus-bamboo in some of its modes on Linux,
// OpenKey and others do not compose text: when a key changes a letter that is
// already typed, they send Backspace for it, then the new letter. Typing
// "vieet" gives "v", "i", "e", Backspace, "ê", "t".
//
// The address bar shows inline autocompletion as selected text after the
// caret: "vie|tnamnet.vn". A Backspace there deletes the selection, the
// autocompletion, and not the "e" the tool meant to delete, so the tool's
// "ê" lands after the "e": "vieê". Every later Backspace of the tool is one
// short too.
//
// RetypeAfterAutocompletion repairs this. It notes a Backspace that deleted
// only the inline autocompletion. If the next character inserted is the
// character before the caret with other Vietnamese marks (e -> ê, ê -> ệ,
// a -> à, d -> đ, or back), with only Backspaces in between, that character
// replaces the one before the caret: that is the deletion the first
// Backspace was meant for.
//
// A user's own Backspace that removes a suggestion still removes only the
// suggestion. The repair could misread one case: a user who removes a
// suggestion with Backspace, then types, without an input tool, the same
// letter with other marks. Few Vietnamese words have such a pair ("goòng",
// "soóc"), and typing them with a tool is repaired correctly, since the
// tool's Backspace was meant for the first letter.

#ifndef VIETBROWSER_BROWSER_OMNIBOX_VIETNAMESE_RETYPE_H_
#define VIETBROWSER_BROWSER_OMNIBOX_VIETNAMESE_RETYPE_H_

#include <optional>
#include <string>

#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/range/range.h"

namespace vietbrowser {

// The letter without Vietnamese marks (tone, circumflex, breve, horn, the
// stroke of đ), in the same case: 'ệ' -> 'e', 'Đ' -> 'D', 'a' -> 'a'. 0 for
// characters that are not letters of the Vietnamese alphabet.
char16_t VietnameseBaseLetter(char16_t letter);

// True if `inserted` is `before` with other Vietnamese marks.
bool IsVietnameseRetypeOf(char16_t before, char16_t inserted);

class RetypeAfterAutocompletion {
 public:
  RetypeAfterAutocompletion();
  RetypeAfterAutocompletion(const RetypeAfterAutocompletion&) = delete;
  RetypeAfterAutocompletion& operator=(const RetypeAfterAutocompletion&) =
      delete;
  ~RetypeAfterAutocompletion();

  // Call for each key press, before the field handles it, with the field's
  // text and selection. `autocompletion_selected` is true when `selection`
  // is the inline autocompletion at the end of `text`. A Backspace is passed
  // to OnBackspace; a key that moves the caret, deletes forwards or leaves
  // the field ends the repair; other keys (letters, the tools' own keys,
  // modifiers) change nothing.
  void OnKeyPressed(ui::KeyboardCode key,
                    const std::u16string& text,
                    const gfx::Range& selection,
                    bool autocompletion_selected);

  // Call before a Backspace key is handled.
  void OnBackspace(const std::u16string& text,
                   const gfx::Range& selection,
                   bool autocompletion_selected);

  // Call before `inserted` is inserted into `text` at `selection`. Returns the
  // range to select first, so that `inserted` replaces it, or nothing. Every
  // call ends the repair: only the first insertion after the Backspace is
  // considered.
  std::optional<gfx::Range> RangeToReplace(const std::u16string& text,
                                           const gfx::Range& selection,
                                           char16_t inserted);

  void Reset();

 private:
  // The text left by the Backspace that deleted only the autocompletion.
  std::optional<std::u16string> text_after_backspace_;
};

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_OMNIBOX_VIETNAMESE_RETYPE_H_
