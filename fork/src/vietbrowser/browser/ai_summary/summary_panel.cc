// "Summarize page" in Chromium's menus and side panel (add-ai-page-summary,
// design D9). See summary_panel.h.

#include "vietbrowser/browser/ai_summary/summary_panel.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/side_panel/side_panel_action_callback.h"
#include "chrome/browser/ui/side_panel/side_panel_entry.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_scope.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "components/autofill/core/common/form_data.h"
#include "components/autofill/core/common/form_field_data.h"
#include "components/password_manager/content/browser/content_password_manager_driver.h"
#include "components/password_manager/core/browser/password_form_cache.h"
#include "components/password_manager/core/browser/password_form_manager.h"
#include "components/password_manager/core/browser/password_manager_interface.h"
#include "components/tabs/public/tab_interface.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"
#include "ui/actions/actions.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/views/controls/webview/webview.h"
#include "url/gurl.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_panel/features.h"
#include "vietbrowser/browser/ai_summary/availability.h"
#include "vietbrowser/browser/ai_summary/summary_controller.h"
#include "vietbrowser/browser/ai_summary/summary_ui.h"

namespace vietbrowser::ai_summary {

namespace {

SidePanelEntry::Key PanelKey() {
  return SidePanelEntry::Key(SidePanelEntry::Id::kVietBrowserSummary);
}

}  // namespace

// The menus must know before the page is read; the panel's own check reads
// the page (PageText::has_password_field).
bool HasKnownPasswordField(content::WebContents& contents) {
  password_manager::ContentPasswordManagerDriver* driver =
      password_manager::ContentPasswordManagerDriver::GetForRenderFrameHost(
          contents.GetPrimaryMainFrame());
  if (!driver) {
    return false;
  }
  password_manager::PasswordManagerInterface* manager =
      driver->GetPasswordManager();
  password_manager::PasswordFormCache* cache =
      manager ? manager->GetPasswordFormCache() : nullptr;
  if (!cache) {
    return false;
  }
  for (const auto& form_manager : cache->GetFormManagers()) {
    const autofill::FormData* form = form_manager->observed_form();
    if (!form) {
      continue;
    }
    for (const autofill::FormFieldData& field : form->fields()) {
      if (field.form_control_type() ==
          autofill::FormControlType::kInputPassword) {
        return true;
      }
    }
  }
  return false;
}

namespace {

// The panel's content: the summary page, tied to the tab it summarizes.
SidePanelNativeView CreatePanelView(SidePanelEntryScope& scope) {
  content::WebContents* tab = scope.GetTabInterface().GetContents();
  auto web_view = std::make_unique<views::WebView>(tab->GetBrowserContext());
  SummaryController::AttachPanel(*web_view->GetWebContents(), *tab);
  web_view->LoadInitialURL(GURL(kSummaryURL));
  return web_view;
}

}  // namespace

std::u16string SummarizePageLabel() {
  return l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_SUMMARY_MENU);
}

bool IsOfferedFor(content::WebContents* contents) {
  if (ai_panel::IsAiPanelEnabled()) {
    return false;
  }
  if (!contents || !tabs::TabInterface::MaybeGetFromContents(contents)) {
    return false;
  }
  if (AvailabilityForPage(*contents) != Availability::kAvailable) {
    return false;
  }
  return !HasKnownPasswordField(*contents);
}

void SummarizePage(content::WebContents* contents) {
  if (!contents) {
    return;
  }
  tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(contents);
  BrowserWindowInterface* browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  SidePanelRegistry* registry = tab ? SidePanelRegistry::From(tab) : nullptr;
  SidePanelUI* side_panel = browser ? SidePanelUI::From(browser) : nullptr;
  if (!registry || !side_panel) {
    return;
  }
  if (!registry->GetEntryForKey(PanelKey())) {
    registry->Register(std::make_unique<SidePanelEntry>(
        PanelKey(), base::BindRepeating(&CreatePanelView),
        /*default_content_width_callback=*/base::NullCallback()));
  }
  SummaryController::CreateForWebContents(contents);
  SummaryController::FromWebContents(contents)->RequestSummary();
  side_panel->Show(PanelKey());
}

std::unique_ptr<actions::ActionItem> CreateSummaryPanelAction(
    BrowserWindowInterface* browser) {
  const std::u16string title =
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_SUMMARY_PANEL_TITLE);
  return actions::ActionItem::Builder(
             CreateToggleSidePanelActionCallback(PanelKey(), browser))
      .SetActionId(kActionSidePanelShowVietBrowserSummary)
      .SetText(title)
      .SetTooltipText(title)
      .SetImage(ui::ImageModel::FromVectorIcon(vector_icons::kDescriptionIcon,
                                               ui::kColorIcon))
      .SetProperty(actions::kActionItemPinnableKey,
                   std::underlying_type_t<actions::ActionPinnableState>(
                       actions::ActionPinnableState::kNotPinnable))
      .Build();
}

}  // namespace vietbrowser::ai_summary
