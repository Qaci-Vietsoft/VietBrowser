// "Summarize page" in Chromium's menus and side panel (add-ai-page-summary,
// design D9). Chromium calls these through
// fork/patches/0036-ai-page-summary-side-panel.patch.

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_PANEL_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_PANEL_H_

#include <memory>
#include <string>

class BrowserWindowInterface;

namespace actions {
class ActionItem;
}  // namespace actions

namespace content {
class WebContents;
}  // namespace content

namespace vietbrowser::ai_summary {

// The menu item: "Summarize page" ("Tóm tắt trang").
std::u16string SummarizePageLabel();

// Whether the app menu and the page's context menu offer "Summarize page"
// for `contents`: a tab of a regular profile, with a gateway address, showing
// a web page that is not an error or warning page and has no password field
// the password manager has seen. The panel checks the page again, with all
// of its frames, before anything is sent.
bool IsOfferedFor(content::WebContents* contents);

// The user chose "Summarize page" for the tab `contents`: opens the tab's
// summary panel and starts the summary.
void SummarizePage(content::WebContents* contents);

// The side panel action of the summary panel: its title and icon in the
// panel's header. It cannot be pinned to the toolbar.
std::unique_ptr<actions::ActionItem> CreateSummaryPanelAction(
    BrowserWindowInterface* browser);

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_PANEL_H_
