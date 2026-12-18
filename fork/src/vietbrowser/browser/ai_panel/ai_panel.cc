// The Tiện ích AI entry points (add-ai-side-panel, design D3 and D9). See
// ai_panel.h.

#include "vietbrowser/browser/ai_panel/ai_panel.h"

#include <type_traits>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "ui/actions/actions.h"
#include "ui/base/class_property.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_agent/agent_service.h"
#include "vietbrowser/browser/ai_panel/ai_panel_controller.h"
#include "vietbrowser/browser/ai_panel/features.h"
#include "vietbrowser/browser/ai_panel/navigation_rules.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"
#include "vietbrowser/browser/ai_summary/availability.h"
#include "vietbrowser/browser/ai_summary/summary_panel.h"
#include "vietbrowser/browser/frame/vector_icons.h"

DEFINE_UI_CLASS_PROPERTY_TYPE(vietbrowser::ai_panel::AiPanelController*)

namespace vietbrowser::ai_panel {

namespace {

// The action owns its window's controller: both live as long as the
// window's BrowserActions.
DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(AiPanelController, kAiPanelControllerKey)

AiPanelController* ControllerOf(BrowserWindowInterface* browser) {
  if (!browser) {
    return nullptr;
  }
  BrowserActions* const browser_actions = BrowserActions::From(browser);
  if (!browser_actions || !browser_actions->root_action_item()) {
    return nullptr;
  }
  actions::ActionItem* const action = actions::ActionManager::Get().FindAction(
      kActionShowVietBrowserAiPanel, browser_actions->root_action_item());
  return action ? action->GetProperty(kAiPanelControllerKey) : nullptr;
}

AiPanelController* ControllerOfTab(content::WebContents* contents) {
  tabs::TabInterface* const tab =
      contents ? tabs::TabInterface::MaybeGetFromContents(contents) : nullptr;
  return tab ? ControllerOf(tab->GetBrowserWindowInterface()) : nullptr;
}

// Keeps the provider page's main frame on the provider's sites and its
// sign-in pages, through every redirect (design D3). Another web address
// opens in a new tab instead.
class AiPanelNavigationThrottle : public content::NavigationThrottle {
 public:
  explicit AiPanelNavigationThrottle(
      content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override { return Check(); }
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }
  const char* GetNameForLogging() override {
    return "VietBrowserAiPanelNavigationThrottle";
  }

 private:
  ThrottleCheckResult Check() {
    AiPanelController* const controller =
        AiPanelController::FromProviderContents(
            navigation_handle()->GetWebContents());
    const Provider* const provider =
        controller ? controller->GetProvider() : nullptr;
    if (!provider) {
      return CANCEL_AND_IGNORE;
    }
    const GURL& url = navigation_handle()->GetURL();
    switch (DecideNavigation(*provider, url)) {
      case PanelNavigation::kStay:
        return PROCEED;
      case PanelNavigation::kOpenInTab:
        // Not from inside the navigation's own steps.
        base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce(&AiPanelController::OpenInNewTab,
                                      controller->GetWeakPtr(), url));
        return CANCEL_AND_IGNORE;
      case PanelNavigation::kRefuse:
        return CANCEL_AND_IGNORE;
    }
  }
};

}  // namespace

// static: the controller lives on the window's action, which owns it.
AiPanelController* AiPanelController::From(BrowserWindowInterface* browser) {
  return ControllerOf(browser);
}

std::u16string AiPanelTitle() {
  return l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_TITLE);
}

const gfx::VectorIcon& AiPanelIcon() {
  // The VietSoft pack's bot icon, proposed until the owner decides (task
  // 0.1); its source and licence are in fork/branding/icons/manifest.json.
  return kVietbrowserFrameAiPanelIcon;
}

std::unique_ptr<actions::ActionItem> CreateAiPanelAction(
    BrowserWindowInterface* browser) {
  if (browser->GetType() != BrowserWindowInterface::TYPE_NORMAL ||
      !browser->GetProfile()->IsRegularProfile()) {
    return nullptr;
  }
  // The agent's service opens its local channel, when the setting is on,
  // with the profile's first normal window (add-ai-agent, design D3), with or
  // without the panel.
  ai_agent::AgentService::GetForProfile(browser->GetProfile());
  if (!IsAiPanelEnabled()) {
    return nullptr;
  }
  const std::u16string title = AiPanelTitle();
  std::unique_ptr<actions::ActionItem> action =
      actions::ActionItem::Builder(
          base::BindRepeating(
              [](BrowserWindowInterface* browser, actions::ActionItem* item,
                 actions::ActionInvocationContext context) {
                ToggleAiPanel(browser);
              },
              browser))
          .SetActionId(kActionShowVietBrowserAiPanel)
          .SetText(title)
          .SetTooltipText(title)
          .SetImage(
              ui::ImageModel::FromVectorIcon(AiPanelIcon(), ui::kColorIcon))
          .SetProperty(actions::kActionItemPinnableKey,
                       std::underlying_type_t<actions::ActionPinnableState>(
                           actions::ActionPinnableState::kPinnable))
          .Build();
  actions::ActionItem* const item = action.get();
  item->SetProperty(kAiPanelControllerKey,
                    std::make_unique<AiPanelController>(browser, item));
  return action;
}

bool IsOfferedInWindow(BrowserWindowInterface* browser) {
  return ControllerOf(browser) != nullptr;
}

void ToggleAiPanel(BrowserWindowInterface* browser) {
  if (AiPanelController* controller = ControllerOf(browser)) {
    controller->Toggle();
  }
}

std::u16string AskAboutSelectionLabel() {
  return l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_ASK_SELECTION);
}

bool IsAskAboutSelectionOfferedFor(content::WebContents* contents) {
  if (!ControllerOfTab(contents)) {
    return false;
  }
  return ai_summary::AvailabilityForPageWithoutGateway(*contents) ==
             ai_summary::Availability::kAvailable &&
         !ai_summary::HasKnownPasswordField(*contents);
}

void AskAboutSelection(content::WebContents* contents,
                       const std::u16string& selection) {
  if (AiPanelController* controller = ControllerOfTab(contents)) {
    controller->AskAboutSelection(*contents, selection);
  }
}

void MaybeCreateAndAddNavigationThrottle(
    content::NavigationThrottleRegistry& registry) {
  content::NavigationHandle& handle = registry.GetNavigationHandle();
  if (!handle.IsInPrimaryMainFrame() ||
      !AiPanelController::FromProviderContents(handle.GetWebContents())) {
    return;
  }
  registry.AddThrottle(std::make_unique<AiPanelNavigationThrottle>(registry));
}

}  // namespace vietbrowser::ai_panel
