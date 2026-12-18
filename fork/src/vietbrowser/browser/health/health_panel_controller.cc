// The Health button's action and its panel (add-health-center, design D1).
// See health_panel_controller.h.

#include "vietbrowser/browser/health/health_panel_controller.h"

#include <algorithm>
#include <type_traits>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "base/values.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/views/bubble/webui_bubble_manager.h"
#include "chrome/browser/ui/views/toolbar/pinned_action_toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions.h"
#include "components/performance_manager/public/user_tuning/prefs.h"
#include "components/prefs/pref_service.h"
#include "ui/actions/actions.h"
#include "ui/base/class_property.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/bubble/bubble_anchor.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/view.h"
#include "ui/views/view_utils.h"
#include "url/gurl.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/appearance/vietsoft_colors.h"
#include "vietbrowser/browser/frame/vector_icons.h"
#include "vietbrowser/browser/health/features.h"
#include "vietbrowser/browser/health/health_panel_contents_wrapper.h"
#include "vietbrowser/browser/health/health_status.h"
#include "vietbrowser/browser/health/health_ui.h"

DEFINE_UI_CLASS_PROPERTY_TYPE(vietbrowser::health::HealthPanelController*)

namespace vietbrowser::health {

namespace {

// The action owns its window's controller: both live as long as the
// window's BrowserActions.
DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(HealthPanelController,
                                   kHealthPanelControllerKey)

PinnedToolbarActions* GetPinnedToolbarActions(BrowserWindowInterface* browser) {
  // Reached while the window is being made or closed too.
  BrowserWindow* const window = BrowserWindow::FromBrowser(browser);
  return window ? window->GetPinnedToolbarActions() : nullptr;
}

// The Health button in the toolbar, pinned or shown for the moment; null
// when it is in the overflow menu or not shown.
PinnedActionToolbarButton* GetHealthButton(BrowserWindowInterface* browser) {
  PinnedToolbarActions* const pinned = GetPinnedToolbarActions(browser);
  return pinned ? views::AsViewClass<PinnedActionToolbarButton>(
                      pinned->GetBubbleAnchor(kActionShowVietBrowserHealth)
                          .GetIfView())
                : nullptr;
}

// The alert mark: a dot in the token vs-danger, whose use in the VietSoft
// pack is the dot on a notification icon, ringed in the toolbar's colour so
// that it stands apart from the icon. It takes no events.
class HealthAlertMark : public views::View {
  METADATA_HEADER(HealthAlertMark, views::View)

 public:
  static constexpr int kSize = 8;

  HealthAlertMark() { SetCanProcessEventsWithinSubtree(false); }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::RectF bounds(GetLocalBounds());
    const float radius = std::min(bounds.width(), bounds.height()) / 2.0f;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(GetColorProvider()->GetColor(kColorToolbar));
    canvas->DrawCircle(bounds.CenterPoint(), radius, flags);
    flags.setColor(kVietSoftDanger);
    canvas->DrawCircle(bounds.CenterPoint(), radius - 1.5f, flags);
  }
  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    SchedulePaint();
  }
};

BEGIN_METADATA(HealthAlertMark)
END_METADATA

HealthAlertMark* FindAlertMark(PinnedActionToolbarButton* button) {
  if (!button) {
    return nullptr;
  }
  for (views::View* child : button->GetImageContainerView()->children()) {
    if (auto* mark = views::AsViewClass<HealthAlertMark>(child)) {
      return mark;
    }
  }
  return nullptr;
}

// Chromium's own performance alert, a separate toolbar button, would appear
// for the same event as the Health button's mark (design D6), so its Local
// State default is false while the feature is on. Local State registers its
// defaults before the features are known, so the default is changed here, as
// Chromium does for the glic hotkey. The user can still turn the alert on in
// Settings > Performance.
void TurnOffChromiumAlertByDefault() {
  if (PrefService* const local_state = g_browser_process->local_state()) {
    local_state->SetDefaultPrefValue(
        performance_manager::user_tuning::prefs::
            kPerformanceInterventionNotificationEnabled,
        base::Value(false));
  }
}

}  // namespace

std::u16string HealthTitle() {
  return l10n_util::GetStringUTF16(IDS_VIETBROWSER_HEALTH_TITLE);
}

const gfx::VectorIcon& HealthIcon() {
  // Lucide's activity icon, proposed until the design owner decides (task
  // 0.1); its source and licence are in fork/branding/icons/manifest.json.
  return kVietbrowserFrameHealthIcon;
}

std::unique_ptr<actions::ActionItem> CreateHealthAction(
    BrowserWindowInterface* browser) {
  if (!IsHealthCenterEnabled() ||
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    return nullptr;
  }
  TurnOffChromiumAlertByDefault();
  const std::u16string title = HealthTitle();
  std::unique_ptr<actions::ActionItem> action =
      actions::ActionItem::Builder(
          base::BindRepeating(
              [](BrowserWindowInterface* browser, actions::ActionItem* item,
                 actions::ActionInvocationContext context) {
                if (HealthPanelController* controller =
                        HealthPanelController::From(browser)) {
                  controller->ShowOrHide();
                }
              },
              browser))
          .SetActionId(kActionShowVietBrowserHealth)
          .SetText(title)
          .SetTooltipText(title)
          .SetImage(ui::ImageModel::FromVectorIcon(HealthIcon(),
                                                   ui::kColorIcon))
          .SetProperty(actions::kActionItemPinnableKey,
                       std::underlying_type_t<actions::ActionPinnableState>(
                           actions::ActionPinnableState::kPinnable))
          .Build();
  actions::ActionItem* const item = action.get();
  item->SetProperty(kHealthPanelControllerKey,
                    std::make_unique<HealthPanelController>(browser, item));
  return action;
}

void ToggleHealthPanel(BrowserWindowInterface* browser) {
  if (HealthPanelController* controller =
          HealthPanelController::From(browser)) {
    controller->ShowOrHide();
  }
}

HealthPanelController::HealthPanelController(BrowserWindowInterface* browser,
                                             actions::ActionItem* action)
    : browser_(browser), action_(action) {
  browser_did_close_subscription_ =
      browser->RegisterBrowserDidClose(base::BindRepeating(
          &HealthPanelController::OnBrowserDidClose, base::Unretained(this)));
  status_ = std::make_unique<HealthStatus>(base::BindRepeating(
      &HealthPanelController::OnStatusChanged, base::Unretained(this)));
  overloaded_ = status_->level() == HealthLevel::kUnhealthy;
  // The toolbar is made after the action; the mark waits for it.
  if (overloaded_) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&HealthPanelController::UpdateAlert,
                                  weak_ptr_factory_.GetWeakPtr()));
  }
}

HealthPanelController::~HealthPanelController() {
  bubble_widget_observation_.Reset();
}

// static
HealthPanelController* HealthPanelController::From(
    BrowserWindowInterface* browser) {
  if (!browser) {
    return nullptr;
  }
  BrowserActions* const browser_actions = BrowserActions::From(browser);
  if (!browser_actions || !browser_actions->root_action_item()) {
    return nullptr;
  }
  actions::ActionItem* const action = actions::ActionManager::Get().FindAction(
      kActionShowVietBrowserHealth, browser_actions->root_action_item());
  return action ? action->GetProperty(kHealthPanelControllerKey) : nullptr;
}

void HealthPanelController::ShowOrHide() {
  if (GetBubbleWidget()) {
    Hide();
  } else {
    Show();
  }
}

void HealthPanelController::Show() {
  if (GetBubbleWidget() || browser_->IsDeleteScheduled()) {
    return;
  }
  PinnedToolbarActions* const pinned = GetPinnedToolbarActions(browser_);
  if (!pinned) {
    return;
  }
  // An unpinned button is shown while the panel is open (design D1); a
  // pinned one that does not fit is in the overflow menu, whose button is
  // the anchor then.
  pinned->ShowActionEphemerallyInToolbar(kActionShowVietBrowserHealth, true);
  views::View* const anchor =
      pinned->GetBubbleAnchor(kActionShowVietBrowserHealth).GetIfView();
  if (!anchor) {
    pinned->ShowActionEphemerallyInToolbar(kActionShowVietBrowserHealth,
                                           false);
    return;
  }
  if (!bubble_manager_) {
    bubble_manager_ = WebUIBubbleManager::Create<HealthPanelUI>(
        browser_, GURL(kHealthPanelURL), IDS_VIETBROWSER_HEALTH_TITLE);
  }
  bubble_manager_->ShowBubble(anchor, views::BubbleBorder::TOP_RIGHT);
  views::Widget* const widget = bubble_manager_->GetBubbleWidget();
  if (!widget) {
    pinned->ShowActionEphemerallyInToolbar(kActionShowVietBrowserHealth,
                                           false);
    return;
  }
  bubble_widget_observation_.Observe(widget);
  action_->SetIsShowingBubble(true);
  // The user looks: the mark goes (design D6).
  alert_seen_ = true;
  UpdateAlert();
}

void HealthPanelController::Hide() {
  if (bubble_manager_) {
    bubble_manager_->CloseBubble();
  }
}

views::Widget* HealthPanelController::GetBubbleWidget() {
  return bubble_widget_observation_.GetSource();
}

content::WebContents* HealthPanelController::GetPanelContentsForTesting() {
  WebUIContentsWrapper* const wrapper =
      GetBubbleWidget() && bubble_manager_
          ? bubble_manager_->GetContentsWrapper()
          : nullptr;
  return wrapper ? wrapper->web_contents() : nullptr;
}

void HealthPanelController::DropClosedPanelPageForTesting() {
  if (bubble_manager_ && !GetBubbleWidget()) {
    bubble_manager_->ResetContentsWrapperForTesting();
  }
}

bool HealthPanelController::IsAlertShowing() const {
  return overloaded_ && !alert_seen_;
}

views::View* HealthPanelController::GetAlertMarkForTesting() {
  HealthAlertMark* const mark = FindAlertMark(GetHealthButton(browser_));
  return mark && mark->GetVisible() ? mark : nullptr;
}

void HealthPanelController::OnWidgetDestroying(views::Widget* widget) {
  bubble_widget_observation_.Reset();
  action_->SetIsShowingBubble(false);
  if (PinnedToolbarActions* const pinned = GetPinnedToolbarActions(browser_)) {
    pinned->ShowActionEphemerallyInToolbar(kActionShowVietBrowserHealth,
                                           IsAlertShowing());
  }
}

void HealthPanelController::OnBrowserDidClose(BrowserWindowInterface* browser) {
  // The panel and its page go before the window does.
  bubble_widget_observation_.Reset();
  bubble_manager_.reset();
  status_.reset();
}

void HealthPanelController::OnStatusChanged() {
  const bool overloaded = status_->level() == HealthLevel::kUnhealthy;
  if (overloaded && !overloaded_) {
    // Overloaded again: the mark comes back, unless the panel is open.
    alert_seen_ = GetBubbleWidget() != nullptr;
  }
  overloaded_ = overloaded;
  UpdateAlert();
}

void HealthPanelController::UpdateAlert() {
  if (!status_ || browser_->IsDeleteScheduled()) {
    return;
  }
  const bool alert = IsAlertShowing();
  action_->SetTooltipText(
      alert ? l10n_util::GetStringFUTF16(IDS_VIETBROWSER_HEALTH_ALERT_TOOLTIP,
                                         status_->Cause())
            : HealthTitle());
  PinnedToolbarActions* const pinned = GetPinnedToolbarActions(browser_);
  if (!pinned) {
    return;
  }
  // While the panel is open the button is shown anyway.
  if (!GetBubbleWidget()) {
    pinned->ShowActionEphemerallyInToolbar(kActionShowVietBrowserHealth,
                                           alert);
  }
  PinnedActionToolbarButton* const button = GetHealthButton(browser_);
  HealthAlertMark* mark = FindAlertMark(button);
  if (!alert) {
    if (mark) {
      mark->SetVisible(false);
    }
    return;
  }
  if (!button) {
    return;
  }
  if (!mark) {
    views::View* const icon = button->GetImageContainerView();
    mark = icon->AddChildView(std::make_unique<HealthAlertMark>());
    // At the bottom right of the icon, as Chromium's dot on Chrome Labs.
    const gfx::Size icon_size = icon->GetPreferredSize({});
    mark->SetBounds(icon_size.width() - HealthAlertMark::kSize,
                    icon_size.height() - HealthAlertMark::kSize,
                    HealthAlertMark::kSize, HealthAlertMark::kSize);
  }
  mark->SetVisible(true);
}

}  // namespace vietbrowser::health
