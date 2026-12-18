// The Tiện ích AI button, its app menu item, the selection's context menu
// item and the panel page's navigation rules (add-ai-side-panel, design D3
// and D9). Chromium calls these through
// fork/patches/0043-ai-panel-entry-point.patch.

#ifndef VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_H_
#define VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_H_

#include <memory>
#include <string>

class BrowserWindowInterface;

namespace actions {
class ActionItem;
}  // namespace actions

namespace content {
class NavigationThrottleRegistry;
class WebContents;
}  // namespace content

namespace gfx {
struct VectorIcon;
}  // namespace gfx

namespace vietbrowser::ai_panel {

// "Tiện ích AI" ("AI extension"): the button's name and tooltip, the app
// menu item and the panel's title.
std::u16string AiPanelTitle();

// The button's icon (design D10).
const gfx::VectorIcon& AiPanelIcon();

// The toolbar action of a normal window of a regular profile, which can be
// pinned and owns the window's AiPanelController. Null when the feature is
// off, in incognito and guest windows, and in pop-up and app windows.
std::unique_ptr<actions::ActionItem> CreateAiPanelAction(
    BrowserWindowInterface* browser);

// Whether `browser`'s app menu offers "Tiện ích AI": the window has the
// action.
bool IsOfferedInWindow(BrowserWindowInterface* browser);

// The command IDC_VIETBROWSER_AI_PANEL: opens or closes the panel.
void ToggleAiPanel(BrowserWindowInterface* browser);

// The selection's context menu item, "Hỏi Tiện ích AI" ("Ask the AI
// extension").
std::u16string AskAboutSelectionLabel();

// Whether the context menu of selected text in `contents` offers the item:
// a tab of a window with the panel, showing a web page that may be read
// (not an error or warning page, no password field the password manager has
// seen).
bool IsAskAboutSelectionOfferedFor(content::WebContents* contents);

// The command IDC_VIETBROWSER_AI_ASK_SELECTION.
void AskAboutSelection(content::WebContents* contents,
                       const std::u16string& selection);

// Adds the navigation throttle of the panel's provider page (design D3), for
// its main frame's navigations.
void MaybeCreateAndAddNavigationThrottle(
    content::NavigationThrottleRegistry& registry);

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_H_
