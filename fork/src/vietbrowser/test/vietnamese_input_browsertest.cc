// Vietnamese typed in the browser's own fields (task 4.5, design D6).
//
// Vietnamese input tools reach a text field in one of three ways:
//
// - Backspace and retype: Unikey and EVKey on Windows (in their default
//   settings), OpenKey, ibus-bamboo in its X11 key modes. A key that changes
//   a typed letter makes the tool send Backspace, then the new letter.
// - Composition (preedit): ibus-unikey and ibus-bamboo's default mode on
//   Linux, the macOS Vietnamese input sources. The word stays a composition
//   until it is committed.
// - Surrounding text: ibus-bamboo and fcitx5-unikey in their surrounding-text
//   modes. The tool asks the field to delete text before the caret, then
//   commits the new text.
//
// The address bar shows inline autocompletion as selected text after the
// caret. These tests type into it with history that the typed letters match,
// so that a suggestion is shown, as each kind of tool does, and check that the
// bar holds exactly the Vietnamese text (plus any suggestion, still shown as
// selected text). They call the address bar's text-input entry points, the
// ones the platform's input code calls. Real input tools under X11 are run by
// fork/scripts/input_test.py.

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/history/core/browser/history_service.h"
#include "components/keyed_service/core/service_access_type.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/test_utils.h"
#include "content/public/test/text_input_test_utils.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "ui/base/ime/composition_text.h"
#include "ui/base/ime/text_input_client.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/dom/dom_code.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/range/range.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"
#include "vietbrowser/test/system_ui_languages.h"

namespace vietbrowser {
namespace {

// In a tool's output, this character stands for a Backspace.
constexpr char16_t kBackspace = u'\b';

struct RetypeCase {
  const char* history;            // a typed address in history
  const char* keys;               // what the user types (Telex)
  std::u16string_view output;     // what the tool sends
  std::u16string_view expected;   // what the field must hold
};

// Unikey's output for each word, in Telex with its default options: it
// deletes back to the first letter that changes, then retypes from there.
const RetypeCase kRetypeCases[] = {
    // "vieetj nam": "e" makes "ê", "j" adds the dot below.
    {"http://vietnamnet.vn/", "vieetj nam", u"vie\bê\bệt nam", u"việt nam"},
    // "hoaf binhf", new tone placement: the tone goes on the "a".
    {"http://hoabinh.vn/", "hoaf binhf", u"hoa\bà binh\b\b\bình",
     u"hoà bình"},
    // "hoaf", old tone placement: the tone goes on the "o", so "oa" is
    // retyped.
    {"http://hoabinh.vn/", "hoaf", u"hoa\b\bòa", u"hòa"},
    // "ddaf nawngx": "dd" makes "đ".
    {"http://dantri.com.vn/", "ddaf nawngx",
     u"d\bđa\bà na\băng\b\b\bẵng", u"đà nẵng"},
};

class VietnameseInputTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    history_ = HistoryServiceFactory::GetForProfile(
        browser()->GetProfile(), ServiceAccessType::EXPLICIT_ACCESS);
    ui_test_utils::WaitForHistoryToLoad(history_);
  }

  // Adds `url` to history as typed three times an hour ago, so that typing
  // its first letters shows it as inline autocompletion.
  void AddTypedAddress(const char* url) {
    history_->AddPageWithDetails(GURL(url), u"", /*visit_count=*/3,
                                 /*typed_count=*/3,
                                 base::Time::Now() - base::Hours(1),
                                 /*hidden=*/false, history::SOURCE_BROWSED);
    content::RunAllTasksUntilIdle();
  }

  OmniboxViewViews* Omnibox() {
    return BrowserView::GetBrowserViewForBrowser(browser())
        ->GetLocationBarView()
        ->omnibox_view();
  }

  ui::TextInputClient* Input() { return Omnibox(); }

  // Focuses an empty address bar.
  void StartTyping() {
    chrome::FocusLocationBar(browser());
    Omnibox()->SetUserText(u"", /*update_popup=*/false);
    log_.clear();
  }

  void WaitForSuggestions() { ui_test_utils::WaitForAutocompleteDone(browser()); }

  // A key press, as the platform delivers it to the focused view.
  void Press(ui::KeyboardCode code) {
    ui::KeyEvent press(ui::EventType::kKeyPressed, code, ui::EF_NONE);
    static_cast<views::View*>(Omnibox())->OnKeyPressed(press);
  }

  // A typed character: its key press, then its character. A tool's injected
  // letter has no key of its own (VK_PACKET on Windows).
  void TypeChar(char16_t ch) {
    ui::KeyboardCode code = ui::VKEY_PACKET;
    if (ch >= u'a' && ch <= u'z') {
      code = static_cast<ui::KeyboardCode>(ui::VKEY_A + (ch - u'a'));
    } else if (ch == u' ') {
      code = ui::VKEY_SPACE;
    }
    Press(code);
    Input()->InsertChar(
        ui::KeyEvent::FromCharacter(ch, code, ui::DomCode::NONE, ui::EF_NONE));
    WaitForSuggestions();
  }

  // Sends a tool's output, noting what the field showed before each
  // Backspace.
  void SendRetypeOutput(std::u16string_view output) {
    for (char16_t ch : output) {
      if (ch == kBackspace) {
        log_.push_back(Shown());
        Press(ui::VKEY_BACK);
        WaitForSuggestions();
      } else {
        TypeChar(ch);
      }
    }
  }

  // The field as the user sees it: typed text, then the selected suggestion
  // in brackets.
  std::string Shown() {
    const std::u16string text = Omnibox()->GetText();
    const gfx::Range selection = Omnibox()->GetSelectedRange();
    if (selection.is_empty()) {
      return base::UTF16ToUTF8(text);
    }
    return base::UTF16ToUTF8(text.substr(0, selection.GetMin())) + "[" +
           base::UTF16ToUTF8(text.substr(selection.GetMin())) + "]";
  }

  // The field holds exactly `expected`, plus any suggestion after it as
  // selected text.
  void ExpectTyped(std::u16string_view expected, const std::string& context) {
    const std::u16string text = Omnibox()->GetText();
    const gfx::Range selection = Omnibox()->GetSelectedRange();
    EXPECT_EQ(text.substr(0, selection.GetMin()), expected)
        << context << ": the field shows " << Shown();
    EXPECT_EQ(selection.GetMax(), text.size()) << context << ": " << Shown();
  }

  std::vector<std::string> log_;

 private:
  raw_ptr<history::HistoryService> history_ = nullptr;
};

// covers: localization/vietnamese-input-in-browser-fields#telex-in-the-address-bar-with-matching-history (backspace-and-retype tools: Unikey and EVKey on Windows)
IN_PROC_BROWSER_TEST_F(VietnameseInputTest, BackspaceAndRetypeTools) {
  for (const RetypeCase& test : kRetypeCases) {
    AddTypedAddress(test.history);
    StartTyping();
    SendRetypeOutput(test.output);
    const std::string context =
        std::string("Telex \"") + test.keys + "\" with " + test.history;
    ASSERT_FALSE(log_.empty());
    // The precondition: the tool's first Backspace came while a suggestion
    // was shown.
    EXPECT_THAT(log_.front(), testing::HasSubstr("["))
        << context << ": no suggestion was shown";
    LOG(INFO) << context << ": before each Backspace: "
              << base::JoinString(log_, " | ") << "; result: " << Shown();
    ExpectTyped(test.expected, context);
  }
}

// The user's own Backspace on a suggestion still removes only the
// suggestion, as in Chromium: the letters typed stay.
IN_PROC_BROWSER_TEST_F(VietnameseInputTest, UsersBackspaceRemovesSuggestion) {
  AddTypedAddress("http://vietnamnet.vn/");
  StartTyping();
  SendRetypeOutput(u"vie");
  ASSERT_EQ(Shown(), "vie[tnamnet.vn]");
  Press(ui::VKEY_BACK);
  WaitForSuggestions();
  EXPECT_EQ(Shown(), "vie");
  TypeChar(u'x');
  EXPECT_EQ(Shown(), "viex");
}

// covers: localization/vietnamese-input-in-browser-fields#telex-in-the-address-bar-with-matching-history (composition: ibus-unikey, ibus-bamboo's default mode, macOS)
// Not on Windows. There the field's input method is TSF (InputMethodWinTSF),
// which keeps its own copy of the text: a composition set straight on the
// field, not through TSF, is committed at once. In the Windows 11 test machine
// (2026-12-13) the first step already showed "v" committed; with a neutral
// input method in place of TSF (ui::ScopedTestInputMethodFactory) the same
// steps passed. Windows' composition keyboard, Microsoft's Vietnamese Telex,
// goes through TSF; no automated test covers it yet.
#if !BUILDFLAG(IS_WIN)
IN_PROC_BROWSER_TEST_F(VietnameseInputTest, CompositionTools) {
  AddTypedAddress("http://vietnamnet.vn/");
  StartTyping();
  // The text stays a composition until the tool commits it.
  auto compose = [&](std::u16string_view text) {
    ui::CompositionText composition;
    composition.text = std::u16string(text);
    composition.selection = gfx::Range(text.size());
    Input()->SetCompositionText(composition);
    EXPECT_TRUE(Input()->HasCompositionText())
        << "\"" << base::UTF16ToUTF8(text)
        << "\" was committed as it was composed; the field shows "
        << Shown();
    WaitForSuggestions();
    EXPECT_TRUE(Input()->HasCompositionText())
        << "\"" << base::UTF16ToUTF8(text)
        << "\" was committed while the suggestions came; the field shows "
        << Shown();
  };
  auto commit = [&](std::u16string_view text) {
    Input()->InsertText(
        std::u16string(text),
        ui::TextInputClient::InsertTextCursorBehavior::kMoveCursorAfterText);
    WaitForSuggestions();
  };
  // "vieetj": the word is a composition until the space.
  for (std::u16string_view step :
       {u"v", u"vi", u"vie", u"viê", u"việ", u"việt"}) {
    compose(step);
    log_.push_back(Shown());
  }
  commit(u"việt");
  TypeChar(u' ');
  for (std::u16string_view step : {u"n", u"na", u"nam"}) {
    compose(step);
  }
  commit(u"nam");
  LOG(INFO) << "composition: " << base::JoinString(log_, " | ")
            << "; result: " << Shown();
  ExpectTyped(u"việt nam", "composition");
}
#endif  // !BUILDFLAG(IS_WIN)

// covers: localization/vietnamese-input-in-browser-fields#telex-in-the-address-bar-with-matching-history (surrounding text: ibus-bamboo and fcitx5-unikey in that mode)
IN_PROC_BROWSER_TEST_F(VietnameseInputTest, SurroundingTextTools) {
  AddTypedAddress("http://vietnamnet.vn/");
  StartTyping();
  auto commit = [&](std::u16string_view text) {
    Input()->InsertText(
        std::u16string(text),
        ui::TextInputClient::InsertTextCursorBehavior::kMoveCursorAfterText);
    WaitForSuggestions();
  };
  // The tool commits each letter. To change one, it deletes the letters from
  // it to the caret, then commits the new ones.
  auto replace = [&](size_t letters, std::u16string_view text) {
    log_.push_back(Shown());
    Input()->ExtendSelectionAndDelete(letters, 0);
    commit(text);
  };
  commit(u"v");
  commit(u"i");
  commit(u"e");
  replace(1, u"ê");
  replace(1, u"ệ");
  commit(u"t");
  commit(u" ");
  commit(u"n");
  commit(u"a");
  commit(u"m");
  LOG(INFO) << "surrounding text: before each deletion: "
            << base::JoinString(log_, " | ") << "; result: " << Shown();
  EXPECT_THAT(log_.front(), testing::HasSubstr("["))
      << "no suggestion was shown";
  ExpectTyped(u"việt nam", "surrounding text");
}

// Settings search is a web page field: Blink handles the composition. The
// interface is in Vietnamese (system_ui_languages.h).
class VietnameseSettingsSearchTest : public InProcessBrowserTest {
 public:
  VietnameseSettingsSearchTest() : system_languages_("vi") {}

 private:
  ScopedSystemUiLanguages system_languages_;
};

constexpr char kDeepHelpers[] = R"(
  function deepAll(root, selector, out = []) {
    out.push(...root.querySelectorAll(selector));
    for (const element of root.querySelectorAll('*')) {
      if (element.shadowRoot) {
        deepAll(element.shadowRoot, selector, out);
      }
    }
    return out;
  }
  function searchInput() {
    const field = deepAll(document, 'cr-toolbar-search-field')[0];
    return field && field.getSearchInput && field.getSearchInput();
  }
)";

// covers: localization/vietnamese-input-in-browser-fields#composition-in-settings-search
IN_PROC_BROWSER_TEST_F(VietnameseSettingsSearchTest, CompositionInSearch) {
  // A desktop-sized window, as in the manual procedure: settings shows its
  // search field open, not folded into an icon.
  BrowserView::GetBrowserViewForBrowser(browser())->GetWidget()->SetBounds(
      gfx::Rect(0, 0, 1280, 800));
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings")));
  content::WebContents* settings =
      browser()->tab_strip_model()->GetActiveWebContents();
  settings->Focus();
  ASSERT_EQ(true, content::EvalJs(settings, std::string(kDeepHelpers) + R"(
    (async () => {
      for (let i = 0; i < 200 && !searchInput(); ++i) {
        await new Promise(resolve => setTimeout(resolve, 50));
      }
      const input = searchInput();
      if (!input) {
        return false;
      }
      input.focus();
      return true;
    })()
  )"));
  content::RenderWidgetHost* widget =
      settings->GetPrimaryMainFrame()->GetRenderWidgetHost();
  // The search field has the focus, inside its shadow roots.
  ASSERT_EQ("focused", content::EvalJs(settings, std::string(kDeepHelpers) + R"(
    (async () => {
      const chain = [];
      for (let i = 0; i < 100; ++i) {
        let active = document.activeElement;
        chain.length = 0;
        while (active) {
          chain.push(active.tagName + (active.id ? '#' + active.id : ''));
          if (!active.shadowRoot || !active.shadowRoot.activeElement) {
            break;
          }
          active = active.shadowRoot.activeElement;
        }
        if (active === searchInput()) {
          return 'focused';
        }
        // In a narrow window the field is folded into its icon.
        deepAll(document, 'cr-toolbar-search-field')[0].showAndFocus();
        await new Promise(resolve => setTimeout(resolve, 50));
      }
      return 'focus is on ' + chain.join(' > ') + '; page focus ' +
          document.hasFocus();
    })()
  )"));
  // The field's value and caret after a step, read as a person would see
  // them between two key presses.
  std::vector<std::string> states;
  auto settle = [&] {
    states.push_back(
        content::EvalJs(settings, std::string(kDeepHelpers) + R"(
      (async () => {
        await new Promise(resolve => setTimeout(resolve, 100));
        const input = searchInput();
        return input.value.slice(0, input.selectionStart) + '|' +
            input.value.slice(input.selectionStart);
      })()
    )").ExtractString());
  };
  auto compose = [&](const std::u16string& text) {
    const int end = static_cast<int>(text.size());
    content::SendImeSetCompositionTextToWidget(
        widget, text, {}, gfx::Range::InvalidRange(), end, end);
    settle();
  };
  auto commit = [&](const std::u16string& text) {
    content::SendImeCommitTextToWidget(widget, text, {},
                                       gfx::Range::InvalidRange(), 0);
    settle();
  };
  // Telex "tifm kieesm", each word a composition until committed.
  for (const char16_t* step : {u"t", u"ti", u"tì", u"tìm"}) {
    compose(step);
  }
  commit(u"tìm");
  commit(u" ");
  for (const char16_t* step : {u"k", u"ki", u"kie", u"kiê", u"kiêm", u"kiếm"}) {
    compose(step);
  }
  commit(u"kiếm");

  // The field holds the words, and settings shows what matches them.
  const std::string result =
      content::EvalJs(settings, std::string(kDeepHelpers) + R"(
    (async () => {
      const input = searchInput();
      let hits = [];
      for (let i = 0; i < 200; ++i) {
        hits = deepAll(document, '.search-highlight-hit')
                   .filter(hit => hit.checkVisibility());
        if (hits.length) {
          break;
        }
        await new Promise(resolve => setTimeout(resolve, 50));
      }
      const noResults = deepAll(document, '#noSearchResults')[0];
      return JSON.stringify({
        value: input.value,
        hits: hits.length,
        first: hits.length ? hits[0].textContent : '',
        noResultsShown: !!noResults && noResults.checkVisibility(),
      });
    })()
  )").ExtractString();
  LOG(INFO) << "settings search, field after each step: "
            << base::JoinString(states, " ; ");
  LOG(INFO) << "settings search: " << result;
  EXPECT_THAT(result, testing::HasSubstr("\"value\":\"tìm kiếm\""));
  EXPECT_THAT(result, testing::HasSubstr("\"noResultsShown\":false"));
  EXPECT_THAT(result, testing::Not(testing::HasSubstr("\"hits\":0")));
}

}  // namespace
}  // namespace vietbrowser
