#ifndef VIETBROWSER_BROWSER_APPEARANCE_FRAME_COLORS_H_
#define VIETBROWSER_BROWSER_APPEARANCE_FRAME_COLORS_H_

namespace ui {
class ColorProvider;
struct ColorProviderKey;
}  // namespace ui

namespace vietbrowser {

// True when `key` describes VietBrowser's default appearance
// (add-vietbrowser-frame, design D2): no custom theme, the browser colour
// VietSoft indigo from its accent source (not grey), the tonal-spot variant,
// Chromium's own theme rather than GTK or Qt, no forced colours and normal
// contrast. Any appearance the user, a theme or a policy chooses is not.
// Incognito windows are not either: their key uses the grey source.
bool IsDefaultFrameAppearance(const ui::ColorProviderKey& key);

// The frame's VietSoft greys and indigo accents (design D2; spec
// browser-frame, "Neutral grey frame in light mode", "... in dark mode" and
// "Indigo accents"), added only when IsDefaultFrameAppearance(key).
// Chromium calls it from AddChromeColorMixers right after the native mixer
// (patch 0023), so an installed theme's mixers, which come later, still win.
void AddFrameColorMixer(ui::ColorProvider* provider,
                        const ui::ColorProviderKey& key);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_APPEARANCE_FRAME_COLORS_H_
