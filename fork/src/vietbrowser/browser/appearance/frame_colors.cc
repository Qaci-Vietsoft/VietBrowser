#include "vietbrowser/browser/appearance/frame_colors.h"

#include <initializer_list>

#include "chrome/browser/ui/color/chrome_color_id.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/color/color_id.h"
#include "ui/color/color_mixer.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/color/color_recipe.h"
#include "ui/color/system_theme.h"
#include "vietbrowser/browser/appearance/vietsoft_colors.h"

namespace vietbrowser {

namespace {

// One mode's colours, from design/vietsoft/tokens.css (design D2).
struct FramePalette {
  SkColor strip;              // the tab strip and the window frame
  SkColor tab_hover;          // an inactive tab under the pointer
  SkColor toolbar;            // the active tab and the toolbar
  SkColor foreground;         // icons, tab titles and address text
  SkColor location_bar;       // the address bar
  SkColor location_bar_hover;
  SkColor line;               // the address bar's edge, tab dividers, the
                              // line above the page
  SkColor hint;               // the address bar's hint and search icon
  SkColor focus;              // keyboard focus and the focused address bar
  SkColor selection;          // selected text in the address bar
};

constexpr FramePalette kLight = {
    .strip = SkColorSetRGB(0xEF, 0xEF, 0xF2),               // muted
    .tab_hover = SkColorSetRGB(0xE0, 0xE0, 0xE5),           // border
    .toolbar = SkColorSetRGB(0xFF, 0xFF, 0xFF),             // card
    .foreground = SkColorSetRGB(0x1D, 0x1D, 0x1F),          // heading
    .location_bar = SkColorSetRGB(0xF5, 0xF5, 0xF7),        // bg
    .location_bar_hover = SkColorSetRGB(0xEF, 0xEF, 0xF2),  // muted
    .line = SkColorSetRGB(0xE0, 0xE0, 0xE5),                // border
    .hint = SkColorSetRGB(0x62, 0x62, 0x67),                // muted-fg
    .focus = kVietSoftIndigo,                               // ring
    .selection = SkColorSetRGB(0xDC, 0xDA, 0xF7),           // indigo tint
};

constexpr FramePalette kDark = {
    .strip = SkColorSetRGB(0x00, 0x00, 0x00),               // bg
    .tab_hover = SkColorSetRGB(0x2C, 0x2C, 0x2E),           // muted
    .toolbar = SkColorSetRGB(0x1C, 0x1C, 0x1E),             // card
    .foreground = SkColorSetRGB(0xF5, 0xF5, 0xF7),          // heading
    .location_bar = SkColorSetRGB(0x2C, 0x2C, 0x2E),        // muted
    .location_bar_hover = SkColorSetRGB(0x38, 0x38, 0x3A),  // border
    .line = SkColorSetRGB(0x38, 0x38, 0x3A),                // border
    .hint = SkColorSetRGB(0xA1, 0xA1, 0xA6),                // muted-fg
    .focus = SkColorSetRGB(0xA5, 0xA4, 0xF7),               // ring
    .selection = SkColorSetRGB(0x3F, 0x3D, 0x9E),           // indigo tint
};

// Disabled toolbar icons: the foreground at 38% opacity.
constexpr SkAlpha kDisabledAlpha = 0x61;

// Chromium's and ui's colour ids are different enums: the list names the
// common type.
void SetAll(ui::ColorMixer& mixer,
            std::initializer_list<ui::ColorId> ids,
            SkColor colour) {
  for (ui::ColorId id : ids) {
    mixer[id] = {colour};
  }
}

}  // namespace

bool IsDefaultFrameAppearance(const ui::ColorProviderKey& key) {
  using Key = ui::ColorProviderKey;
  return !key.custom_theme && key.user_color == kVietSoftIndigo &&
         key.user_color_source == Key::UserColorSource::kAccent &&
         key.scheme_variant == Key::SchemeVariant::kTonalSpot &&
         key.system_theme == ui::SystemTheme::kDefault &&
         key.forced_colors == Key::ForcedColors::kNone &&
         key.contrast_mode == Key::ContrastMode::kNormal;
}

void AddFrameColorMixer(ui::ColorProvider* provider,
                        const ui::ColorProviderKey& key) {
  if (!IsDefaultFrameAppearance(key)) {
    return;
  }
  const FramePalette& p =
      key.color_mode == ui::ColorProviderKey::ColorMode::kDark ? kDark : kLight;
  ui::ColorMixer& mixer = provider->AddMixer();

  // The tab strip, the same whether or not the window has the focus.
  SetAll(mixer,
         {ui::kColorFrameActive, ui::kColorFrameInactive,
          kColorTabBackgroundInactiveFrameActive,
          kColorTabBackgroundInactiveFrameInactive},
         p.strip);
  mixer[kColorTabBackgroundInactiveHoverFrameActive] = {p.tab_hover};
  mixer[kColorTabBackgroundInactiveHoverFrameInactive] = {p.tab_hover};

  // The active tab and the toolbar, with no line between them.
  SetAll(mixer,
         {kColorTabBackgroundActiveFrameActive,
          kColorTabBackgroundActiveFrameInactive, kColorToolbar,
          kColorToolbarTopSeparatorFrameActive,
          kColorToolbarTopSeparatorFrameInactive},
         p.toolbar);

  // Icons, tab titles and address text.
  SetAll(mixer,
         {kColorTabForegroundActiveFrameActive,
          kColorTabForegroundActiveFrameInactive,
          kColorTabForegroundInactiveFrameActive,
          kColorTabForegroundInactiveFrameInactive, kColorToolbarButtonIcon,
          kColorToolbarButtonIconHovered, kColorToolbarButtonIconPressed,
          kColorOmniboxText, kColorNewTabButtonForegroundFrameActive,
          kColorNewTabButtonForegroundFrameInactive,
          kColorNewTabButtonCRForegroundFrameActive,
          kColorNewTabButtonCRForegroundFrameInactive,
          kColorTabSearchButtonCRForegroundFrameActive,
          kColorTabSearchButtonCRForegroundFrameInactive},
         p.foreground);
  mixer[kColorToolbarButtonIconInactive] = {
      SkColorSetA(p.foreground, kDisabledAlpha)};

  // The address bar. Its leading search icon, on an empty address bar, is
  // the omnibox's generic icon in kColorOmniboxResultsIcon, drawn straight
  // on the bar: Chromium puts the location icon and the page chips on a
  // tinted disc (kColorOmniboxIconBackground). Transparent, so the bar shows
  // through when it is hovered or focused too; a chip's label keeps its
  // text colour on a background that is not opaque.
  mixer[kColorLocationBarBackground] = {p.location_bar};
  mixer[kColorOmniboxIconBackground] = {SK_ColorTRANSPARENT};
  mixer[kColorLocationBarBackgroundHovered] = {p.location_bar_hover};
  mixer[kColorLocationBarBorder] = {p.line};
  mixer[kColorOmniboxTextDimmed] = {p.hint};
  mixer[kColorOmniboxResultsIcon] = {p.hint};
  mixer[kColorOmniboxSelectionBackground] = {p.selection};

  // Indigo focus: toolbar buttons and the address bar draw
  // kColorFocusableBorderFocused; the tab strip's own focus rings would
  // otherwise snap it to the nearest Google palette colour.
  SetAll(mixer,
         {ui::kColorFocusableBorderFocused, kColorTabFocusRingActive,
          kColorTabFocusRingInactive, kColorTabCloseButtonFocusRingActive,
          kColorTabCloseButtonFocusRingInactive, kColorNewTabButtonFocusRing},
         p.focus);

  // Lines, including the toolbar's dividers between button groups.
  mixer[kColorToolbarContentAreaSeparator] = {p.line};
  mixer[kColorTabDividerFrameActive] = {p.line};
  mixer[kColorTabDividerFrameInactive] = {p.line};
  mixer[kColorToolbarExtensionSeparatorEnabled] = {p.line};
}

}  // namespace vietbrowser
