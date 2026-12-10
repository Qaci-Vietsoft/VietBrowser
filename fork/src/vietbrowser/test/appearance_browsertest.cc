// Browser tests of VietBrowser's default browser colour (design D4) and the
// contrast of the colours derived from it (design D5).

#include <optional>
#include <string>
#include <utility>

#include "base/logging.h"
#include "base/strings/stringprintf.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search/background/ntp_custom_background_service_factory.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/webui/cr_components/theme_color_picker/theme_color_picker_handler.h"
#include "chrome/common/pref_names.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/policy/core/browser/browser_policy_connector.h"
#include "components/policy/core/common/mock_configuration_policy_provider.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_types.h"
#include "components/policy/policy_constants.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/mojom/themes.mojom.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/color/color_provider_manager.h"
#include "ui/gfx/color_utils.h"
#include "ui/native_theme/mock_os_settings_provider.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/widget/widget.h"
#include "vietbrowser/browser/appearance/vietsoft_colors.h"

namespace vietbrowser {
namespace {

using ColorMode = ui::ColorProviderKey::ColorMode;
using SchemeVariant = ui::ColorProviderKey::SchemeVariant;
using UserColorSource = ui::ColorProviderKey::UserColorSource;
using Variant = ui::mojom::BrowserColorVariant;

constexpr SkColor kGreen = SkColorSetRGB(0x0B, 0x80, 0x43);

class AppearanceTest : public InProcessBrowserTest {
 protected:
  ThemeService* themes() {
    return ThemeServiceFactory::GetForProfile(browser()->GetProfile());
  }
  views::Widget* window() {
    return BrowserView::GetBrowserViewForBrowser(browser())->GetWidget();
  }
  // The key the window builds its colours from.
  ui::ColorProviderKey key() { return window()->GetColorProviderKeyForTesting(); }
  const PrefService::Preference* pref(const char* name) {
    return browser()->GetProfile()->GetPrefs()->FindPreference(name);
  }

  // Checks that the profile uses VietBrowser's default: indigo, tonal spot,
  // with no setting written to the profile.
  void ExpectVietSoftDefault() {
    EXPECT_TRUE(pref(prefs::kUserColor)->IsDefaultValue());
    EXPECT_TRUE(pref(prefs::kBrowserColorVariant)->IsDefaultValue());
    EXPECT_EQ(themes()->GetUserColor(), std::make_optional(kVietSoftIndigo));
    EXPECT_EQ(themes()->GetBrowserColorVariant(), Variant::kTonalSpot);
    EXPECT_FALSE(themes()->GetIsGrayscale());
    EXPECT_FALSE(themes()->UsingPolicyTheme());
#if BUILDFLAG(IS_LINUX)
    // The GTK or Qt theme would replace the browser colour.
    EXPECT_TRUE(pref(prefs::kSystemTheme)->IsDefaultValue());
    EXPECT_FALSE(themes()->UsingSystemTheme());
#endif
    ui::ColorProviderKey window_key = key();
    EXPECT_EQ(window_key.user_color, std::make_optional(kVietSoftIndigo));
    EXPECT_EQ(window_key.user_color_source, UserColorSource::kAccent);
    EXPECT_EQ(window_key.scheme_variant,
              std::make_optional(SchemeVariant::kTonalSpot));
  }

  // Checks that the window's accents derive from the browser colour and are
  // not Chromium's own (the baseline colours of the same key), and that the
  // window frame and the toolbar take VietSoft greys instead
  // (add-vietbrowser-frame; the requirement as revised on 2026-12-10, owner's
  // answer "Neutral grey, indigo accents").
  void ExpectIndigoAccentsAndGreyFrame(SkColor frame, SkColor toolbar) {
    ui::ColorProviderKey chromium_key = key();
    chromium_key.user_color = std::nullopt;
    chromium_key.user_color_source = UserColorSource::kBaseline;
    chromium_key.scheme_variant = std::nullopt;
    const ui::ColorProvider* chromium =
        ui::ColorProviderManager::Get().GetColorProviderFor(chromium_key);
    const ui::ColorProvider* ours = window()->GetColorProvider();
    for (ui::ColorId id : {ui::ColorId(ui::kColorSysPrimary),
                           ui::ColorId(ui::kColorButtonBackgroundProminent)}) {
      EXPECT_NE(ours->GetColor(id), chromium->GetColor(id))
          << "colour id " << id << " is Chromium's";
    }
    EXPECT_EQ(ours->GetColor(ui::kColorFrameActive), frame);
    EXPECT_EQ(ours->GetColor(kColorToolbar), toolbar);
  }

  ui::MockOsSettingsProvider os_settings_;
};

// covers: visual-identity/default-browser-colour#new-profile-in-light-mode
IN_PROC_BROWSER_TEST_F(AppearanceTest, NewProfileInLightModeIsIndigo) {
  os_settings_.SetPreferredColorScheme(
      ui::NativeTheme::PreferredColorScheme::kLight);
  ExpectVietSoftDefault();
  EXPECT_EQ(key().color_mode, ColorMode::kLight);
  ExpectIndigoAccentsAndGreyFrame(SkColorSetRGB(0xEF, 0xEF, 0xF2), SK_ColorWHITE);
}

// covers: visual-identity/default-browser-colour#new-profile-in-dark-mode
IN_PROC_BROWSER_TEST_F(AppearanceTest, NewProfileInDarkModeIsIndigo) {
  os_settings_.SetPreferredColorScheme(
      ui::NativeTheme::PreferredColorScheme::kDark);
  ExpectVietSoftDefault();
  EXPECT_EQ(key().color_mode, ColorMode::kDark);
  ExpectIndigoAccentsAndGreyFrame(SK_ColorBLACK, SkColorSetRGB(0x1C, 0x1C, 0x1E));
}

// covers: visual-identity/default-browser-colour#user-chooses-another-colour
// The user picks a colour; it survives a restart. Then the user picks the grey
// theme; it survives the next restart.
IN_PROC_BROWSER_TEST_F(AppearanceTest, PRE_PRE_UsersChoiceSurvivesRestart) {
  themes()->SetUserColorAndBrowserColorVariant(kGreen, Variant::kNeutral);
  EXPECT_EQ(key().user_color, std::make_optional(kGreen));
}

IN_PROC_BROWSER_TEST_F(AppearanceTest, PRE_UsersChoiceSurvivesRestart) {
  EXPECT_EQ(themes()->GetUserColor(), std::make_optional(kGreen));
  EXPECT_EQ(themes()->GetBrowserColorVariant(), Variant::kNeutral);
  EXPECT_EQ(key().user_color, std::make_optional(kGreen));
  EXPECT_EQ(key().scheme_variant, std::make_optional(SchemeVariant::kNeutral));

  themes()->SetIsGrayscale(true);
  EXPECT_EQ(key().user_color_source, UserColorSource::kGrayscale);
}

IN_PROC_BROWSER_TEST_F(AppearanceTest, UsersChoiceSurvivesRestart) {
  EXPECT_TRUE(themes()->GetIsGrayscale());
  EXPECT_EQ(key().user_color_source, UserColorSource::kGrayscale);
}

// covers: visual-identity/default-browser-colour#reset-to-default
// Resetting (ThemeService::UseDefaultTheme, which Customize Chrome's "Reset"
// and settings' "Reset to default" call) returns to indigo from a chosen colour
// and from the grey theme.
IN_PROC_BROWSER_TEST_F(AppearanceTest, ResetReturnsToIndigo) {
  themes()->SetUserColorAndBrowserColorVariant(kGreen, Variant::kNeutral);
  ASSERT_EQ(themes()->GetUserColor(), std::make_optional(kGreen));
  themes()->UseDefaultTheme();
  ExpectVietSoftDefault();

  themes()->SetIsGrayscale(true);
  ASSERT_EQ(key().user_color_source, UserColorSource::kGrayscale);
  themes()->UseDefaultTheme();
  ExpectVietSoftDefault();
}

// Task 3.2 (design, Risks): the colour picker's "Default colour" swatch
// (ThemeColorPickerHandler::SetDefaultColor) writes an explicit transparent
// user colour. The user then gets Chromium's own colours, which the spec
// allows; resetting the appearance still returns to indigo.
IN_PROC_BROWSER_TEST_F(AppearanceTest, PickersDefaultSwatchChoosesChromiums) {
  mojo::PendingRemote<theme_color_picker::mojom::ThemeColorPickerHandler>
      handler_remote;
  mojo::PendingRemote<theme_color_picker::mojom::ThemeColorPickerClient>
      client_remote;
  // Kept open so that the handler's updates to the page have somewhere to go.
  mojo::PendingReceiver<theme_color_picker::mojom::ThemeColorPickerClient>
      client_receiver = client_remote.InitWithNewPipeAndPassReceiver();
  ThemeColorPickerHandler handler(
      handler_remote.InitWithNewPipeAndPassReceiver(), std::move(client_remote),
      NtpCustomBackgroundServiceFactory::GetForProfile(browser()->GetProfile()),
      browser()->tab_strip_model()->GetActiveWebContents());

  handler.SetDefaultColor();
  const PrefService::Preference* user_color = pref(prefs::kUserColor);
  EXPECT_FALSE(user_color->IsDefaultValue());
  EXPECT_EQ(user_color->GetValue()->GetInt(),
            static_cast<int>(SK_ColorTRANSPARENT));
  EXPECT_EQ(themes()->GetUserColor(), std::nullopt);
  EXPECT_TRUE(themes()->GetIsBaseline());
  EXPECT_EQ(key().user_color, std::nullopt);
  EXPECT_EQ(key().user_color_source, UserColorSource::kBaseline);

  handler.SetGreyDefaultColor();
  EXPECT_TRUE(themes()->GetIsGrayscale());

  themes()->UseDefaultTheme();
  ExpectVietSoftDefault();
}

// covers: visual-identity/readable-browser-colours#contrast-check
// The pairs of design D5, in light and dark mode. Each pair's ratio is printed
// for the gate record (run with --test-launcher-print-test-stdio=always).
IN_PROC_BROWSER_TEST_F(AppearanceTest, DerivedColoursMeetContrastMinimums) {
  struct Pair {
    const char* name;
    ui::ColorId foreground;
    ui::ColorId background;
    float minimum;
  };
  const Pair kPairs[] = {
      {"toolbar text on toolbar", kColorToolbarText, kColorToolbar, 4.5f},
      {"toolbar icons on toolbar", kColorToolbarButtonIcon, kColorToolbar,
       3.0f},
      {"active-tab text on active tab", kColorTabForegroundActiveFrameActive,
       kColorTabBackgroundActiveFrameActive, 4.5f},
      {"inactive-tab text on frame", kColorTabForegroundInactiveFrameActive,
       ui::kColorFrameActive, 4.5f},
      {"omnibox text on omnibox", kColorOmniboxText,
       kColorLocationBarBackground, 4.5f},
      {"prominent-button text on prominent button",
       ui::kColorButtonForegroundProminent, ui::kColorButtonBackgroundProminent,
       4.5f},
      {"focus ring on toolbar", ui::kColorFocusableBorderFocused, kColorToolbar,
       3.0f},
      {"focus ring on omnibox", ui::kColorFocusableBorderFocused,
       kColorLocationBarBackground, 3.0f},
  };
  const std::pair<ThemeService::BrowserColorScheme, ColorMode> kModes[] = {
      {ThemeService::BrowserColorScheme::kLight, ColorMode::kLight},
      {ThemeService::BrowserColorScheme::kDark, ColorMode::kDark},
  };

  for (const auto& [scheme, mode] : kModes) {
    themes()->SetBrowserColorScheme(scheme);
    const char* mode_name = mode == ColorMode::kLight ? "light" : "dark";
    SCOPED_TRACE(mode_name);
    ASSERT_EQ(key().color_mode, mode);
    ASSERT_EQ(key().user_color, std::make_optional(kVietSoftIndigo));
    const ui::ColorProvider* colours = window()->GetColorProvider();
    const SkColor frame = colours->GetColor(ui::kColorFrameActive);
    for (const Pair& pair : kPairs) {
      SkColor background = colours->GetColor(pair.background);
      if (SkColorGetA(background) != SK_AlphaOPAQUE) {
        background = color_utils::GetResultingPaintColor(background, frame);
      }
      const SkColor foreground = color_utils::GetResultingPaintColor(
          colours->GetColor(pair.foreground), background);
      const float ratio = color_utils::GetContrastRatio(foreground, background);
      const std::string line = base::StringPrintf(
          "contrast %s: %s: #%06X on #%06X = %.2f:1 (minimum %.1f:1)",
          mode_name, pair.name, foreground & 0xFFFFFF, background & 0xFFFFFF,
          ratio, pair.minimum);
      LOG(WARNING) << line;
      EXPECT_GE(ratio, pair.minimum) << line;
    }
  }
}

// covers: visual-identity/policy-colour-takes-precedence#theme-colour-set-by-policy
class AppearancePolicyTest : public AppearanceTest {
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

IN_PROC_BROWSER_TEST_F(AppearancePolicyTest, PolicyColourWins) {
  ASSERT_TRUE(themes()->UsingPolicyTheme());
  EXPECT_EQ(themes()->GetPolicyThemeColor(), kGreen);
  EXPECT_EQ(key().user_color, std::make_optional(kGreen));
  EXPECT_NE(key().user_color, std::make_optional(kVietSoftIndigo));

  // Resetting does not remove the policy colour.
  themes()->UseDefaultTheme();
  EXPECT_EQ(key().user_color, std::make_optional(kGreen));
}

}  // namespace
}  // namespace vietbrowser
