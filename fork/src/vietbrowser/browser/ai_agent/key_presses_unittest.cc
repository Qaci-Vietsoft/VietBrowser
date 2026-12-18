// The `key` tool's presses (add-ai-agent, design D6).

#include "vietbrowser/browser/ai_agent/key_presses.h"

#include <string>

#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser::ai_agent {
namespace {

TEST(KeyPressesTest, NamedKeysInOrder) {
  auto presses = ParseKeyPresses("Tab Tab Enter");
  ASSERT_TRUE(presses.has_value());
  ASSERT_EQ(presses->size(), 3u);
  EXPECT_EQ((*presses)[0].key.key, "Tab");
  EXPECT_EQ((*presses)[0].key.key_code, 9);
  EXPECT_EQ((*presses)[0].key.text, "");
  EXPECT_EQ((*presses)[2].key.key, "Enter");
  EXPECT_EQ((*presses)[2].key.code, "Enter");
  EXPECT_EQ((*presses)[2].key.key_code, 13);
  EXPECT_EQ((*presses)[2].key.text, "\r");
  EXPECT_EQ((*presses)[2].modifiers, 0);
}

TEST(KeyPressesTest, ModifiersTypeNoText) {
  auto presses = ParseKeyPresses("Control+A");
  ASSERT_TRUE(presses.has_value());
  ASSERT_EQ(presses->size(), 1u);
  const KeyPress& press = (*presses)[0];
  EXPECT_EQ(press.modifiers, kModifierControl);
  ASSERT_EQ(press.modifier_keys.size(), 1u);
  EXPECT_EQ(press.modifier_keys[0].key, "Control");
  EXPECT_EQ(press.modifier_keys[0].key_code, 17);
  EXPECT_EQ(press.key.code, "KeyA");
  EXPECT_EQ(press.key.key_code, 'A');
  EXPECT_EQ(press.key.text, "");
}

TEST(KeyPressesTest, ShiftTypesCapitals) {
  auto presses = ParseKeyPresses("Shift+a b");
  ASSERT_TRUE(presses.has_value());
  EXPECT_EQ((*presses)[0].modifiers, kModifierShift);
  EXPECT_EQ((*presses)[0].key.key, "A");
  EXPECT_EQ((*presses)[0].key.text, "A");
  EXPECT_EQ((*presses)[1].key.key, "b");
  EXPECT_EQ((*presses)[1].key.text, "b");
}

TEST(KeyPressesTest, AliasesAndCase) {
  auto presses = ParseKeyPresses("ctrl+shift+tab esc ARROWDOWN space f5 7 ,");
  ASSERT_TRUE(presses.has_value());
  ASSERT_EQ(presses->size(), 7u);
  EXPECT_EQ((*presses)[0].modifiers, kModifierControl | kModifierShift);
  EXPECT_EQ((*presses)[0].modifier_keys.size(), 2u);
  EXPECT_EQ((*presses)[1].key.key, "Escape");
  EXPECT_EQ((*presses)[2].key.key, "ArrowDown");
  EXPECT_EQ((*presses)[2].key.key_code, 40);
  EXPECT_EQ((*presses)[3].key.text, " ");
  EXPECT_EQ((*presses)[4].key.key, "F5");
  EXPECT_EQ((*presses)[4].key.key_code, 116);
  EXPECT_EQ((*presses)[5].key.code, "Digit7");
  EXPECT_EQ((*presses)[6].key.code, "Comma");
}

TEST(KeyPressesTest, RefusesUnknownKeys) {
  EXPECT_FALSE(ParseKeyPresses("").has_value());
  EXPECT_FALSE(ParseKeyPresses("Hyper+A").has_value());
  EXPECT_FALSE(ParseKeyPresses("Control+").has_value());
  EXPECT_FALSE(ParseKeyPresses("F13").has_value());
  EXPECT_FALSE(ParseKeyPresses("ê").has_value());
  const auto error = ParseKeyPresses("Enter Foo");
  ASSERT_FALSE(error.has_value());
  EXPECT_NE(error.error().find("Foo"), std::string::npos);
}

TEST(KeyPressesTest, LimitsPresses) {
  std::string many;
  for (size_t i = 0; i < kMaxKeyPresses; ++i) {
    many += "Tab ";
  }
  EXPECT_TRUE(ParseKeyPresses(many).has_value());
  EXPECT_FALSE(ParseKeyPresses(many + "Tab").has_value());
}

}  // namespace
}  // namespace vietbrowser::ai_agent
