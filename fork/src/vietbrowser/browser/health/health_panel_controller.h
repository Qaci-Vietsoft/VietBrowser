// The Health button's action and its panel (add-health-center, design D1).
// Chromium calls these through
// fork/patches/0039-health-center-entry-point.patch: the toolbar action,
// the app menu's item under "Công cụ khác" ("More tools") and the command
// IDC_VIETBROWSER_HEALTH.

#ifndef VIETBROWSER_BROWSER_HEALTH_HEALTH_PANEL_CONTROLLER_H_
#define VIETBROWSER_BROWSER_HEALTH_HEALTH_PANEL_CONTROLLER_H_

#include <memory>
#include <string>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

class BrowserWindowInterface;
class WebUIBubbleManager;

namespace actions {
class ActionItem;
}  // namespace actions

namespace content {
class WebContents;
}  // namespace content

namespace gfx {
struct VectorIcon;
}  // namespace gfx

namespace views {
class View;
}  // namespace views

namespace vietbrowser::health {

class HealthStatus;

// "Sức khỏe trình duyệt" ("Browser health"): the button's name and tooltip,
// the menu item and the panel's title.
std::u16string HealthTitle();

// The Health icon of the button and the menu item (design D11).
const gfx::VectorIcon& HealthIcon();

// The toolbar action of a normal browser window, which can be pinned, and
// owns the window's HealthPanelController. Null when the feature is off or
// the window is not a normal one (a pop-up or an app window). While the
// feature is on, Chromium's own performance alert in the toolbar is off by
// default, as the Health button's alert mark replaces it (design D6).
std::unique_ptr<actions::ActionItem> CreateHealthAction(
    BrowserWindowInterface* browser);

// The command IDC_VIETBROWSER_HEALTH, from the app menu: opens or closes the
// panel of `browser`. Does nothing in a window without the action.
void ToggleHealthPanel(BrowserWindowInterface* browser);

// The Health panel of one browser window: a WebUI bubble under the Health
// button. When the button is not pinned it is shown in the toolbar while the
// panel is open, as Chromium does for its own actions.
//
// Also the button's alert mark (design D6): a red dot, and a tooltip naming
// the cause, while the status is "Đang quá tải" ("Overloaded"). The mark goes
// when the status recovers or the user opens the panel, and comes back only
// when the status becomes overloaded again. An unpinned button is shown in
// the toolbar while it has the mark.
class HealthPanelController : public views::WidgetObserver {
 public:
  HealthPanelController(BrowserWindowInterface* browser,
                        actions::ActionItem* action);
  HealthPanelController(const HealthPanelController&) = delete;
  HealthPanelController& operator=(const HealthPanelController&) = delete;
  ~HealthPanelController() override;

  // The controller of `browser`'s window; null where CreateHealthAction gave
  // none.
  static HealthPanelController* From(BrowserWindowInterface* browser);

  void ShowOrHide();
  void Show();
  void Hide();

  // The panel's widget while it exists, shown or still loading.
  views::Widget* GetBubbleWidget();

  // The panel's page while its widget exists.
  content::WebContents* GetPanelContentsForTesting();
  // Drops the page a closed panel keeps for 30 s, as if they had passed, so
  // that the next opening loads a new page.
  void DropClosedPanelPageForTesting();

  // Whether the button has the alert mark, and the mark's view on the button
  // while it has it.
  bool IsAlertShowing() const;
  views::View* GetAlertMarkForTesting();

  // views::WidgetObserver:
  void OnWidgetDestroying(views::Widget* widget) override;

 private:
  void OnBrowserDidClose(BrowserWindowInterface* browser);
  void OnStatusChanged();
  // Brings the button's mark, tooltip and presence in the toolbar in line
  // with IsAlertShowing().
  void UpdateAlert();

  const raw_ptr<BrowserWindowInterface> browser_;
  // The action that owns this controller.
  const raw_ptr<actions::ActionItem> action_;
  std::unique_ptr<WebUIBubbleManager> bubble_manager_;
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      bubble_widget_observation_{this};
  base::CallbackListSubscription browser_did_close_subscription_;
  std::unique_ptr<HealthStatus> status_;
  bool overloaded_ = false;
  // Whether the user has seen the panel since the status became overloaded.
  bool alert_seen_ = false;
  base::WeakPtrFactory<HealthPanelController> weak_ptr_factory_{this};
};

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_HEALTH_PANEL_CONTROLLER_H_
