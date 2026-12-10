// VietBrowser's own browser frame (add-vietbrowser-frame, design D6): the
// VietSoft icons, the grey frame with indigo accents, the tab and address-bar
// shapes, the address bar's hint and the default toolbar buttons.
//
// Each test names the spec scenario it covers in a "covers:" comment.

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/environment.h"
#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/logging.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/stringprintf.h"
#include "base/test/icu_test_util.h"
#include "base/test/run_until.h"
#include "build/build_config.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_element_identifiers.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_style.h"
#include "chrome/browser/ui/toolbar/pinned_toolbar/pinned_toolbar_actions_model.h"
#include "chrome/browser/ui/toolbar/toolbar_pref_names.h"
#include "chrome/browser/ui/views/download/bubble/download_toolbar_ui_controller.h"
#include "chrome/browser/ui/views/frame/app_menu_button.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/toolbar_button_provider.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/location_bar/location_icon_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_placeholder_util.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/page_action/page_action_container_view.h"
#include "chrome/browser/ui/views/page_action/page_action_view.h"
#include "chrome/browser/ui/views/tabs/tab.h"
#include "chrome/browser/ui/views/tabs/tab/tab_close_button.h"
#include "chrome/browser/ui/views/tabs/tab_strip.h"
#include "chrome/browser/ui/views/tabs/tab_style_views.h"
#include "chrome/browser/ui/views/toolbar/pinned_action_toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions_container.h"
#include "chrome/browser/ui/views/toolbar/reload_button.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/bookmarks/test/bookmark_test_helpers.h"
#include "components/history_embeddings/core/history_embeddings_features.h"
#include "components/policy/core/browser/browser_policy_connector.h"
#include "components/policy/core/common/mock_configuration_policy_provider.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_types.h"
#include "components/policy/policy_constants.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "components/strings/grit/components_strings.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkRect.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/color/system_theme.h"
#include "ui/events/base_event_utils.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/events/types/event_type.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/skia_util.h"
#include "ui/gfx/vector_icon_types.h"
#include "ui/native_theme/mock_os_settings_provider.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/cascading_property.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/interaction/element_tracker_views.h"
#include "ui/views/layout/animating_layout_manager.h"
#include "ui/views/test/button_test_api.h"
#include "ui/views/test/views_test_utils.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/appearance/frame_colors.h"
#include "vietbrowser/browser/appearance/vietsoft_colors.h"
#include "vietbrowser/browser/frame/frame_defaults.h"
#include "vietbrowser/browser/frame/vector_icons.h"

namespace vietbrowser {
namespace {

using ColorMode = ui::ColorProviderKey::ColorMode;
using Variant = ui::mojom::BrowserColorVariant;

constexpr SkColor kGreen = SkColorSetRGB(0x0B, 0x80, 0x43);

// --- The frame's colours (design D2) ----------------------------------------

struct FrameColour {
  const char* name;
  ui::ColorId id;
  SkColor light;
  SkColor dark;
};

constexpr SkColor kStripLight = SkColorSetRGB(0xEF, 0xEF, 0xF2);
constexpr SkColor kStripDark = SkColorSetRGB(0x00, 0x00, 0x00);
constexpr SkColor kHoverLight = SkColorSetRGB(0xE0, 0xE0, 0xE5);
constexpr SkColor kHoverDark = SkColorSetRGB(0x2C, 0x2C, 0x2E);
constexpr SkColor kToolbarLight = SkColorSetRGB(0xFF, 0xFF, 0xFF);
constexpr SkColor kToolbarDark = SkColorSetRGB(0x1C, 0x1C, 0x1E);
constexpr SkColor kForegroundLight = SkColorSetRGB(0x1D, 0x1D, 0x1F);
constexpr SkColor kForegroundDark = SkColorSetRGB(0xF5, 0xF5, 0xF7);
constexpr SkColor kAddressLight = SkColorSetRGB(0xF5, 0xF5, 0xF7);
constexpr SkColor kAddressDark = SkColorSetRGB(0x2C, 0x2C, 0x2E);
constexpr SkColor kAddressHoverLight = SkColorSetRGB(0xEF, 0xEF, 0xF2);
constexpr SkColor kAddressHoverDark = SkColorSetRGB(0x38, 0x38, 0x3A);
constexpr SkColor kLineLight = SkColorSetRGB(0xE0, 0xE0, 0xE5);
constexpr SkColor kLineDark = SkColorSetRGB(0x38, 0x38, 0x3A);
constexpr SkColor kHintLight = SkColorSetRGB(0x62, 0x62, 0x67);
constexpr SkColor kHintDark = SkColorSetRGB(0xA1, 0xA1, 0xA6);
constexpr SkColor kFocusLight = SkColorSetRGB(0x43, 0x38, 0xCA);
constexpr SkColor kFocusDark = SkColorSetRGB(0xA5, 0xA4, 0xF7);
constexpr SkColor kSelectionLight = SkColorSetRGB(0xDC, 0xDA, 0xF7);
constexpr SkColor kSelectionDark = SkColorSetRGB(0x3F, 0x3D, 0x9E);
constexpr SkAlpha kDisabledAlpha = 0x61;  // 38%

// The ids that keep their colour whether or not the window has the focus.
const FrameColour kActiveWindowColours[] = {
    {"tab strip", ui::kColorFrameActive, kStripLight, kStripDark},
    {"inactive tab", kColorTabBackgroundInactiveFrameActive, kStripLight,
     kStripDark},
    {"inactive tab, hovered", kColorTabBackgroundInactiveHoverFrameActive,
     kHoverLight, kHoverDark},
    {"active tab", kColorTabBackgroundActiveFrameActive, kToolbarLight,
     kToolbarDark},
    {"toolbar", kColorToolbar, kToolbarLight, kToolbarDark},
    {"line above the toolbar", kColorToolbarTopSeparatorFrameActive,
     kToolbarLight, kToolbarDark},
    {"active tab title", kColorTabForegroundActiveFrameActive,
     kForegroundLight, kForegroundDark},
    {"inactive tab title", kColorTabForegroundInactiveFrameActive,
     kForegroundLight, kForegroundDark},
    {"toolbar icons", kColorToolbarButtonIcon, kForegroundLight,
     kForegroundDark},
    {"toolbar icons, hovered", kColorToolbarButtonIconHovered,
     kForegroundLight, kForegroundDark},
    {"toolbar icons, pressed", kColorToolbarButtonIconPressed,
     kForegroundLight, kForegroundDark},
    {"disabled toolbar icons", kColorToolbarButtonIconInactive,
     SkColorSetA(kForegroundLight, kDisabledAlpha),
     SkColorSetA(kForegroundDark, kDisabledAlpha)},
    {"new tab button", kColorNewTabButtonForegroundFrameActive,
     kForegroundLight, kForegroundDark},
    {"tab strip control buttons", kColorNewTabButtonCRForegroundFrameActive,
     kForegroundLight, kForegroundDark},
    {"tab search button", kColorTabSearchButtonCRForegroundFrameActive,
     kForegroundLight, kForegroundDark},
    {"address text", kColorOmniboxText, kForegroundLight, kForegroundDark},
    {"address bar", kColorLocationBarBackground, kAddressLight, kAddressDark},
    {"address bar, hovered", kColorLocationBarBackgroundHovered,
     kAddressHoverLight, kAddressHoverDark},
    {"address bar edge", kColorLocationBarBorder, kLineLight, kLineDark},
    {"address bar hint", kColorOmniboxTextDimmed, kHintLight, kHintDark},
    {"address bar search icon", kColorOmniboxResultsIcon, kHintLight,
     kHintDark},
    {"behind the address bar's icon", kColorOmniboxIconBackground,
     SK_ColorTRANSPARENT, SK_ColorTRANSPARENT},
    {"selected address text", kColorOmniboxSelectionBackground,
     kSelectionLight, kSelectionDark},
    {"focus", ui::kColorFocusableBorderFocused, kFocusLight, kFocusDark},
    {"tab focus", kColorTabFocusRingActive, kFocusLight, kFocusDark},
    {"tab close button focus", kColorTabCloseButtonFocusRingActive,
     kFocusLight, kFocusDark},
    {"new tab button focus", kColorNewTabButtonFocusRing, kFocusLight,
     kFocusDark},
    {"line above the page", kColorToolbarContentAreaSeparator, kLineLight,
     kLineDark},
    {"tab divider", kColorTabDividerFrameActive, kLineLight, kLineDark},
    {"toolbar divider", kColorToolbarExtensionSeparatorEnabled, kLineLight,
     kLineDark},
};

// The same parts of a window that is not in focus.
const FrameColour kInactiveWindowColours[] = {
    {"tab strip", ui::kColorFrameInactive, kStripLight, kStripDark},
    {"inactive tab", kColorTabBackgroundInactiveFrameInactive, kStripLight,
     kStripDark},
    {"inactive tab, hovered", kColorTabBackgroundInactiveHoverFrameInactive,
     kHoverLight, kHoverDark},
    {"active tab", kColorTabBackgroundActiveFrameInactive, kToolbarLight,
     kToolbarDark},
    {"line above the toolbar", kColorToolbarTopSeparatorFrameInactive,
     kToolbarLight, kToolbarDark},
    {"active tab title", kColorTabForegroundActiveFrameInactive,
     kForegroundLight, kForegroundDark},
    {"inactive tab title", kColorTabForegroundInactiveFrameInactive,
     kForegroundLight, kForegroundDark},
    {"new tab button", kColorNewTabButtonForegroundFrameInactive,
     kForegroundLight, kForegroundDark},
    {"tab strip control buttons", kColorNewTabButtonCRForegroundFrameInactive,
     kForegroundLight, kForegroundDark},
    {"tab search button", kColorTabSearchButtonCRForegroundFrameInactive,
     kForegroundLight, kForegroundDark},
    {"tab focus", kColorTabFocusRingInactive, kFocusLight, kFocusDark},
    {"tab close button focus", kColorTabCloseButtonFocusRingInactive,
     kFocusLight, kFocusDark},
    {"tab divider", kColorTabDividerFrameInactive, kLineLight, kLineDark},
};

class BrowserFrameTest : public InProcessBrowserTest {
 protected:
  BrowserView* browser_view(BrowserWindowInterface* b = nullptr) {
    return BrowserView::GetBrowserViewForBrowser(b ? b : browser());
  }
  ThemeService* themes() {
    return ThemeServiceFactory::GetForProfile(browser()->GetProfile());
  }
  views::Widget* window() { return browser_view()->GetWidget(); }
  ui::ColorProviderKey key() {
    return window()->GetColorProviderKeyForTesting();
  }
  const ui::ColorProvider* colours() { return window()->GetColorProvider(); }

  void SetSystemMode(ColorMode mode) {
    os_settings_.SetPreferredColorScheme(
        mode == ColorMode::kDark ? ui::NativeTheme::PreferredColorScheme::kDark
                                 : ui::NativeTheme::PreferredColorScheme::kLight);
  }

  // Every listed id has its colour for the mode.
  template <size_t N>
  void ExpectColours(const FrameColour (&expected)[N], ColorMode mode) {
    ASSERT_EQ(key().color_mode, mode);
    ASSERT_TRUE(IsDefaultFrameAppearance(key()));
    for (const FrameColour& colour : expected) {
      const SkColor want = mode == ColorMode::kDark ? colour.dark : colour.light;
      EXPECT_EQ(colours()->GetColor(colour.id), want)
          << colour.name << ": #" << std::hex
          << colours()->GetColor(colour.id) << ", expected #" << want;
    }
  }

  // The window uses Chromium's colours for its key, not VietBrowser's greys:
  // the mixer reports the key as not the default appearance, and the tab
  // strip, the address bar and the hint differ from the greys.
  void ExpectNotGreyFrame() {
    EXPECT_FALSE(IsDefaultFrameAppearance(key()));
    const bool dark = key().color_mode == ColorMode::kDark;
    EXPECT_NE(colours()->GetColor(ui::kColorFrameActive),
              dark ? kStripDark : kStripLight);
    EXPECT_NE(colours()->GetColor(kColorLocationBarBackground),
              dark ? kAddressDark : kAddressLight);
    EXPECT_NE(colours()->GetColor(kColorOmniboxTextDimmed),
              dark ? kHintDark : kHintLight);
  }

  ui::MockOsSettingsProvider os_settings_;
};

// covers: browser-frame/neutral-grey-frame-in-light-mode#new-profile-in-light-mode
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, NewProfileInLightMode) {
  SetSystemMode(ColorMode::kLight);
  ExpectColours(kActiveWindowColours, ColorMode::kLight);
  // The hint is drawn in its colour.
  EXPECT_EQ(browser_view()->GetLocationBarView()->omnibox_view()
                ->GetPlaceholderTextColor(),
            kHintLight);
}

// covers: browser-frame/neutral-grey-frame-in-light-mode#window-not-in-focus
// A second window takes the focus; the first window's tab strip, active tab
// and toolbar keep their colours. Under the headless platform a window's
// activation is emulated, so the colours a window not in focus uses (the
// ...FrameInactive ids) are read as well, whatever the activation reports.
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, WindowNotInFocus) {
  SetSystemMode(ColorMode::kLight);
  BrowserWindowInterface* second = CreateBrowser(browser()->GetProfile());
  second->GetWindow()->Activate();
  ui_test_utils::WaitForBrowserSetLastActive(second);
  LOG(WARNING) << "first window paints as active: "
               << window()->ShouldPaintAsActive();
  ExpectColours(kInactiveWindowColours, ColorMode::kLight);
  ExpectColours(kActiveWindowColours, ColorMode::kLight);
}

// covers: browser-frame/neutral-grey-frame-in-dark-mode#new-profile-in-dark-mode
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, NewProfileInDarkMode) {
  SetSystemMode(ColorMode::kDark);
  ExpectColours(kActiveWindowColours, ColorMode::kDark);
  ExpectColours(kInactiveWindowColours, ColorMode::kDark);
  EXPECT_EQ(browser_view()->GetLocationBarView()->omnibox_view()
                ->GetPlaceholderTextColor(),
            kHintDark);
}

// covers: browser-frame/neutral-grey-frame-in-dark-mode#system-switches-mode
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, SystemSwitchesMode) {
  SetSystemMode(ColorMode::kLight);
  ExpectColours(kActiveWindowColours, ColorMode::kLight);
  SetSystemMode(ColorMode::kDark);
  ExpectColours(kActiveWindowColours, ColorMode::kDark);
  SetSystemMode(ColorMode::kLight);
  ExpectColours(kActiveWindowColours, ColorMode::kLight);
}

// covers: browser-frame/indigo-accents#keyboard-focus-on-a-toolbar-button
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, KeyboardFocusOnAToolbarButton) {
  SetSystemMode(ColorMode::kLight);
  views::View* reload = browser_view()->toolbar()->reload_button();
  browser_view()->GetFocusManager()->SetKeyboardAccessible(true);
  reload->RequestFocus();
  ASSERT_TRUE(reload->HasFocus());
  views::FocusRing* ring = views::FocusRing::Get(reload);
  ASSERT_TRUE(ring);
  EXPECT_TRUE(ring->ShouldPaintForTesting());
  EXPECT_FALSE(ring->GetColorId().has_value());
  EXPECT_EQ(views::GetCascadingAccentColor(ring), kFocusLight);
}

// covers: browser-frame/indigo-accents#focused-address-bar
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, FocusedAddressBar) {
  SetSystemMode(ColorMode::kDark);
  ASSERT_EQ(key().color_mode, ColorMode::kDark);
  LocationBarView* location_bar = browser_view()->GetLocationBarView();
  browser_view()->GetFocusManager()->SetKeyboardAccessible(true);
  chrome::FocusLocationBar(browser());
  ASSERT_TRUE(location_bar->omnibox_view()->HasFocus());
  views::FocusRing* ring = views::FocusRing::Get(location_bar);
  ASSERT_TRUE(ring);
  EXPECT_TRUE(ring->ShouldPaintForTesting());
  EXPECT_FALSE(ring->GetColorId().has_value());
  EXPECT_EQ(views::GetCascadingAccentColor(ring), kFocusDark);
  // Selected address text is drawn on the indigo tint.
  EXPECT_EQ(colours()->GetColor(kColorOmniboxSelectionBackground),
            kSelectionDark);
}

// covers: browser-frame/user-theme-and-policy-colours-take-precedence#user-chooses-a-colour
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, UserChoosesAColour) {
  SetSystemMode(ColorMode::kLight);
  ASSERT_TRUE(IsDefaultFrameAppearance(key()));
  themes()->SetUserColorAndBrowserColorVariant(kGreen, Variant::kTonalSpot);
  EXPECT_EQ(key().user_color, std::make_optional(kGreen));
  ExpectNotGreyFrame();
  // The grey theme, too.
  themes()->SetIsGrayscale(true);
  ExpectNotGreyFrame();
}

// covers: browser-frame/user-theme-and-policy-colours-take-precedence#installed-theme
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, InstalledTheme) {
  SetSystemMode(ColorMode::kLight);
  themes()->BuildAutogeneratedThemeFromColor(SK_ColorRED);
  ASSERT_TRUE(key().custom_theme);
  ExpectNotGreyFrame();
}

#if BUILDFLAG(IS_LINUX)
// covers: browser-frame/user-theme-and-policy-colours-take-precedence#gtk-theme-on-linux
// Under the headless platform there is no desktop toolkit to load: if the GTK
// theme does not reach the window's key, the test is skipped, never passed,
// and the scenario is checked by hand on a desktop (task 3.2).
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, GtkThemeOnLinux) {
  SetSystemMode(ColorMode::kLight);
  themes()->UseSystemTheme();
  if (key().system_theme == ui::SystemTheme::kDefault) {
    GTEST_SKIP() << "the GTK theme did not load under this platform: the "
                    "window's key still has the default system theme";
  }
  EXPECT_EQ(key().system_theme, ui::SystemTheme::kGtk);
  ExpectNotGreyFrame();
}
#endif

// covers: browser-frame/user-theme-and-policy-colours-take-precedence#reset-to-default
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, ResetToDefault) {
  SetSystemMode(ColorMode::kLight);
  themes()->SetUserColorAndBrowserColorVariant(kGreen, Variant::kTonalSpot);
  ExpectNotGreyFrame();
  themes()->UseDefaultTheme();
  ExpectColours(kActiveWindowColours, ColorMode::kLight);
}

// High contrast takes precedence too (spec: "high-contrast or forced
// colours").
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, HighContrast) {
  SetSystemMode(ColorMode::kLight);
  os_settings_.SetPreferredContrast(ui::NativeTheme::PreferredContrast::kMore);
  ASSERT_EQ(key().contrast_mode, ui::ColorProviderKey::ContrastMode::kHigh);
  ExpectNotGreyFrame();
}

class BrowserFramePolicyTest : public BrowserFrameTest {
 protected:
  void SetUpInProcessBrowserTestFixture() override {
    provider_.SetDefaultReturns(
        /*is_initialization_complete_return=*/true,
        /*is_first_policy_load_complete_return=*/true);
    policy::PolicyMap policies;
    policies.Set(policy::key::kBrowserThemeColor,
                 policy::POLICY_LEVEL_MANDATORY, policy::POLICY_SCOPE_USER,
                 policy::POLICY_SOURCE_PLATFORM, base::Value("#0B8043"),
                 /*external_data_fetcher=*/nullptr);
    provider_.UpdateChromePolicy(policies);
    policy::BrowserPolicyConnector::SetPolicyProviderForTesting(&provider_);
  }

  testing::NiceMock<policy::MockConfigurationPolicyProvider> provider_;
};

// covers: browser-frame/user-theme-and-policy-colours-take-precedence#colour-set-by-policy
IN_PROC_BROWSER_TEST_F(BrowserFramePolicyTest, ColourSetByPolicy) {
  SetSystemMode(ColorMode::kLight);
  ASSERT_TRUE(themes()->UsingPolicyTheme());
  EXPECT_EQ(key().user_color, std::make_optional(kGreen));
  ExpectNotGreyFrame();
}

// covers: browser-frame/readable-frame#contrast-check
// The pairs of design D2, in light and dark mode, read from the window's
// colours. Each ratio is printed for the gate record (run with
// --test-launcher-print-test-stdio=always); a failing pair is named.
IN_PROC_BROWSER_TEST_F(BrowserFrameTest, ContrastCheck) {
  struct Pair {
    const char* name;
    ui::ColorId foreground;
    ui::ColorId background;
    float minimum;
  };
  const Pair kPairs[] = {
      {"tab title on the active tab", kColorTabForegroundActiveFrameActive,
       kColorTabBackgroundActiveFrameActive, 4.5f},
      {"tab title on the strip", kColorTabForegroundInactiveFrameActive,
       kColorTabBackgroundInactiveFrameActive, 4.5f},
      {"tab title on a hovered tab", kColorTabForegroundInactiveFrameActive,
       kColorTabBackgroundInactiveHoverFrameActive, 4.5f},
      {"toolbar icon", kColorToolbarButtonIcon, kColorToolbar, 3.0f},
      {"tab strip button icon", kColorNewTabButtonCRForegroundFrameActive,
       ui::kColorFrameActive, 3.0f},
      {"address text", kColorOmniboxText, kColorLocationBarBackground, 4.5f},
      {"hint on the address bar", kColorOmniboxTextDimmed,
       kColorLocationBarBackground, 4.5f},
      {"search icon on the address bar", kColorOmniboxResultsIcon,
       kColorLocationBarBackground, 3.0f},
      // A focused address bar takes the drop-down's colour. The hint is not
      // shown there (BrowserFrameHintTest.AnySearchEngine); the icon is.
      {"search icon on the focused address bar", kColorOmniboxResultsIcon,
       kColorOmniboxResultsBackground, 3.0f},
      {"focus ring on the toolbar", ui::kColorFocusableBorderFocused,
       kColorToolbar, 3.0f},
      {"focus ring on the strip", kColorTabFocusRingInactive,
       ui::kColorFrameActive, 3.0f},
      {"focus ring on the address bar", ui::kColorFocusableBorderFocused,
       kColorLocationBarBackground, 3.0f},
  };
  for (ColorMode mode : {ColorMode::kLight, ColorMode::kDark}) {
    SetSystemMode(mode);
    const char* mode_name = mode == ColorMode::kLight ? "light" : "dark";
    SCOPED_TRACE(mode_name);
    ASSERT_EQ(key().color_mode, mode);
    ASSERT_TRUE(IsDefaultFrameAppearance(key()));
    for (const Pair& pair : kPairs) {
      const SkColor background = colours()->GetColor(pair.background);
      const SkColor foreground = color_utils::GetResultingPaintColor(
          colours()->GetColor(pair.foreground), background);
      const float ratio = color_utils::GetContrastRatio(foreground, background);
      const std::string line = base::StringPrintf(
          "frame contrast %s: %s: #%06X on #%06X = %.2f:1 (minimum %.1f:1)",
          mode_name, pair.name, foreground & 0xFFFFFF, background & 0xFFFFFF,
          ratio, pair.minimum);
      LOG(WARNING) << line;
      EXPECT_GE(ratio, pair.minimum) << line;
    }
  }
}

// --- The address bar's hint (design D4) -------------------------------------

class BrowserFrameHintTest : public BrowserFrameTest {
 protected:
  OmniboxViewViews* omnibox() {
    return browser_view()->GetLocationBarView()->omnibox_view();
  }
  TemplateURLService* search_engines() {
    TemplateURLService* service =
        TemplateURLServiceFactory::GetForProfile(browser()->GetProfile());
    search_test_utils::WaitForTemplateURLServiceToLoad(service);
    return service;
  }
  // Opens a new tab and moves the focus from the address bar to the page.
  void OpenNewTabAndBlur() {
    chrome::NewTab(browser(), NewTabTypes::kNewTabCommand);
    content::WebContents* page =
        browser()->tab_strip_model()->GetActiveWebContents();
    ASSERT_TRUE(content::WaitForLoadStop(page));
    page->Focus();
    ASSERT_FALSE(omnibox()->HasFocus());
    ASSERT_TRUE(omnibox()->GetText().empty());
  }
  std::u16string Hint() { return std::u16string(omnibox()->GetPlaceholderText()); }
};

// covers: browser-frame/address-bar-hint#any-search-engine
IN_PROC_BROWSER_TEST_F(BrowserFrameHintTest, AnySearchEngine) {
  OpenNewTabAndBlur();
  const std::u16string hint =
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_OMNIBOX_HINT);
  const TemplateURL* first = search_engines()->GetDefaultSearchProvider();
  ASSERT_TRUE(first);
  EXPECT_EQ(Hint(), hint);
  EXPECT_EQ(Hint().find(first->short_name()), std::u16string::npos);

  TemplateURLData data;
  data.SetShortName(u"Test search");
  data.SetKeyword(u"search.test");
  data.SetURL("https://search.test/search?q={searchTerms}");
  TemplateURL* engine =
      search_engines()->Add(std::make_unique<TemplateURL>(data));
  ASSERT_TRUE(engine);
  search_engines()->SetUserSelectedDefaultSearchProvider(engine);
  OpenNewTabAndBlur();
  EXPECT_EQ(Hint(), hint);
  EXPECT_EQ(Hint().find(u"Test search"), std::u16string::npos);

  // The search-engine hint shows only on a blurred address bar, never on a
  // focused one, which takes the drop-down's colour. So the contrast check
  // measures the hint on the resting bar only.
  LocationBarView* location_bar = browser_view()->GetLocationBarView();
  EXPECT_TRUE(omnibox::ShouldShowPlaceholderText(
      location_bar, /*in_popup_state_transition=*/false,
      /*aim_button_visible=*/false, /*aim_hint_currently_shown=*/false));
  chrome::FocusLocationBar(browser());
  ASSERT_TRUE(
      location_bar->GetOmniboxController()->edit_model()->is_caret_visible());
  EXPECT_FALSE(omnibox::ShouldShowPlaceholderText(
      location_bar, /*in_popup_state_transition=*/false,
      /*aim_button_visible=*/false, /*aim_hint_currently_shown=*/false));
}

// covers: browser-frame/address-bar-hint#keyword-mode
// A starter-pack keyword whose hint Chromium defines (@bookmarks: "Search
// bookmarks"). Chromium shows keyword hints only with the history-embeddings
// "omnibox scoped" parameter, so the test turns it on, as Chromium's own
// tests do; the hint shown is Chromium's own string.
class BrowserFrameKeywordHintTest : public BrowserFrameHintTest {
 protected:
  history_embeddings::ScopedFeatureParametersForTesting parameters_{
      base::BindOnce([](history_embeddings::FeatureParameters& parameters) {
        parameters.omnibox_scoped = true;
      })};
};

IN_PROC_BROWSER_TEST_F(BrowserFrameKeywordHintTest, KeywordMode) {
  search_engines();
  chrome::FocusLocationBar(browser());
  omnibox()->SetUserText(u"@bookmarks", /*update_popup=*/true);
  ui_test_utils::WaitForAutocompleteDone(browser());
  // The Tab key, delivered to the address bar as the focus manager does once
  // the omnibox has claimed it (OmniboxViewViews::SkipDefaultKeyEventProcessing).
  ASSERT_TRUE(omnibox()->HasFocus());
  static_cast<views::View*>(omnibox())->OnKeyPressed(
      ui::KeyEvent(ui::EventType::kKeyPressed, ui::VKEY_TAB, ui::EF_NONE));
  ASSERT_TRUE(browser_view()
                  ->GetLocationBarView()
                  ->GetOmniboxController()
                  ->edit_model()
                  ->is_keyword_selected());
  EXPECT_EQ(Hint(), l10n_util::GetStringUTF16(
                        IDS_OMNIBOX_BOOKMARKS_SCOPE_PLACEHOLDER_TEXT));
}

#if BUILDFLAG(IS_LINUX)
// On Linux the interface language comes from the environment (LANGUAGE), as
// in new_tab_page_browsertest.cc.
class BrowserFrameLanguageTest : public BrowserFrameHintTest {
 public:
  explicit BrowserFrameLanguageTest(const char* language) {
    environment_->SetVar("LANGUAGE", language);
  }
  ~BrowserFrameLanguageTest() override { environment_->UnSetVar("LANGUAGE"); }

 private:
  std::unique_ptr<base::Environment> environment_ = base::Environment::Create();
};

class BrowserFrameVietnameseTest : public BrowserFrameLanguageTest {
 public:
  BrowserFrameVietnameseTest() : BrowserFrameLanguageTest("vi") {}
};

// covers: browser-frame/address-bar-hint#vietnamese
IN_PROC_BROWSER_TEST_F(BrowserFrameVietnameseTest, Vietnamese) {
  ASSERT_EQ(g_browser_process->GetApplicationLocale(), "vi");
  OpenNewTabAndBlur();
  EXPECT_EQ(Hint(), u"Tìm kiếm hoặc nhập địa chỉ");
}

class BrowserFrameEnglishTest : public BrowserFrameLanguageTest {
 public:
  BrowserFrameEnglishTest() : BrowserFrameLanguageTest("en-US") {}
};

// covers: browser-frame/address-bar-hint#english
IN_PROC_BROWSER_TEST_F(BrowserFrameEnglishTest, English) {
  ASSERT_EQ(g_browser_process->GetApplicationLocale(), "en-US");
  OpenNewTabAndBlur();
  EXPECT_EQ(Hint(), u"Search or type an address");
}
#endif  // BUILDFLAG(IS_LINUX)

// --- The frame's icons (design D1) ------------------------------------------
//
// Chromium's buttons name Chromium's icons; the copy step replaced those
// files with VietBrowser's. So each button's icon is rendered and compared,
// pixel for pixel, with VietBrowser's own copy of the icon it should show
// (//vietbrowser/browser/frame:vector_icons, generated from the same source).

constexpr int kIconRenderSize = 20;

// An icon drawn at 20 dip in black, at scale 1.
SkBitmap Render(const gfx::VectorIcon& icon) {
  return gfx::CreateVectorIcon(icon, kIconRenderSize, SK_ColorBLACK)
      .GetRepresentation(1.0f)
      .GetBitmap();
}

bool DrawTheSame(const gfx::VectorIcon& a, const gfx::VectorIcon& b) {
  return gfx::BitmapsAreEqual(Render(a), Render(b));
}

// The image a button shows in `state`, or null if it is not a vector icon.
const ui::ImageModel* ImageOf(
    views::LabelButton* button,
    views::Button::ButtonState state = views::Button::STATE_NORMAL) {
  const std::optional<ui::ImageModel>& model = button->GetImageModel(state);
  return model.has_value() && model->IsVectorIcon() ? &*model : nullptr;
}

const gfx::VectorIcon* IconOf(
    views::LabelButton* button,
    views::Button::ButtonState state = views::Button::STATE_NORMAL) {
  const ui::ImageModel* image = ImageOf(button, state);
  return image ? image->GetVectorIcon().vector_icon() : nullptr;
}

bool Shows(views::LabelButton* button, const gfx::VectorIcon& expected) {
  const gfx::VectorIcon* shown = button ? IconOf(button) : nullptr;
  return shown && DrawTheSame(*shown, expected);
}

void ExpectIcon(const char* name,
                views::LabelButton* button,
                const gfx::VectorIcon& expected) {
  SCOPED_TRACE(name);
  ASSERT_TRUE(button) << "no button";
  const gfx::VectorIcon* shown = IconOf(button);
  ASSERT_TRUE(shown) << "the button's image is not a vector icon";
  EXPECT_TRUE(DrawTheSame(*shown, expected))
      << shown->name << " draws differently from " << expected.name;
}

// A bitmap mirrored left to right.
SkBitmap Mirror(const SkBitmap& in) {
  SkBitmap out;
  out.allocN32Pixels(in.width(), in.height());
  for (int y = 0; y < in.height(); ++y) {
    for (int x = 0; x < in.width(); ++x) {
      *out.getAddr32(in.width() - 1 - x, y) = *in.getAddr32(x, y);
    }
  }
  return out;
}

// The largest difference in coverage between two black renders, 0 to 255.
int LargestDifference(const SkBitmap& a, const SkBitmap& b) {
  if (a.dimensions() != b.dimensions()) {
    return 256;
  }
  int largest = 0;
  for (int y = 0; y < a.height(); ++y) {
    for (int x = 0; x < a.width(); ++x) {
      const int a_alpha = static_cast<int>(SkColorGetA(a.getColor(x, y)));
      const int b_alpha = static_cast<int>(SkColorGetA(b.getColor(x, y)));
      largest = std::max(largest, std::abs(a_alpha - b_alpha));
    }
  }
  return largest;
}

// Two renders of one shape drawn from mirrored coordinates may differ in
// anti-aliasing by a few levels; different arrows differ by far more.
constexpr int kSameShape = 0x30;

// What a toolbar button draws for its icon: the icon (Skia mirrors one marked
// FLIPS_IN_RTL in a right-to-left interface), mirrored again when the button
// flips its canvas in a right-to-left interface, as View::Paint does.
SkBitmap Drawn(views::LabelButton* button) {
  const gfx::VectorIcon* icon = IconOf(button);
  CHECK(icon);
  const SkBitmap image = Render(*icon);
  return button->GetFlipCanvasOnPaintForRTLUI() && base::i18n::IsRTL()
             ? Mirror(image)
             : image;
}

class BrowserFrameIconTest : public BrowserFrameTest {
 protected:
  void SetUpOnMainThread() override {
    BrowserFrameTest::SetUpOnMainThread();
    ASSERT_TRUE(embedded_test_server()->Start());
  }

  ToolbarButtonProvider* buttons(BrowserWindowInterface* b = nullptr) {
    return browser_view(b)->toolbar_button_provider();
  }
  views::LabelButton* back(BrowserWindowInterface* b = nullptr) {
    return buttons(b)->GetBackButton();
  }
  views::LabelButton* forward(BrowserWindowInterface* b = nullptr) {
    return browser_view(b)->toolbar()->forward_button();
  }
  ReloadButton* reload() { return browser_view()->toolbar()->reload_button(); }
  views::LabelButton* menu() {
    return static_cast<AppMenuButton*>(buttons()->GetAppMenuControl());
  }
  PinnedToolbarActionsContainer* pinned() {
    return static_cast<PinnedToolbarActionsContainer*>(
        buttons()->GetPinnedToolbarActions());
  }
  views::LabelButton* new_tab_button() {
    return views::ElementTrackerViews::GetInstance()
        ->GetFirstMatchingViewAs<views::LabelButton>(
            kNewTabButtonElementId,
            views::ElementTrackerViews::GetContextForView(browser_view()));
  }
  views::LabelButton* tab_close_button() {
    return browser_view()->horizontal_tab_strip_for_testing()->tab_at(0)
        ->close_button();
  }
  page_actions::PageActionView* star() {
    return browser_view()
        ->GetLocationBarView()
        ->page_action_container()
        ->GetPageActionView(kActionBookmarkThisTab);
  }
  views::LabelButton* address_bar_icon() {
    return browser_view()->GetLocationBarView()->location_icon_view();
  }
  GURL page(const char* path = "/title1.html") {
    return embedded_test_server()->GetURL(path);
  }
};

// covers: browser-frame/vietsoft-icons-in-the-frame#icons-in-a-new-window
IN_PROC_BROWSER_TEST_F(BrowserFrameIconTest, IconsInANewWindow) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), page()));

  ExpectIcon("back", back(), kVietbrowserFrameBackIcon);
  ExpectIcon("forward", forward(), kVietbrowserFrameForwardIcon);
  ASSERT_EQ(reload()->GetVisibleMode(), ReloadButton::Mode::kReload);
  ExpectIcon("reload", reload(), kVietbrowserFrameReloadIcon);
  reload()->ChangeMode(ReloadButton::Mode::kStop, /*force=*/true);
  ExpectIcon("stop", reload(), kVietbrowserFrameStopIcon);
  reload()->ChangeMode(ReloadButton::Mode::kReload, /*force=*/true);
  ExpectIcon("menu", menu(), kVietbrowserFrameMenuIcon);
  ExpectIcon("bookmarks", pinned()->GetButtonFor(kActionSidePanelShowBookmarks),
             kVietbrowserFrameBookmarksIcon);
  ExpectIcon("download", pinned()->GetButtonFor(kActionShowDownloads),
             kVietbrowserFrameDownloadIcon);
  ExpectIcon("new tab", new_tab_button(), kVietbrowserFrameNewTabIcon);
  ExpectIcon("tab close", tab_close_button(), kVietbrowserFrameTabCloseIcon);

  // The star in the address bar, before and after the page is bookmarked.
  page_actions::PageActionView* bookmark_star = star();
  ASSERT_TRUE(bookmark_star);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return bookmark_star->GetVisible() && IconOf(bookmark_star);
  }));
  ExpectIcon("star", bookmark_star, kVietbrowserFrameStarIcon);
  bookmarks::BookmarkModel* bookmark_model =
      BookmarkModelFactory::GetForBrowserContext(browser()->GetProfile());
  bookmarks::test::WaitForBookmarkModelToLoad(bookmark_model);
  bookmarks::AddIfNotBookmarked(bookmark_model, page(), u"Page");
  EXPECT_TRUE(base::test::RunUntil([&] {
    return Shows(bookmark_star, kVietbrowserFrameStarActiveIcon);
  })) << "the star did not change to the filled star";

  // The search icon at the start of an empty address bar.
  chrome::NewTab(browser(), NewTabTypes::kNewTabCommand);
  ASSERT_TRUE(content::WaitForLoadStop(
      browser()->tab_strip_model()->GetActiveWebContents()));
  ASSERT_TRUE(browser_view()->GetLocationBarView()->omnibox_view()
                  ->GetText().empty());
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return Shows(address_bar_icon(), kVietbrowserFrameSearchIcon); }))
      << "the empty address bar does not show the search icon";
  // Drawn straight on the bar, as in the owner's screenshot: no tinted disc
  // behind it, whether or not the bar has the focus.
  const ui::ColorProvider* icon_colours = address_bar_icon()->GetColorProvider();
  ASSERT_TRUE(address_bar_icon()->background());
  EXPECT_EQ(SkColorGetA(address_bar_icon()->background()->color()
                            .ResolveToSkColor(icon_colours)),
            SK_AlphaTRANSPARENT);
}

// The control for the comparison above: against a different icon it reports
// a difference, so a pass means the icons match.
IN_PROC_BROWSER_TEST_F(BrowserFrameIconTest, ComparisonFindsADifferentIcon) {
  ASSERT_TRUE(Shows(back(), kVietbrowserFrameBackIcon));
  EXPECT_FALSE(Shows(back(), kVietbrowserFrameForwardIcon));
  EXPECT_FALSE(Shows(back(), kVietbrowserFrameReloadIcon));
  ASSERT_TRUE(Shows(menu(), kVietbrowserFrameMenuIcon));
  EXPECT_FALSE(Shows(menu(), kVietbrowserFrameSearchIcon));
  ASSERT_TRUE(Shows(new_tab_button(), kVietbrowserFrameNewTabIcon));
  EXPECT_FALSE(Shows(new_tab_button(), kVietbrowserFrameTabCloseIcon));
}

// covers: browser-frame/vietsoft-icons-in-the-frame#menu-button
IN_PROC_BROWSER_TEST_F(BrowserFrameIconTest, MenuButton) {
  ExpectIcon("menu", menu(), kVietbrowserFrameMenuIcon);
  EXPECT_EQ(menu()->GetViewAccessibility().GetCachedName(),
            l10n_util::GetStringUTF16(IDS_ACCNAME_APP));
}

// covers: browser-frame/vietsoft-icons-in-the-frame#right-to-left-language
// A window opened while the interface is in Hebrew. The back button draws
// the forward arrow's shape (pointing right) and the forward button the back
// arrow's (pointing left); neither draws what it draws left to right.
IN_PROC_BROWSER_TEST_F(BrowserFrameIconTest, RightToLeftLanguage) {
  const SkBitmap back_ltr = Drawn(back());
  const SkBitmap forward_ltr = Drawn(forward());
  ASSERT_TRUE(gfx::BitmapsAreEqual(back_ltr, Render(kVietbrowserFrameBackIcon)));
  ASSERT_TRUE(
      gfx::BitmapsAreEqual(forward_ltr, Render(kVietbrowserFrameForwardIcon)));

  base::test::ScopedRestoreICUDefaultLocale hebrew("he");
  ASSERT_TRUE(base::i18n::IsRTL());
  BrowserWindowInterface* rtl_window = CreateBrowser(browser()->GetProfile());
  EXPECT_TRUE(back(rtl_window)->GetFlipCanvasOnPaintForRTLUI());
  const SkBitmap back_rtl = Drawn(back(rtl_window));
  const SkBitmap forward_rtl = Drawn(forward(rtl_window));

  // Exactly the left-to-right drawings, mirrored.
  EXPECT_TRUE(gfx::BitmapsAreEqual(back_rtl, Mirror(back_ltr)));
  EXPECT_TRUE(gfx::BitmapsAreEqual(forward_rtl, Mirror(forward_ltr)));
  // The same arrows as the other button's, left to right.
  const int back_as_forward = LargestDifference(back_rtl, forward_ltr);
  const int forward_as_back = LargestDifference(forward_rtl, back_ltr);
  LOG(WARNING) << "right to left: back differs from forward by "
               << back_as_forward << ", forward from back by "
               << forward_as_back << " (of 255)";
  EXPECT_LE(back_as_forward, kSameShape);
  EXPECT_LE(forward_as_back, kSameShape);
  // And not what they draw left to right.
  EXPECT_GT(LargestDifference(back_rtl, back_ltr), kSameShape);
  EXPECT_GT(LargestDifference(forward_rtl, forward_ltr), kSameShape);
}

// covers: browser-frame/vietsoft-icons-in-the-frame#button-states
IN_PROC_BROWSER_TEST_F(BrowserFrameIconTest, ButtonStates) {
  SetSystemMode(ColorMode::kLight);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), page("/title1.html")));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), page("/title2.html")));
  ASSERT_FALSE(browser()->tab_strip_model()->GetActiveWebContents()
                   ->GetController()
                   .CanGoForward());

  struct Expected {
    const char* name;
    raw_ptr<views::LabelButton> button;
    views::Button::ButtonState state;
    ui::ColorId colour;
    SkColor value;
  };
  const Expected kExpected[] = {
      {"forward", forward(), views::Button::STATE_DISABLED,
       kColorToolbarButtonIconInactive,
       SkColorSetA(kForegroundLight, kDisabledAlpha)},
      {"back", back(), views::Button::STATE_NORMAL, kColorToolbarButtonIcon,
       kForegroundLight},
      {"reload", reload(), views::Button::STATE_NORMAL,
       kColorToolbarButtonIcon, kForegroundLight},
  };
  for (const Expected& expected : kExpected) {
    SCOPED_TRACE(expected.name);
    EXPECT_EQ(expected.button->GetState(), expected.state);
    const ui::ImageModel* image = ImageOf(expected.button, expected.state);
    ASSERT_TRUE(image);
    const SkColor drawn =
        image->GetVectorIcon().color().ResolveToSkColor(colours());
    EXPECT_EQ(drawn, colours()->GetColor(expected.colour));
    EXPECT_EQ(drawn, expected.value)
        << "#" << std::hex << drawn << ", expected #" << expected.value;
  }
}

// --- The tab and address-bar shapes (design D3) -----------------------------

class BrowserFrameShapeTest : public BrowserFrameTest {
 protected:
  Tab* tab(int index) {
    return browser_view()->horizontal_tab_strip_for_testing()->tab_at(index);
  }
  SkPath ActiveTabOutline(Tab* active) {
    return active->tab_style_views()->GetPath(
        TabStyle::PathType::kActiveTab, 1.0f,
        {.render_units = TabStyle::RenderUnits::kDips});
  }
  SkColor Strip() {
    return colours()->GetColor(window()->ShouldPaintAsActive()
                                   ? ui::kColorFrameActive
                                   : ui::kColorFrameInactive);
  }
  // The colour at the middle of a tab's background, painted over the strip.
  SkColor TabFill(Tab* t) {
    gfx::Canvas canvas(t->size(), 1.0f, /*is_opaque=*/true);
    canvas.DrawColor(Strip());
    t->tab_style_views()->PaintTab(&canvas);
    return canvas.GetBitmap().getColor(t->width() / 2, t->height() / 2);
  }
};

// covers: browser-frame/rounded-active-tab-without-curved-feet#active-tab-outline
IN_PROC_BROWSER_TEST_F(BrowserFrameShapeTest, ActiveTabOutline) {
  Tab* active = tab(0);
  ASSERT_TRUE(active->IsActive());
  const SkPath outline = ActiveTabOutline(active);
  const SkRect bounds = outline.getBounds();

  // Its only curves are two arcs (Skia writes an arc as a conic), at the top.
  std::vector<SkRect> arcs;
  SkPath::Iter iter(outline, /*forceClose=*/false);
  while (std::optional<SkPath::IterRec> rec = iter.next()) {
    EXPECT_NE(rec->fVerb, SkPathVerb::kQuad);
    EXPECT_NE(rec->fVerb, SkPathVerb::kCubic);
    if (rec->fVerb == SkPathVerb::kConic) {
      arcs.push_back(SkRect::BoundsOrEmpty(rec->fPoints));
    }
  }
  ASSERT_EQ(arcs.size(), 2u) << "the outline has curves other than its top "
                                "corners";
  std::sort(arcs.begin(), arcs.end(),
            [](const SkRect& a, const SkRect& b) { return a.left() < b.left(); });
  for (const SkRect& arc : arcs) {
    // A quarter circle's end and control points span its radius both ways.
    // The radius is 8 dip at the stroke's outer edge, less half the stroke
    // at its centre, where the outline runs.
    EXPECT_FLOAT_EQ(arc.width(), arc.height());
    EXPECT_GE(arc.width(), 7.5f);
    EXPECT_LE(arc.width(), 8.0f);
    EXPECT_FLOAT_EQ(arc.top(), bounds.top());
  }

  // It lies within the tab's own width, ...
  EXPECT_GE(bounds.left(), 0.0f);
  EXPECT_LE(bounds.right(), active->width());
  // ... and sits flat: just above the toolbar there is no fill outside the
  // tab's body, where Chromium's outward curves were.
  const float body_left = arcs[0].left();
  const float body_right = arcs[1].right();
  const float above_toolbar =
      bounds.bottom() -
      GetLayoutConstant(LayoutConstant::kTabstripToolbarOverlap) - 2.0f;
  EXPECT_TRUE(outline.contains(body_left + 1.0f, above_toolbar));
  EXPECT_TRUE(outline.contains(body_right - 1.0f, above_toolbar));
  EXPECT_FALSE(outline.contains(body_left - 1.0f, above_toolbar));
  EXPECT_FALSE(outline.contains(body_right + 1.0f, above_toolbar));
}

// covers: browser-frame/rounded-active-tab-without-curved-feet#inactive-tab
IN_PROC_BROWSER_TEST_F(BrowserFrameShapeTest, InactiveTab) {
  SetSystemMode(ColorMode::kLight);
  chrome::NewTab(browser(), NewTabTypes::kNewTabCommand);
  ASSERT_EQ(browser()->tab_strip_model()->count(), 2);
  Tab* inactive = tab(0);
  ASSERT_FALSE(inactive->IsActive());
  EXPECT_EQ(TabFill(inactive), Strip());

  const gfx::Point inside(inactive->width() / 2, inactive->height() / 3);
  inactive->OnMouseEntered(ui::MouseEvent(ui::EventType::kMouseEntered, inside,
                                          inside, ui::EventTimeForNow(),
                                          ui::EF_NONE, ui::EF_NONE));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return inactive->GetHoverAnimationValue() == 1.0; }));
  const SkColor hovered = TabFill(inactive);
  EXPECT_NE(hovered, Strip());
  EXPECT_EQ(hovered, kHoverLight)
      << "#" << std::hex << hovered << ", expected #" << kHoverLight;
}

// covers: browser-frame/rounded-active-tab-without-curved-feet#tab-height
// A tab's view also holds the strip's top padding and the line it overlaps
// the toolbar by; the tab itself is what lies between them.
IN_PROC_BROWSER_TEST_F(BrowserFrameShapeTest, TabHeight) {
  BrowserWindowInterface* new_window = CreateBrowser(browser()->GetProfile());
  Tab* t =
      browser_view(new_window)->horizontal_tab_strip_for_testing()->tab_at(0);
  const int padding = GetLayoutConstant(LayoutConstant::kTabStripPadding);
  const int overlap =
      GetLayoutConstant(LayoutConstant::kTabstripToolbarOverlap);
  EXPECT_EQ(t->height() - padding - overlap, 30);
  // The drawn tab starts at the padding.
  const float stroke = t->tab_style_views()->GetStrokeThickness();
  EXPECT_FLOAT_EQ(ActiveTabOutline(t).getBounds().top(),
                  padding + stroke / 2.0f);
}

// covers: browser-frame/pill-shaped-address-bar#address-bar-shape
IN_PROC_BROWSER_TEST_F(BrowserFrameShapeTest, AddressBarShape) {
  LocationBarView* location_bar = browser_view()->GetLocationBarView();
  views::View* button = browser_view()->toolbar_button_provider()
                            ->GetBackButton();
  EXPECT_EQ(location_bar->GetBorderRadius() * 2, location_bar->height());
  EXPECT_EQ(location_bar->height(), button->height());
  EXPECT_EQ(location_bar->height(),
            GetLayoutConstant(LayoutConstant::kToolbarButtonHeight));
}

// --- The default toolbar buttons (design D5) --------------------------------

class BrowserFrameButtonsTest : public BrowserFrameTest {
 protected:
  // Under the headless platform a test window is 500 dip wide, and the
  // toolbar moves buttons that do not fit into its overflow menu: the window
  // first gets the review captures' size.
  void SetUpOnMainThread() override {
    BrowserFrameTest::SetUpOnMainThread();
    browser()->GetWindow()->SetBounds(gfx::Rect(0, 0, 1280, 860));
    views::test::RunScheduledLayout(browser_view());
  }
  PinnedToolbarActionsModel* model() {
    return PinnedToolbarActionsModel::Get(browser()->GetProfile());
  }
  PinnedToolbarActionsContainer* pinned() {
    return static_cast<PinnedToolbarActionsContainer*>(
        browser_view()->toolbar_button_provider()->GetPinnedToolbarActions());
  }
  views::View* button_for(actions::ActionId id) {
    views::View* button = pinned()->GetButtonFor(id);
    return button && button->GetVisible() ? button : nullptr;
  }
};

// covers: browser-frame/bookmarks-and-download-buttons-shown-by-default#new-profile
IN_PROC_BROWSER_TEST_F(BrowserFrameButtonsTest, NewProfile) {
  // The overlay names the preference itself (design D5): it is Chromium's.
  EXPECT_STREQ(kPinnedActionsPref, prefs::kPinnedActions);

  EXPECT_TRUE(model()->Contains(kActionSidePanelShowBookmarks));
  EXPECT_TRUE(model()->Contains(kActionShowDownloads));
  // The container animates buttons into place: wait for it to settle.
  ASSERT_TRUE(base::test::RunUntil([&] {
    views::View* b = button_for(kActionSidePanelShowBookmarks);
    views::View* d = button_for(kActionShowDownloads);
    return b && d && !b->size().IsEmpty() && !d->size().IsEmpty() &&
           !pinned()->GetAnimatingLayoutManager()->is_animating();
  })) << "the bookmarks and download buttons are not shown";
  views::View* bookmarks = button_for(kActionSidePanelShowBookmarks);
  views::View* download = button_for(kActionShowDownloads);
  views::View* menu = static_cast<AppMenuButton*>(
      browser_view()->toolbar_button_provider()->GetAppMenuControl());
  const int address_bar_end =
      browser_view()->GetLocationBarView()->GetBoundsInScreen().right();
  // Left to right: address bar, bookmarks, download, menu.
  EXPECT_LE(address_bar_end, bookmarks->GetBoundsInScreen().x());
  EXPECT_LT(bookmarks->GetBoundsInScreen().x(),
            download->GetBoundsInScreen().x());
  EXPECT_LT(download->GetBoundsInScreen().x(), menu->GetBoundsInScreen().x());
}

// covers: browser-frame/bookmarks-and-download-buttons-shown-by-default#bookmarks-button
IN_PROC_BROWSER_TEST_F(BrowserFrameButtonsTest, BookmarksButton) {
  auto* bookmarks = static_cast<views::Button*>(
      pinned()->GetButtonFor(kActionSidePanelShowBookmarks));
  ASSERT_TRUE(bookmarks);
  const SidePanelEntryKey bookmark_list(SidePanelEntryId::kBookmarks);
  SidePanelUI* side_panel = SidePanelUI::From(browser());
  ASSERT_FALSE(side_panel->IsSidePanelEntryShowing(bookmark_list));
  views::test::ButtonTestApi(bookmarks).NotifyClick(ui::MouseEvent(
      ui::EventType::kMousePressed, gfx::Point(), gfx::Point(),
      ui::EventTimeForNow(), ui::EF_LEFT_MOUSE_BUTTON,
      ui::EF_LEFT_MOUSE_BUTTON));
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return side_panel->IsSidePanelEntryShowing(bookmark_list); }))
      << "the side panel did not open with the bookmark list";
}

// covers: browser-frame/bookmarks-and-download-buttons-shown-by-default#unpinned-button
IN_PROC_BROWSER_TEST_F(BrowserFrameButtonsTest, PRE_UnpinnedButton) {
  ASSERT_TRUE(model()->Contains(kActionShowDownloads));
  model()->UpdatePinnedState(kActionShowDownloads, false);
  EXPECT_FALSE(model()->Contains(kActionShowDownloads));
  EXPECT_FALSE(button_for(kActionShowDownloads));
}

// After the restart the download button is still unpinned. It appears while a
// download is in progress: Show() is what the download toolbar controller
// runs when a download starts, as in Chromium.
IN_PROC_BROWSER_TEST_F(BrowserFrameButtonsTest, UnpinnedButton) {
  EXPECT_FALSE(model()->Contains(kActionShowDownloads));
  EXPECT_TRUE(model()->Contains(kActionSidePanelShowBookmarks));
  EXPECT_FALSE(button_for(kActionShowDownloads));

  DownloadToolbarUIController::From(browser())->Show();
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return button_for(kActionShowDownloads) != nullptr; }))
      << "the download button did not appear";
  EXPECT_FALSE(model()->Contains(kActionShowDownloads));
}

}  // namespace
}  // namespace vietbrowser
