#include "vietbrowser/browser/omnibox/vietnamese_retype.h"

#include <string>

#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser {
namespace {

TEST(VietnameseRetypeTest, BaseLetter) {
  EXPECT_EQ(VietnameseBaseLetter(u'ệ'), u'e');
  EXPECT_EQ(VietnameseBaseLetter(u'Ệ'), u'E');
  EXPECT_EQ(VietnameseBaseLetter(u'đ'), u'd');
  EXPECT_EQ(VietnameseBaseLetter(u'Đ'), u'D');
  EXPECT_EQ(VietnameseBaseLetter(u'ợ'), u'o');
  EXPECT_EQ(VietnameseBaseLetter(u'ữ'), u'u');
  EXPECT_EQ(VietnameseBaseLetter(u'ỹ'), u'y');
  EXPECT_EQ(VietnameseBaseLetter(u'a'), u'a');
  EXPECT_EQ(VietnameseBaseLetter(u'n'), 0);
  EXPECT_EQ(VietnameseBaseLetter(u'.'), 0);
  EXPECT_EQ(VietnameseBaseLetter(u'ñ'), 0);
}

// Every letter of the alphabet with marks, in each case: 17 forms of a, 11 of
// e, 5 of i, 17 of o, 11 of u, 5 of y, and đ.
TEST(VietnameseRetypeTest, EveryMarkedLetterHasItsBase) {
  const std::u16string lower =
      u"àáảãạăằắẳẵặâầấẩẫậèéẻẽẹêềếểễệìíỉĩịòóỏõọôồốổỗộơờớởỡợ"
      u"ùúủũụưừứửữựỳýỷỹỵđ";
  const std::u16string upper =
      u"ÀÁẢÃẠĂẰẮẲẴẶÂẦẤẨẪẬÈÉẺẼẸÊỀẾỂỄỆÌÍỈĨỊÒÓỎÕỌÔỒỐỔỖỘƠỜỚỞỠỢ"
      u"ÙÚỦŨỤƯỪỨỬỮỰỲÝỶỸỴĐ";
  EXPECT_EQ(lower.size(), 67u);
  EXPECT_EQ(upper.size(), 67u);
  for (char16_t letter : lower) {
    EXPECT_NE(VietnameseBaseLetter(letter), 0) << static_cast<int>(letter);
  }
  for (char16_t letter : upper) {
    EXPECT_NE(VietnameseBaseLetter(letter), 0) << static_cast<int>(letter);
  }
}

TEST(VietnameseRetypeTest, RetypeOf) {
  EXPECT_TRUE(IsVietnameseRetypeOf(u'e', u'ê'));   // ee
  EXPECT_TRUE(IsVietnameseRetypeOf(u'ê', u'ệ'));   // j
  EXPECT_TRUE(IsVietnameseRetypeOf(u'a', u'à'));   // f
  EXPECT_TRUE(IsVietnameseRetypeOf(u'd', u'đ'));   // dd
  EXPECT_TRUE(IsVietnameseRetypeOf(u'u', u'ư'));   // w
  EXPECT_TRUE(IsVietnameseRetypeOf(u'ê', u'e'));   // undo: eee
  EXPECT_FALSE(IsVietnameseRetypeOf(u'e', u'e'));  // the same letter
  EXPECT_FALSE(IsVietnameseRetypeOf(u'é', u'é'));  // "créé"
  EXPECT_FALSE(IsVietnameseRetypeOf(u'i', u'ê'));  // another letter
  EXPECT_FALSE(IsVietnameseRetypeOf(u'e', u'Ê'));  // another case
  EXPECT_FALSE(IsVietnameseRetypeOf(u'n', u'ñ'));  // not Vietnamese
}

// "vie|tnamnet.vn", then the tool's Backspace and "ê".
TEST(VietnameseRetypeTest, BackspaceThatRemovedTheAutocompletion) {
  RetypeAfterAutocompletion retype;
  retype.OnBackspace(u"vietnamnet.vn", gfx::Range(13, 3), true);
  EXPECT_EQ(retype.RangeToReplace(u"vie", gfx::Range(3), u'ê'),
            gfx::Range(2, 3));
  // Only the first insertion is considered.
  EXPECT_EQ(retype.RangeToReplace(u"viê", gfx::Range(3), u'ệ'), std::nullopt);
}

// "hoa|nhap.vn", then the tool's two Backspaces and "òa" (old tone
// placement: the tone goes on the "o", so "oa" is retyped).
TEST(VietnameseRetypeTest, MoreBackspacesBeforeTheRetype) {
  RetypeAfterAutocompletion retype;
  retype.OnBackspace(u"hoanhap.vn", gfx::Range(10, 3), true);
  retype.OnBackspace(u"hoa", gfx::Range(3), false);
  EXPECT_EQ(retype.RangeToReplace(u"ho", gfx::Range(2), u'ò'),
            gfx::Range(1, 2));
}

// The user removes the suggestion with Backspace, then types on with the
// tool: its Backspace deletes the "e", and "ê" follows "i".
TEST(VietnameseRetypeTest, UsersOwnBackspaceThenTheTool) {
  RetypeAfterAutocompletion retype;
  retype.OnBackspace(u"vietnamnet.vn", gfx::Range(13, 3), true);
  retype.OnBackspace(u"vie", gfx::Range(3), false);
  EXPECT_EQ(retype.RangeToReplace(u"vi", gfx::Range(2), u'ê'), std::nullopt);
}

// Key presses: Backspace notes, keys that move the caret end the repair,
// other keys (the letter key itself, Shift, the tools' keys) do not.
TEST(VietnameseRetypeTest, KeyPresses) {
  RetypeAfterAutocompletion retype;
  retype.OnKeyPressed(ui::VKEY_BACK, u"vietnamnet.vn", gfx::Range(13, 3),
                      true);
  retype.OnKeyPressed(ui::VKEY_SHIFT, u"vie", gfx::Range(3), false);
  retype.OnKeyPressed(ui::VKEY_PACKET, u"vie", gfx::Range(3), false);
  retype.OnKeyPressed(ui::VKEY_PROCESSKEY, u"vie", gfx::Range(3), false);
  retype.OnKeyPressed(ui::VKEY_E, u"vie", gfx::Range(3), false);
  EXPECT_EQ(retype.RangeToReplace(u"vie", gfx::Range(3), u'ê'),
            gfx::Range(2, 3));

  for (const ui::KeyboardCode key :
       {ui::VKEY_LEFT, ui::VKEY_RIGHT, ui::VKEY_HOME, ui::VKEY_END,
        ui::VKEY_DELETE, ui::VKEY_RETURN, ui::VKEY_ESCAPE, ui::VKEY_TAB}) {
    retype.OnKeyPressed(ui::VKEY_BACK, u"vietnamnet.vn", gfx::Range(13, 3),
                        true);
    retype.OnKeyPressed(key, u"vie", gfx::Range(3), false);
    EXPECT_EQ(retype.RangeToReplace(u"vie", gfx::Range(3), u'ê'),
              std::nullopt)
        << key;
  }
}

TEST(VietnameseRetypeTest, NothingToRepair) {
  RetypeAfterAutocompletion retype;
  // No Backspace noted.
  EXPECT_EQ(retype.RangeToReplace(u"vie", gfx::Range(3), u'ê'), std::nullopt);

  // A Backspace with no autocompletion selected.
  retype.OnBackspace(u"vie", gfx::Range(3), false);
  EXPECT_EQ(retype.RangeToReplace(u"vi", gfx::Range(2), u'ê'), std::nullopt);

  // A selection that does not reach the end is not the autocompletion.
  retype.OnBackspace(u"vietnam", gfx::Range(1, 3), true);
  EXPECT_EQ(retype.RangeToReplace(u"vtnam", gfx::Range(1), u'ê'),
            std::nullopt);

  // The caret moved before the insertion.
  retype.OnBackspace(u"vietnamnet.vn", gfx::Range(13, 3), true);
  EXPECT_EQ(retype.RangeToReplace(u"vie", gfx::Range(2), u'ê'), std::nullopt);

  // Something other than deletions at the end happened in between.
  retype.OnBackspace(u"vietnamnet.vn", gfx::Range(13, 3), true);
  EXPECT_EQ(retype.RangeToReplace(u"vix", gfx::Range(3), u'ê'), std::nullopt);

  // The inserted letter is not a form of the one before the caret.
  retype.OnBackspace(u"vietnamnet.vn", gfx::Range(13, 3), true);
  EXPECT_EQ(retype.RangeToReplace(u"vie", gfx::Range(3), u'x'), std::nullopt);

  // Reset forgets the Backspace.
  retype.OnBackspace(u"vietnamnet.vn", gfx::Range(13, 3), true);
  retype.Reset();
  EXPECT_EQ(retype.RangeToReplace(u"vie", gfx::Range(3), u'ê'), std::nullopt);
}

}  // namespace
}  // namespace vietbrowser
