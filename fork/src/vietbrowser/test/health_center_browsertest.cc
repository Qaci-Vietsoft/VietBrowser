// Browser tests of the Health button, its icon, its panel and its alert mark
// (change add-health-center, tasks 1.1 to 1.3, design D1, D2, D6, D11), of
// the measurements behind the panel and the page (task 2.1, D3, D4), and of
// the heaviest tabs and extensions, with incognito tabs and other profiles
// kept private (task 2.2, D5, D12), of the status line's four inputs
// (task 2.3, D6), of putting tabs to sleep (task 3.1, D7), of closing
// duplicate tabs (task 3.3, D8), of clearing cached files and the Memory
// Saver and Energy Saver switches (task 3.4, D9, D10), and of the panel and
// the page as drawn, in Vietnamese, with no network request of their own and
// no way in for web pages (task 4.1, D2, D5).

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/file.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/memory_pressure_level.h"
#include "base/memory/memory_pressure_listener.h"
#include "base/path_service.h"
#include "base/power_monitor/battery_level_provider.h"
#include "base/power_monitor/battery_state_sampler.h"
#include "base/power_monitor/power_monitor_buildflags.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/process/process_metrics.h"
#include "base/run_loop.h"
#include "base/scoped_observation.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "base/system/sys_info.h"
#include "base/task/sequenced_task_runner.h"
#include "base/test/bind.h"
#include "base/test/power_monitor_test_utils.h"
#include "base/test/test_future.h"
#include "base/threading/thread_restrictions.h"
#include "base/test/run_until.h"
#include "base/test/scoped_feature_list.h"
#include "base/thread_annotations.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/extensions/chrome_test_extension_loader.h"
#include "chrome/browser/performance_manager/public/user_tuning/battery_saver_mode_manager.h"
#include "chrome/browser/performance_manager/public/user_tuning/performance_detection_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/resource_coordinator/tab_lifecycle_unit_source.h"
#include "chrome/browser/resource_coordinator/utils.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/task_manager/task_manager_interface.h"
#include "chrome/browser/task_manager/task_manager_observer.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/toolbar/app_menu_model.h"
#include "chrome/browser/ui/toolbar/pinned_toolbar/pinned_toolbar_actions_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/frame/toolbar_button_provider.h"
#include "chrome/browser/ui/views/performance_controls/performance_intervention_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_action_toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions_container.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/download/public/common/download_item.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/javascript_dialogs/app_modal_dialog_controller.h"
#include "components/javascript_dialogs/app_modal_dialog_view.h"
#include "components/performance_manager/public/features.h"
#include "components/performance_manager/public/graph/page_node.h"
#include "components/performance_manager/public/performance_manager.h"
#include "components/performance_manager/public/resource_attribution/page_context.h"
#include "components/performance_manager/public/user_tuning/prefs.h"
#include "components/policy/core/browser/browser_policy_connector.h"
#include "components/policy/core/common/mock_configuration_policy_provider.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_types.h"
#include "components/policy/policy_constants.h"
#include "components/prefs/pref_service.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/sessions/core/tab_restore_types.h"
#include "content/public/browser/browser_child_process_host.h"
#include "content/public/browser/browser_child_process_host_iterator.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/host_zoom_map.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/scoped_accessibility_mode_override.h"
#include "content/public/test/test_navigation_observer.h"
#include "content/public/test/url_loader_interceptor.h"
#include "extensions/common/extension.h"
#include "extensions/test/extension_test_message_listener.h"
#include "extensions/test/test_extension_dir.h"
#include "net/base/net_errors.h"
#include "net/http/http_status_code.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/resource_coordinator/public/cpp/memory_instrumentation/global_memory_dump.h"
#include "services/resource_coordinator/public/cpp/memory_instrumentation/memory_instrumentation.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/blink/public/common/page/page_zoom.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/accessibility/ax_enum_util.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/accessibility/ax_mode.h"
#include "ui/accessibility/ax_node.h"
#include "ui/accessibility/ax_node_data.h"
#include "ui/accessibility/ax_tree.h"
#include "ui/accessibility/platform/ax_platform_node_delegate.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/ui_base_switches.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/events/base_event_utils.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/dom/dom_code.h"
#include "ui/events/keycodes/dom/dom_key.h"
#include "ui/events/keycodes/dom/keycode_converter.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/native_theme/mock_os_settings_provider.h"
#include "ui/native_theme/native_theme.h"
#include "ui/snapshot/snapshot.h"
#include "ui/snapshot/snapshot_aura.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/layout/animating_layout_manager.h"
#include "ui/views/test/button_test_api.h"
#include "ui/views/test/views_test_utils.h"
#include "ui/views/widget/any_widget_observer.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_delegate.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/appearance/vietsoft_colors.h"
#include "vietbrowser/browser/frame/vector_icons.h"
#include "vietbrowser/browser/health/features.h"
#include "vietbrowser/browser/health/health_panel_controller.h"
#include "vietbrowser/browser/health/health_status.h"
#include "vietbrowser/browser/health/health_ui.h"
#include "vietbrowser/browser/health/health_values.h"
#include "vietbrowser/browser/health/metrics_hub.h"
#include "vietbrowser/browser/health/metrics_source.h"
#include "vietbrowser/test/system_ui_languages.h"

namespace vietbrowser::health {
namespace {

// Runs no command: the test reads the menu's items only.
class NoCommands : public ui::SimpleMenuModel::Delegate {
 public:
  void ExecuteCommand(int command_id, int event_flags) override {}
};

class HealthCenterTest : public InProcessBrowserTest {
 protected:
  // Under the headless platform a test window is 500 dip wide, and the
  // toolbar moves buttons that do not fit into its overflow menu: the window
  // first gets the review captures' size, as in the frame's tests.
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    browser()->GetWindow()->SetBounds(gfx::Rect(0, 0, 1280, 860));
    views::test::RunScheduledLayout(browser_view());
  }

  BrowserView* browser_view() {
    return BrowserView::GetBrowserViewForBrowser(browser());
  }
  PinnedToolbarActionsModel* model() {
    return PinnedToolbarActionsModel::Get(browser()->GetProfile());
  }
  PinnedToolbarActionsContainer* pinned() {
    return static_cast<PinnedToolbarActionsContainer*>(
        browser_view()->toolbar_button_provider()->GetPinnedToolbarActions());
  }
  // The Health button while it is shown and laid out.
  PinnedActionToolbarButton* button() {
    PinnedActionToolbarButton* button =
        pinned()->GetButtonFor(kActionShowVietBrowserHealth);
    return button && button->GetVisible() && !button->size().IsEmpty()
               ? button
               : nullptr;
  }
  HealthPanelController* controller() {
    return HealthPanelController::From(browser());
  }
  views::Widget* panel() { return controller()->GetBubbleWidget(); }
  bool PanelShown() { return panel() && panel()->IsVisible(); }
  views::View* PanelAnchor() {
    return panel()->widget_delegate()->AsBubbleDialogDelegate()->GetAnchorView();
  }
  bool PanelHasFocus() {
    content::WebContents* contents = controller()->GetPanelContentsForTesting();
    return contents && contents->GetRenderWidgetHostView() &&
           contents->GetRenderWidgetHostView()->HasFocus();
  }
  bool ButtonSettled() {
    return button() && !pinned()->GetAnimatingLayoutManager()->is_animating();
  }
  void Click(views::Button* button) {
    views::test::ButtonTestApi(button).NotifyClick(ui::MouseEvent(
        ui::EventType::kMousePressed, gfx::Point(), gfx::Point(),
        ui::EventTimeForNow(), ui::EF_LEFT_MOUSE_BUTTON,
        ui::EF_LEFT_MOUSE_BUTTON));
  }
  // The vector icon a button shows, if its image is one.
  static const gfx::VectorIcon* IconOf(views::LabelButton* button) {
    const std::optional<ui::ImageModel>& model =
        button->GetImageModel(views::Button::STATE_NORMAL);
    return model.has_value() && model->IsVectorIcon()
               ? model->GetVectorIcon().vector_icon()
               : nullptr;
  }
};

// covers: health-center/health-button-in-the-toolbar#opening-from-the-toolbar
IN_PROC_BROWSER_TEST_F(HealthCenterTest, OpeningFromTheToolbar) {
  // A new profile has the button pinned, after the download button.
  EXPECT_TRUE(model()->Contains(kActionShowVietBrowserHealth));
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }))
      << "the Health button is not shown";
  PinnedActionToolbarButton* health = button();
  EXPECT_EQ(health->GetTooltipText(), HealthTitle());
  // Lucide's activity icon (design D11), the overlay's own icon.
  EXPECT_EQ(IconOf(health), &kVietbrowserFrameHealthIcon);
  EXPECT_EQ(&HealthIcon(), &kVietbrowserFrameHealthIcon);
  views::View* download = pinned()->GetButtonFor(kActionShowDownloads);
  ASSERT_TRUE(download);
  EXPECT_LT(download->GetBoundsInScreen().x(), health->GetBoundsInScreen().x());

  Click(health);
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }))
      << "the Health panel did not open";
  // Under the button, showing chrome://vietbrowser-health.top-chrome/.
  EXPECT_EQ(PanelAnchor(), health);
  EXPECT_EQ(controller()->GetPanelContentsForTesting()->GetLastCommittedURL(),
            GURL(kHealthPanelURL));
  EXPECT_EQ(controller()->GetPanelContentsForTesting()->GetTitle(),
            HealthTitle());
  // The panel takes the keyboard focus.
  EXPECT_TRUE(base::test::RunUntil([&] { return PanelHasFocus(); }))
      << "the Health panel does not have the keyboard focus";

  // Pressing the button again closes the panel.
  Click(health);
  EXPECT_TRUE(base::test::RunUntil([&] { return !panel(); }))
      << "the Health panel did not close";
}

// covers: health-center/health-button-in-the-toolbar#unpinned-button
IN_PROC_BROWSER_TEST_F(HealthCenterTest, UnpinnedButton) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  model()->UpdatePinnedState(kActionShowVietBrowserHealth, false);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return !button() && !pinned()->GetAnimatingLayoutManager()->is_animating();
  })) << "the Health button is still shown after unpinning";

  // "Công cụ khác" ("More tools") > "Sức khỏe trình duyệt".
  NoCommands delegate;
  ToolsMenuModel more_tools(&delegate, browser());
  const std::optional<size_t> index =
      more_tools.GetIndexOfCommandId(IDC_VIETBROWSER_HEALTH);
  ASSERT_TRUE(index.has_value()) << "no Health item under More tools";
  EXPECT_EQ(more_tools.GetLabelAt(*index), HealthTitle());
  EXPECT_TRUE(more_tools.IsEnabledAt(*index));
  const ui::ImageModel menu_icon = more_tools.GetIconAt(*index);
  ASSERT_TRUE(menu_icon.IsVectorIcon());
  EXPECT_EQ(menu_icon.GetVectorIcon().vector_icon(),
            &kVietbrowserFrameHealthIcon);
  EXPECT_TRUE(
      chrome::IsCommandEnabled(browser(), IDC_VIETBROWSER_HEALTH));

  // The menu item runs the command.
  chrome::ExecuteCommand(browser(), IDC_VIETBROWSER_HEALTH);
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }))
      << "the Health panel did not open from the app menu";
  // The button is shown while the panel is open, and the panel is under it.
  ASSERT_TRUE(button());
  EXPECT_EQ(PanelAnchor(), button());
  EXPECT_FALSE(model()->Contains(kActionShowVietBrowserHealth));

  controller()->Hide();
  EXPECT_TRUE(base::test::RunUntil([&] {
    return !panel() && !button() &&
           !pinned()->GetAnimatingLayoutManager()->is_animating();
  })) << "the unpinned Health button stayed after the panel closed";
}

// covers: health-center/health-button-in-the-toolbar#closing-with-the-keyboard
IN_PROC_BROWSER_TEST_F(HealthCenterTest, ClosingWithTheKeyboard) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  PinnedActionToolbarButton* health = button();
  // A keyboard user reaches the button through the toolbar (Alt+Shift+T,
  // then the arrow keys), and presses it.
  ASSERT_TRUE(browser_view()->toolbar()->SetPaneFocus(health));
  ASSERT_TRUE(base::test::RunUntil([&] { return health->HasFocus(); }))
      << "the Health button cannot take the keyboard focus";
  health->OnKeyPressed(ui::KeyEvent(ui::EventType::kKeyPressed,
                                    ui::VKEY_RETURN, ui::EF_NONE));
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }))
      << "the Health panel did not open from the keyboard";
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelHasFocus(); }));

  // Esc, as the keyboard sends it to the panel's page, the way Chromium's
  // own test of the bubble's contents does (webui_contents_wrapper_unittest):
  // content's SimulateKeyPress does not reach the panel's page here.
  input::NativeWebKeyboardEvent escape(
      blink::WebInputEvent::Type::kRawKeyDown,
      blink::WebInputEvent::kNoModifiers, base::TimeTicks::Now());
  escape.windows_key_code = ui::VKEY_ESCAPE;
  controller()
      ->GetPanelContentsForTesting()
      ->GetRenderWidgetHostView()
      ->GetRenderWidgetHost()
      ->ForwardKeyboardEvent(escape);
  ASSERT_TRUE(base::test::RunUntil([&] { return !panel(); }))
      << "Esc did not close the Health panel";
  EXPECT_TRUE(base::test::RunUntil([&] { return health->HasFocus(); }))
      << "the focus did not return to the Health button";
}

using Manager = performance_manager::user_tuning::PerformanceDetectionManager;
using performance_manager::user_tuning::prefs::
    kPerformanceInterventionNotificationEnabled;

// The alert mark (design D6). The browser's heavy-tab check measures the CPU
// over a minute; the tests drive its status and its list of heavy tabs
// through PerformanceDetectionManager's test hooks (the status hook is
// fork/patches/0040-health-center-status-test-hook.patch).
class HealthAlertTest : public HealthCenterTest {
 protected:
  void TearDownOnMainThread() override {
    // Back to healthy, as the manager outlives no test but checks each
    // change.
    SetCpu(Manager::HealthLevel::kHealthy, false);
    HealthCenterTest::TearDownOnMainThread();
  }

  Manager* manager() { return Manager::GetInstance(); }

  // The CPU status of the heavy-tab check; `tab_is_cause` is the check's
  // "actionable": acting on tabs would help.
  void SetCpu(Manager::HealthLevel level, bool tab_is_cause) {
    if (level == cpu_level_) {
      return;
    }
    cpu_level_ = level;
    manager()->NotifyStatusObserversForTesting(Manager::ResourceType::kCpu,
                                               level, tab_is_cause);
  }

  // A tab behind the active one, which the heavy-tab check names.
  resource_attribution::PageContext AddBackgroundTab() {
    EXPECT_TRUE(AddTabAtIndex(1, GURL("about:blank"),
                              ui::PAGE_TRANSITION_TYPED));
    browser()->tab_strip_model()->ActivateTabAt(0);
    std::optional<resource_attribution::PageContext> context =
        resource_attribution::PageContext::FromWebContents(
            browser()->tab_strip_model()->GetWebContentsAt(1));
    CHECK(context.has_value());
    return *context;
  }

  // The heavy-tab check names `tabs`, the event on which Chromium shows its
  // own alert button.
  void SetHeavyTabs(std::vector<resource_attribution::PageContext> tabs) {
    manager()->NotifyActionableTabObserversForTesting(
        Manager::ResourceType::kCpu, tabs);
  }

  views::View* Mark() { return controller()->GetAlertMarkForTesting(); }

  // Chromium's own performance alert, a separate toolbar button.
  bool ChromiumAlertShown() {
    views::View* alert =
        browser_view()->toolbar()->performance_intervention_button();
    return alert && alert->GetVisible();
  }

  std::u16string AlertTooltip(int cause_id) {
    return l10n_util::GetStringFUTF16(IDS_VIETBROWSER_HEALTH_ALERT_TOOLTIP,
                                      l10n_util::GetStringUTF16(cause_id));
  }

  std::string PanelText(const char* id) {
    return content::EvalJs(controller()->GetPanelContentsForTesting(),
                           std::string("document.getElementById('") + id +
                               "').textContent.trim()")
        .ExtractString();
  }

 private:
  Manager::HealthLevel cpu_level_ = Manager::HealthLevel::kHealthy;
};

// covers: health-center/alert-on-the-button#a-background-tab-becomes-heavy
IN_PROC_BROWSER_TEST_F(HealthAlertTest, ABackgroundTabBecomesHeavy) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  EXPECT_FALSE(controller()->IsAlertShowing());
  EXPECT_FALSE(Mark());
  resource_attribution::PageContext background = AddBackgroundTab();

  // "Hơi chậm" ("A little slow") gives no mark.
  SetCpu(Manager::HealthLevel::kDegraded, true);
  EXPECT_FALSE(controller()->IsAlertShowing());
  EXPECT_FALSE(Mark());

  // The panel is closed, and the check reports a background tab: the mark,
  // and a tooltip naming the cause.
  SetCpu(Manager::HealthLevel::kUnhealthy, true);
  SetHeavyTabs({background});
  EXPECT_TRUE(controller()->IsAlertShowing());
  ASSERT_TRUE(base::test::RunUntil([&] { return Mark(); }))
      << "the Health button shows no alert mark";
  EXPECT_FALSE(Mark()->size().IsEmpty());
  EXPECT_EQ(button()->GetTooltipText(),
            AlertTooltip(IDS_VIETBROWSER_HEALTH_CAUSE_TAB_CPU));
  // No second performance alert button in the toolbar.
  EXPECT_FALSE(ChromiumAlertShown());
  EXPECT_FALSE(g_browser_process->local_state()->GetBoolean(
      kPerformanceInterventionNotificationEnabled));

  // The status recovers: the mark goes.
  SetCpu(Manager::HealthLevel::kHealthy, false);
  SetHeavyTabs({});
  EXPECT_FALSE(controller()->IsAlertShowing());
  EXPECT_FALSE(Mark());
  EXPECT_EQ(button()->GetTooltipText(), HealthTitle());
  EXPECT_FALSE(ChromiumAlertShown());
}

// covers: health-center/alert-on-the-button#the-user-looks
IN_PROC_BROWSER_TEST_F(HealthAlertTest, TheUserLooks) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  resource_attribution::PageContext background = AddBackgroundTab();
  SetCpu(Manager::HealthLevel::kUnhealthy, true);
  SetHeavyTabs({background});
  ASSERT_TRUE(base::test::RunUntil([&] { return Mark(); }));

  // The user opens the panel: the mark goes, and the status line names the
  // heavy tab's cause.
  Click(button());
  ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }));
  EXPECT_FALSE(controller()->IsAlertShowing());
  EXPECT_FALSE(Mark());
  EXPECT_EQ(button()->GetTooltipText(), HealthTitle());
  EXPECT_EQ(PanelText("status-label"),
            base::UTF16ToUTF8(HealthLevelLabel(HealthLevel::kUnhealthy)));
  EXPECT_EQ(PanelText("status-cause"),
            l10n_util::GetStringUTF8(IDS_VIETBROWSER_HEALTH_CAUSE_TAB_CPU));

  // While the panel is open its status line follows the check.
  SetCpu(Manager::HealthLevel::kHealthy, false);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return PanelText("status-label") ==
               base::UTF16ToUTF8(HealthLevelLabel(HealthLevel::kHealthy)) &&
           PanelText("status-cause").empty();
  })) << "the open panel's status line did not follow the check";
  SetCpu(Manager::HealthLevel::kUnhealthy, true);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return PanelText("status-label") ==
           base::UTF16ToUTF8(HealthLevelLabel(HealthLevel::kUnhealthy));
  }));
  // The user is looking: no mark.
  EXPECT_FALSE(controller()->IsAlertShowing());

  // Closed again, still overloaded: the mark stays away.
  controller()->Hide();
  ASSERT_TRUE(base::test::RunUntil([&] { return !panel(); }));
  EXPECT_FALSE(controller()->IsAlertShowing());
  EXPECT_FALSE(Mark());

  // Overloaded once more after recovering: the mark comes back.
  SetCpu(Manager::HealthLevel::kHealthy, false);
  SetCpu(Manager::HealthLevel::kUnhealthy, false);
  ASSERT_TRUE(base::test::RunUntil([&] { return Mark(); }))
      << "the mark did not come back";
  EXPECT_EQ(button()->GetTooltipText(),
            AlertTooltip(IDS_VIETBROWSER_HEALTH_CAUSE_CPU));
}

// The status line's other inputs (task 2.3, design D6): the operating
// system's memory pressure, simulated as Chromium's own tests do, and the
// free disk space, set instead of read. The heavy-tab check starts healthy:
// its test hook refuses to report a level it already has.
class HealthStatusInputsTest : public HealthAlertTest {
 protected:
  void SetUpOnMainThread() override {
    HealthAlertTest::SetUpOnMainThread();
    SystemStatus::Get().SetDiskFreeForTesting(uint64_t{100} << 30);
  }
  void TearDownOnMainThread() override {
    SetMemoryPressure(base::MEMORY_PRESSURE_LEVEL_NONE);
    HealthAlertTest::TearDownOnMainThread();
  }

  static void SetMemoryPressure(base::MemoryPressureLevel level) {
    base::MemoryPressureListener::SimulatePressureNotification(level);
  }

  void OpenPanel() {
    ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
    Click(button());
    ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }));
  }

  // Whether the open panel's status line reads `level`, and `cause_id`'s
  // words, or no cause for 0.
  bool PanelReads(HealthLevel level, int cause_id) {
    return PanelText("status-label") ==
               base::UTF16ToUTF8(HealthLevelLabel(level)) &&
           PanelText("status-cause") ==
               (cause_id ? l10n_util::GetStringUTF8(cause_id) : "");
  }
};

// covers: health-center/status-line-in-plain-words#low-memory-on-the-computer
IN_PROC_BROWSER_TEST_F(HealthStatusInputsTest, LowMemoryOnTheComputer) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  SetMemoryPressure(base::MEMORY_PRESSURE_LEVEL_CRITICAL);
  // With the panel closed, the mark names the cause.
  ASSERT_TRUE(base::test::RunUntil([&] { return Mark(); }))
      << "no alert mark for critical memory pressure";
  EXPECT_EQ(button()->GetTooltipText(),
            AlertTooltip(IDS_VIETBROWSER_HEALTH_CAUSE_MEMORY_PRESSURE));

  // The user opens the panel.
  OpenPanel();
  EXPECT_TRUE(base::test::RunUntil([&] {
    return PanelReads(HealthLevel::kUnhealthy,
                      IDS_VIETBROWSER_HEALTH_CAUSE_MEMORY_PRESSURE);
  })) << PanelText("status-label") << " / " << PanelText("status-cause");

  // Moderate pressure: "Hơi chậm", with the same cause.
  SetMemoryPressure(base::MEMORY_PRESSURE_LEVEL_MODERATE);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return PanelReads(HealthLevel::kDegraded,
                      IDS_VIETBROWSER_HEALTH_CAUSE_MEMORY_PRESSURE);
  })) << PanelText("status-label") << " / " << PanelText("status-cause");

  // Recovered.
  SetMemoryPressure(base::MEMORY_PRESSURE_LEVEL_NONE);
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return PanelReads(HealthLevel::kHealthy, 0); }))
      << PanelText("status-label") << " / " << PanelText("status-cause");
}

// covers: health-center/status-line-in-plain-words#nothing-wrong
IN_PROC_BROWSER_TEST_F(HealthStatusInputsTest, NothingWrong) {
  OpenPanel();
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return PanelReads(HealthLevel::kHealthy, 0); }))
      << PanelText("status-label") << " / " << PanelText("status-cause");
  EXPECT_EQ(PanelText("status-cause"), "");
  EXPECT_FALSE(controller()->IsAlertShowing());
  // The pill's mark is seen: a disc unlike the pill, its sign unlike the
  // disc (the 2026-12-21 desktop review found both in the pill's colour).
  EXPECT_EQ(content::EvalJs(controller()->GetPanelContentsForTesting(), R"js(
      (() => {
        const label = document.getElementById('status-label');
        const pill = getComputedStyle(label);
        const mark = getComputedStyle(label, '::before');
        return mark.content.startsWith('"✓"') &&
            mark.backgroundColor !== pill.backgroundColor &&
            mark.color !== mark.backgroundColor ? 'seen' :
            [mark.content, mark.backgroundColor, mark.color,
             pill.backgroundColor].join(' | ');
      })())js"),
            "seen");
}

IN_PROC_BROWSER_TEST_F(HealthStatusInputsTest, DiskAlmostFull) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  // Under 5 GB: "Hơi chậm", no mark.
  SystemStatus::Get().SetDiskFreeForTesting(uint64_t{3} << 30);
  OpenPanel();
  EXPECT_TRUE(base::test::RunUntil([&] {
    return PanelReads(HealthLevel::kDegraded, IDS_VIETBROWSER_HEALTH_CAUSE_DISK);
  })) << PanelText("status-label") << " / " << PanelText("status-cause");
  controller()->Hide();
  ASSERT_TRUE(base::test::RunUntil([&] { return !panel(); }));
  EXPECT_FALSE(Mark());

  // Under 1 GB: "Đang quá tải", and the mark.
  SystemStatus::Get().SetDiskFreeForTesting(uint64_t{500} << 20);
  ASSERT_TRUE(base::test::RunUntil([&] { return Mark(); }));
  EXPECT_EQ(button()->GetTooltipText(),
            AlertTooltip(IDS_VIETBROWSER_HEALTH_CAUSE_DISK));
}

// The mark on an unpinned button: the button is shown while it has the mark.
IN_PROC_BROWSER_TEST_F(HealthAlertTest, UnpinnedButtonWithTheMark) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  model()->UpdatePinnedState(kActionShowVietBrowserHealth, false);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return !button() && !pinned()->GetAnimatingLayoutManager()->is_animating();
  }));

  SetCpu(Manager::HealthLevel::kUnhealthy, true);
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled() && Mark(); }))
      << "the unpinned Health button is not shown with the mark";
  EXPECT_FALSE(model()->Contains(kActionShowVietBrowserHealth));

  // Pinning and unpinning keep the mark on the button.
  model()->UpdatePinnedState(kActionShowVietBrowserHealth, true);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return model()->Contains(kActionShowVietBrowserHealth) &&
           ButtonSettled() && Mark();
  })) << "the mark went when the button was pinned";
  model()->UpdatePinnedState(kActionShowVietBrowserHealth, false);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return !model()->Contains(kActionShowVietBrowserHealth) &&
           ButtonSettled() && Mark();
  })) << "the mark went when the button was unpinned";

  SetCpu(Manager::HealthLevel::kHealthy, false);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return !button() && !pinned()->GetAnimatingLayoutManager()->is_animating();
  })) << "the unpinned Health button stayed after the status recovered";
}

// Chromium's own alert, with its demonstration mode on: then the setting
// alone decides whether its button appears on a heavy tab.
class HealthAlertChromiumTest : public HealthAlertTest {
 public:
  HealthAlertChromiumTest() {
    feature_list_.InitAndEnableFeature(
        performance_manager::features::kPerformanceInterventionDemoMode);
  }

 private:
  base::test::ScopedFeatureList feature_list_;
};

// Chromium's own alert button does not appear (design D6): off by default,
// still the user's to turn on.
IN_PROC_BROWSER_TEST_F(HealthAlertChromiumTest, ChromiumAlertIsOffByDefault) {
  const PrefService::Preference* setting =
      g_browser_process->local_state()->FindPreference(
          kPerformanceInterventionNotificationEnabled);
  ASSERT_TRUE(setting);
  EXPECT_TRUE(setting->IsDefaultValue());
  EXPECT_FALSE(setting->GetValue()->GetBool());

  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  resource_attribution::PageContext background = AddBackgroundTab();
  // Chromium shows its alert in the last active window only.
  ui_test_utils::WaitForBrowserSetLastActive(browser());
  SetHeavyTabs({background});
  EXPECT_FALSE(ChromiumAlertShown());

  // The user turns Chromium's alert on in Settings > Performance: its button
  // appears for the same event, which shows that the setting is what kept it
  // away.
  g_browser_process->local_state()->SetBoolean(
      kPerformanceInterventionNotificationEnabled, true);
  SetHeavyTabs({});
  SetHeavyTabs({background});
  EXPECT_TRUE(base::test::RunUntil([&] { return ChromiumAlertShown(); }))
      << "Chromium's alert did not appear once the user turned it on";
}

// The heavy-tab check keeps running with Chromium's alert off (design D6),
// as Chromium's own test of the demonstration mode shows it.
IN_PROC_BROWSER_TEST_F(HealthAlertChromiumTest, TheHeavyTabCheckStillRuns) {
  class Waiter : public Manager::ActionableTabsObserver {
   public:
    void OnActionableTabListChanged(
        Manager::ResourceType resource_type,
        std::vector<resource_attribution::PageContext> tabs) override {
      if (run_loop_.running()) {
        run_loop_.Quit();
      }
    }
    base::RunLoop run_loop_;
  } waiter;
  EXPECT_FALSE(g_browser_process->local_state()->GetBoolean(
      kPerformanceInterventionNotificationEnabled));
  manager()->AddActionableTabsObserver({Manager::ResourceType::kCpu},
                                       &waiter);
  AddBackgroundTab();
  // The first refresh sets the baseline the second one measures from.
  manager()->ForceTabCpuDataRefresh();
  manager()->ForceTabCpuDataRefresh();
  waiter.run_loop_.Run();
  manager()->RemoveActionableTabsObserver(&waiter);
}

// The toolbar as drawn, in light and dark mode (task 1.3), at twice the
// pixel density, as the frame's review captures. The test checks the mark's
// colour in the drawn pixels. With --vb-capture-dir=<folder> it also saves
// the captures there for review, without and with the mark:
// health-toolbar-<mode>.png and health-toolbar-<mode>-alert.png, and the
// right end of the toolbar, health-button-<mode>[-alert].png.
class HealthCaptureTest : public HealthAlertTest,
                          public testing::WithParamInterface<bool> {
 protected:
  static constexpr float kScale = 2.0f;

  void SetUp() override {
    EnablePixelOutput(kScale);
    HealthAlertTest::SetUp();
  }
  void SetUpCommandLine(base::CommandLine* command_line) override {
    HealthAlertTest::SetUpCommandLine(command_line);
    if (dark()) {
      command_line->AppendSwitch(switches::kForceDarkMode);
    }
  }

  bool dark() const { return GetParam(); }
  const char* mode() const { return dark() ? "dark" : "light"; }

  // The toolbar's pixels, once the compositor has drawn them.
  SkBitmap CaptureToolbar() {
    views::View* toolbar = browser_view()->toolbar();
    views::test::RunScheduledLayout(browser_view());
    const gfx::Rect bounds = toolbar->ConvertRectToWidget(toolbar->GetLocalBounds());
    for (int attempt = 0; attempt < 50; ++attempt) {
      base::test::TestFuture<gfx::Image> future;
      // Through the compositor, as on Linux: Windows' own snapshot
      // (PrintWindow) returns the window's background without the buttons.
      ui::GrabWindowSnapshotAura(browser_view()->GetWidget()->GetNativeView(),
                                 bounds, future.GetCallback());
      const gfx::Image image = future.Take();
      if (!image.IsEmpty() && !image.Size().IsEmpty()) {
        SkBitmap bitmap = image.AsBitmap();
        if (SkColorGetA(bitmap.getColor(bitmap.width() / 2,
                                        bitmap.height() / 2)) ==
            SK_AlphaOPAQUE) {
          return bitmap;
        }
      }
      base::RunLoop run_loop;
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE, run_loop.QuitClosure(), base::Milliseconds(100));
      run_loop.Run();
    }
    return SkBitmap();
  }

  // The pixel at the centre of `view`, in a capture of the toolbar.
  SkColor PixelAtCentreOf(const SkBitmap& toolbar_pixels, views::View* view) {
    gfx::Point centre = view->GetLocalBounds().CenterPoint();
    views::View::ConvertPointToTarget(view, browser_view()->toolbar(), &centre);
    return toolbar_pixels.getColor(static_cast<int>(centre.x() * kScale),
                                   static_cast<int>(centre.y() * kScale));
  }

  // Saves `pixels`, whole and its right end (the pinned buttons), when the
  // test was given a folder.
  void Save(const SkBitmap& pixels, const std::string& suffix) {
    const base::FilePath folder =
        base::CommandLine::ForCurrentProcess()->GetSwitchValuePath(
            "vb-capture-dir");
    if (folder.empty()) {
      return;
    }
    base::ScopedAllowBlockingForTesting allow_blocking;
    ASSERT_TRUE(base::CreateDirectory(folder));
    const int end_width = std::min(pixels.width(), static_cast<int>(420 * kScale));
    SkBitmap end;
    ASSERT_TRUE(pixels.extractSubset(
        &end, SkIRect::MakeXYWH(pixels.width() - end_width, 0, end_width,
                                pixels.height())));
    for (const auto& [name, bitmap] :
         {std::pair<std::string, const SkBitmap*>{"health-toolbar-", &pixels},
          std::pair<std::string, const SkBitmap*>{"health-button-", &end}}) {
      std::optional<std::vector<uint8_t>> png =
          gfx::PNGCodec::EncodeBGRASkBitmap(*bitmap,
                                            /*discard_transparency=*/true);
      ASSERT_TRUE(png.has_value());
      ASSERT_TRUE(base::WriteFile(
          folder.AppendASCII(name + mode() + suffix + ".png"), *png));
    }
  }
};

IN_PROC_BROWSER_TEST_P(HealthCaptureTest, ToolbarWithAndWithoutTheMark) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  resource_attribution::PageContext background = AddBackgroundTab();
  browser()->tab_strip_model()->ActivateTabAt(0);

  SkBitmap plain = CaptureToolbar();
  ASSERT_FALSE(plain.drawsNothing()) << "no pixels from the compositor";
  Save(plain, "");

  SetCpu(Manager::HealthLevel::kUnhealthy, true);
  SetHeavyTabs({background});
  ASSERT_TRUE(base::test::RunUntil([&] { return Mark(); }));
  SkBitmap alert = CaptureToolbar();
  ASSERT_FALSE(alert.drawsNothing());
  Save(alert, "-alert");

  // The mark's centre is in vs-danger, in both modes; without the mark the
  // same pixel is not.
  const SkColor mark = PixelAtCentreOf(alert, Mark());
  EXPECT_NEAR(SkColorGetR(mark), SkColorGetR(kVietSoftDanger), 8) << mode();
  EXPECT_NEAR(SkColorGetG(mark), SkColorGetG(kVietSoftDanger), 8) << mode();
  EXPECT_NEAR(SkColorGetB(mark), SkColorGetB(kVietSoftDanger), 8) << mode();
  EXPECT_NE(PixelAtCentreOf(plain, Mark()), mark) << mode();
}

INSTANTIATE_TEST_SUITE_P(,
                         HealthCaptureTest,
                         testing::Bool(),
                         [](const testing::TestParamInfo<bool>& info) {
                           return info.param ? "Dark" : "Light";
                         });

// The measurements behind the panel and the page (design D3, D4): taken
// only while one of them is visible, and received by its page.
class HealthMetricsTest : public HealthCenterTest {
 protected:
  void OpenPanel() {
    ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
    Click(button());
    ASSERT_TRUE(base::test::RunUntil([&] { return PanelShown(); }))
        << "the Health panel did not open";
  }
  void ClosePanel() {
    controller()->Hide();
    ASSERT_TRUE(base::test::RunUntil([&] { return !panel(); }))
        << "the Health panel did not close";
  }
  content::WebContents* PanelPage() {
    return controller()->GetPanelContentsForTesting();
  }

  // The next "metrics-changed" event, as the page receives it: listened to
  // through the page's own copy of cr.js.
  static base::DictValue NextMetrics(content::WebContents* page) {
    const std::string json = content::EvalJs(page, R"(
        import('chrome://resources/js/cr.js').then(cr => new Promise(
            resolve => {
              const listener = cr.addWebUiListener('metrics-changed',
                  metrics => {
                    cr.removeWebUiListener(listener);
                    resolve(JSON.stringify(metrics));
                  });
            })))").ExtractString();
    std::optional<base::DictValue> metrics =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    if (!metrics) {
      ADD_FAILURE() << "not a dictionary: " << json;
      return base::DictValue();
    }
    return std::move(*metrics);
  }

  static bool Sampling() { return GetMetricsHub().IsSampling(); }

  // Whether Chromium's Task Manager refreshes anything.
  static bool TaskManagerRefreshing() {
    return task_manager::TaskManagerInterface::GetTaskManager()
        ->IsResourceRefreshEnabled(task_manager::REFRESH_TYPE_CPU);
  }

  static void Wait(base::TimeDelta delay) {
    base::RunLoop run_loop;
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), delay);
    run_loop.Run();
  }
};

// The panel's first values, then the CPU and the browser's values with the
// Task Manager's first refresh.
IN_PROC_BROWSER_TEST_F(HealthMetricsTest, ValuesWhileOpen) {
  // The times are taken at the hub: the page's listener below may start after
  // the first values were sent.
  base::TimeTicks first_sent;
  base::TimeTicks all_sent;
  base::CallbackListSubscription listener = GetMetricsHub().SubscribeForTesting(
      base::BindLambdaForTesting([&](const HealthSnapshot& snapshot) {
        const base::TimeTicks now = base::TimeTicks::Now();
        if (first_sent.is_null()) {
          first_sent = now;
        }
        if (all_sent.is_null() && snapshot.computer.cpu_percent &&
            snapshot.browser && snapshot.browser->cpu_percent &&
            snapshot.network) {
          all_sent = now;
        }
      }));
  const base::TimeTicks opened = base::TimeTicks::Now();
  OpenPanel();
  base::DictValue metrics = NextMetrics(PanelPage());
  EXPECT_GT(metrics.FindDoubleByDottedPath("computer.memoryTotal").value_or(0),
            0);
  EXPECT_GT(
      metrics.FindDoubleByDottedPath("computer.memoryAvailable").value_or(0), 0);
  EXPECT_GT(metrics.FindDoubleByDottedPath("computer.diskFree").value_or(0), 0);

  // Every value within a few updates.
  for (int update = 0; update < 5; ++update) {
    if (metrics.FindDoubleByDottedPath("computer.cpuPercent") &&
        metrics.FindDoubleByDottedPath("browser.cpuPercent") &&
        metrics.FindDoubleByDottedPath("browser.memory") &&
        metrics.FindDict("network")) {
      break;
    }
    metrics = NextMetrics(PanelPage());
  }
  ASSERT_TRUE(metrics.FindDoubleByDottedPath("computer.cpuPercent"))
      << metrics.DebugString();
  ASSERT_TRUE(metrics.FindDoubleByDottedPath("browser.cpuPercent"))
      << metrics.DebugString();
  EXPECT_GT(metrics.FindDoubleByDottedPath("browser.memory").value_or(0), 0);
  ASSERT_TRUE(metrics.FindDict("network")) << metrics.DebugString();
  const double computer_cpu =
      *metrics.FindDoubleByDottedPath("computer.cpuPercent");
  EXPECT_GE(computer_cpu, 0);
  EXPECT_LE(computer_cpu, 100);
  // The values and the panel's rows (task 2.2); no address.
  for (const auto [key, value] : metrics) {
    EXPECT_TRUE(key == "computer" || key == "browser" || key == "network" ||
                key == "battery" || key == "heaviest" ||
                key == "otherProfiles" || key == "incognito" ||
                key == "sleepInactive" || key == "duplicates")
        << key;
  }
  std::string json;
  ASSERT_TRUE(base::JSONWriter::Write(metrics, &json));
  EXPECT_EQ(json.find("://"), std::string::npos) << json;
  ASSERT_FALSE(first_sent.is_null());
  ASSERT_FALSE(all_sent.is_null());
  LOG(INFO) << "first values after " << (first_sent - opened).InMilliseconds()
            << " ms, all values after " << (all_sent - opened).InMilliseconds()
            << " ms";
}

// A viewer that leaves before the first reading comes back, as a panel
// closed at once does: the measuring stops without a crash (it crashed on
// Windows, where the panel can close before the first page reading), and
// starts again for the next viewer.
// covers: resource-monitoring/fresh-values-while-open-none-while-closed
IN_PROC_BROWSER_TEST_F(HealthMetricsTest, ViewerLeavesBeforeTheFirstReading) {
  MetricsHub& hub = GetMetricsHub();
  ASSERT_FALSE(hub.IsSampling());
  {
    base::CallbackListSubscription viewer = hub.Subscribe(base::DoNothing());
    EXPECT_TRUE(hub.IsSampling());
  }  // Gone in the same task, before any reading came back.
  EXPECT_FALSE(hub.IsSampling());

  int snapshots = 0;
  base::CallbackListSubscription viewer = hub.Subscribe(
      base::BindLambdaForTesting([&](const HealthSnapshot&) { ++snapshots; }));
  ASSERT_TRUE(base::test::RunUntil([&] { return snapshots >= 2; }));
}

// covers: resource-monitoring/fresh-values-while-open-none-while-closed#panel-closed
IN_PROC_BROWSER_TEST_F(HealthMetricsTest, PanelClosed) {
  EXPECT_FALSE(Sampling());
  OpenPanel();
  ASSERT_TRUE(base::test::RunUntil([] { return Sampling(); }));
  NextMetrics(PanelPage());
  EXPECT_TRUE(TaskManagerRefreshing());
  const base::WeakPtr<content::WebContents> panel_page =
      PanelPage()->GetWeakPtr();

  ClosePanel();
  const base::TimeTicks closed = base::TimeTicks::Now();
  ASSERT_TRUE(base::test::RunUntil([] { return !Sampling(); }));
  EXPECT_LT(base::TimeTicks::Now() - closed, base::Seconds(2));

  // Two seconds and more on: nothing measured, though the bubble keeps the
  // panel's page for its next opening.
  int snapshots = 0;
  base::CallbackListSubscription listener = GetMetricsHub().SubscribeForTesting(
      base::BindLambdaForTesting([&](const HealthSnapshot&) { ++snapshots; }));
  Wait(base::Seconds(2) + MetricsHub::kInterval);
  EXPECT_EQ(snapshots, 0);
  EXPECT_FALSE(Sampling());
  EXPECT_FALSE(TaskManagerRefreshing());
  EXPECT_TRUE(panel_page) << "the bubble did not keep the panel's page";

  // Shown again: measured again.
  OpenPanel();
  ASSERT_TRUE(base::test::RunUntil([] { return Sampling(); }));
  NextMetrics(PanelPage());
  EXPECT_GT(snapshots, 0);
}

// The page measures while its tab is in front (design D4).
IN_PROC_BROWSER_TEST_F(HealthMetricsTest, PageInABackgroundTab) {
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL(kHealthPageURL), WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  TabStripModel* tabs = browser()->tab_strip_model();
  content::WebContents* page = tabs->GetActiveWebContents();
  ASSERT_EQ(page->GetLastCommittedURL(), GURL(kHealthPageURL));
  ASSERT_TRUE(base::test::RunUntil([] { return Sampling(); }));
  NextMetrics(page);

  tabs->ActivateTabAt(0);
  const base::TimeTicks hidden = base::TimeTicks::Now();
  ASSERT_TRUE(base::test::RunUntil([] { return !Sampling(); }));
  EXPECT_LT(base::TimeTicks::Now() - hidden, base::Seconds(2));
  EXPECT_FALSE(TaskManagerRefreshing());

  tabs->ActivateTabAt(1);
  ASSERT_TRUE(base::test::RunUntil([] { return Sampling(); }));
  NextMetrics(page);
}

// A large file the test server sends slowly, a little more each time, until
// the test ends: the download stays in progress, at a speed that changes.
class SlowLargeFile : public net::test_server::HttpResponse {
 public:
  void SendResponse(base::WeakPtr<net::test_server::HttpResponseDelegate>
                        delegate) override {
    delegate->SendResponseHeaders(
        net::HTTP_OK, "OK",
        {{"Content-Type", "application/octet-stream"},
         {"Content-Disposition", "attachment; filename=large.bin"},
         {"Content-Length", base::NumberToString(int64_t{1} << 30)}});
    SendMore(delegate, 0);
  }

 private:
  // 8 KiB, and 256 bytes more each time, every 50 ms.
  static void SendMore(
      base::WeakPtr<net::test_server::HttpResponseDelegate> delegate,
      int round) {
    if (!delegate) {
      return;
    }
    delegate->SendContents(std::string(8 * 1024 + 256 * round, 'x'));
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce(&SlowLargeFile::SendMore, delegate, round + 1),
        base::Milliseconds(50));
  }
};

// covers: resource-monitoring/values-for-the-browser#download-in-progress
IN_PROC_BROWSER_TEST_F(HealthMetricsTest, DownloadInProgress) {
  embedded_test_server()->RegisterRequestHandler(base::BindRepeating(
      [](const net::test_server::HttpRequest& request)
          -> std::unique_ptr<net::test_server::HttpResponse> {
        if (request.relative_url != "/large.bin") {
          return nullptr;
        }
        return std::make_unique<SlowLargeFile>();
      }));
  ASSERT_TRUE(embedded_test_server()->Start());

  // The download, from a background tab.
  ui_test_utils::NavigateToURLWithDisposition(
      browser(), embedded_test_server()->GetURL("/large.bin"),
      WindowOpenDisposition::NEW_BACKGROUND_TAB,
      ui_test_utils::BROWSER_TEST_NO_WAIT);
  content::DownloadManager* downloads =
      browser()->GetProfile()->GetDownloadManager();
  download::DownloadItem* download = nullptr;
  ASSERT_TRUE(base::test::RunUntil([&] {
    content::DownloadManager::DownloadVector items;
    downloads->GetAllDownloads(&items);
    download = items.empty() ? nullptr : items[0].get();
    return download && download->GetReceivedBytes() > 0;
  })) << "the download did not start";

  // The user opens the panel.
  OpenPanel();
  // A speed needs two readings of the counters.
  std::optional<double> speed;
  for (int update = 0; update < 4 && !speed; ++update) {
    speed = NextMetrics(PanelPage())
                .FindDoubleByDottedPath("network.downloadPerSecond");
  }
  ASSERT_TRUE(speed) << "no download speed";
  EXPECT_GT(*speed, 0);

  // At the next update: still not zero, and changed.
  const std::optional<double> next_speed =
      NextMetrics(PanelPage())
          .FindDoubleByDottedPath("network.downloadPerSecond");
  ASSERT_TRUE(next_speed);
  EXPECT_GT(*next_speed, 0);
  EXPECT_NE(*next_speed, *speed);
  EXPECT_EQ(download->GetState(), download::DownloadItem::IN_PROGRESS);
  LOG(INFO) << "download speed " << *speed << " B/s, then " << *next_speed
            << " B/s";
  download->Cancel(/*user_cancel=*/true);
}

// The battery sampler's samples, as the panel receives them.
class SampledBattery : public base::BatteryStateSampler::Observer {
 public:
  void OnBatteryStateSampled(
      const std::optional<base::BatteryLevelProvider::BatteryState>&
          battery_state) override {
    sampled = true;
    state = battery_state;
  }

  bool sampled = false;
  std::optional<base::BatteryLevelProvider::BatteryState> state;
};

// The computer's own battery, not a test one: none on Linux, where Chromium
// has no battery sampler; on Windows and macOS whatever the system reports.
// covers: resource-monitoring/platform-support#a-value-the-platform-cannot-provide
// and, on a computer without a battery such as the Windows test machine,
// resource-monitoring/values-for-the-computer#desktop-without-a-battery
IN_PROC_BROWSER_TEST_F(HealthMetricsTest, BatteryAsThisComputerReportsIt) {
  base::BatteryStateSampler* const sampler = base::BatteryStateSampler::Get();
#if BUILDFLAG(HAS_BATTERY_LEVEL_PROVIDER_IMPL)
  ASSERT_TRUE(sampler);
  SampledBattery sampled;
  base::ScopedObservation<base::BatteryStateSampler,
                          base::BatteryStateSampler::Observer>
      observation(&sampled);
  observation.Observe(sampler);
  ASSERT_TRUE(base::test::RunUntil([&] { return sampled.sampled; }))
      << "the system gave no battery sample";
  const std::optional<BatteryValues> battery = BatteryFromState(sampled.state);
  LOG(INFO) << "the system reports "
            << (!sampled.state ? std::string("no battery information")
                               : base::StringPrintf(
                                     "%d batteries, external power %s",
                                     sampled.state->battery_count,
                                     sampled.state->is_external_power_connected
                                         ? "on"
                                         : "off"));
#else
  ASSERT_FALSE(sampler);
  const std::optional<BatteryValues> battery;
#endif
  OpenPanel();
  const base::DictValue metrics = NextMetrics(PanelPage());
  EXPECT_TRUE(metrics.FindDict("computer"));
  EXPECT_EQ(metrics.contains("battery"), battery.has_value())
      << metrics.DebugString();
  // The Energy Saver switch only with a battery.
  EXPECT_EQ(content::EvalJs(PanelPage(),
                            "import('chrome://resources/js/cr.js').then(cr => "
                            "cr.sendWithPromise('getSavers')).then(savers => "
                            "savers.energySaver.shown)"),
            battery.has_value());
  LOG(INFO) << "battery value "
            << (metrics.contains("battery") ? "shown" : "absent");
}

// A battery sampler with a given state, installed before the browser starts,
// as Chromium's own tests of Energy Saver do.
class HealthBatteryTest : public HealthMetricsTest {
 protected:
  virtual std::optional<base::BatteryLevelProvider::BatteryState>
  BatteryState() = 0;

  void SetUp() override {
    auto provider = std::make_unique<base::test::TestBatteryLevelProvider>();
    provider->SetBatteryState(BatteryState());
    sampler_ = base::BatteryStateSampler::CreateInstanceForTesting(
        std::make_unique<base::test::TestSamplingEventSource>(),
        std::move(provider));
    HealthMetricsTest::SetUp();
  }

 private:
  std::unique_ptr<base::BatteryStateSampler> sampler_;
};

// The platform reports nothing about a battery.
class HealthNoBatteryInformationTest : public HealthBatteryTest {
 protected:
  std::optional<base::BatteryLevelProvider::BatteryState> BatteryState()
      override {
    return std::nullopt;
  }
};

// covers: resource-monitoring/platform-support#a-value-the-platform-cannot-provide
IN_PROC_BROWSER_TEST_F(HealthNoBatteryInformationTest, BatteryValueIsAbsent) {
  ASSERT_TRUE(base::BatteryStateSampler::Get());
  OpenPanel();
  const base::DictValue metrics = NextMetrics(PanelPage());
  EXPECT_TRUE(metrics.FindDict("computer"));
  EXPECT_FALSE(metrics.contains("battery")) << metrics.DebugString();
}

// The control: a laptop on battery, at 64%.
class HealthOnBatteryTest : public HealthBatteryTest {
 protected:
  std::optional<base::BatteryLevelProvider::BatteryState> BatteryState()
      override {
    return base::test::TestBatteryLevelProvider::CreateBatteryState(
        /*battery_count=*/1, /*is_external_power_connected=*/false,
        /*charge_percent=*/64);
  }
};

IN_PROC_BROWSER_TEST_F(HealthOnBatteryTest, BatteryLevelNotCharging) {
  OpenPanel();
  const base::DictValue metrics = NextMetrics(PanelPage());
  EXPECT_EQ(metrics.FindIntByDottedPath("battery.percent"), 64)
      << metrics.DebugString();
  EXPECT_EQ(metrics.FindBoolByDottedPath("battery.onExternalPower"), false);
  // No time left on Linux: the device service's monitor is asked on Windows
  // and macOS only.
  EXPECT_FALSE(metrics.FindByDottedPath("battery.minutesLeft"));
}

// A page that keeps one CPU core busy. It computes in slices of 50 ms and
// starts the next one through a message channel, which a background tab
// does not slow down as it does timers.
constexpr char kBusyPage[] = R"(<!doctype html><title>Busy</title><script>
const channel = new MessageChannel();
channel.port1.onmessage = () => {
  const end = performance.now() + 50;
  while (performance.now() < end) {}
  channel.port2.postMessage(0);
};
channel.port2.postMessage(0);
</script>)";

// A page that keeps 100 MB of memory in use, or as many MB as its query
// says: /heavy.html?160.
constexpr char kHeavyPage[] = R"(<!doctype html><title>Heavy</title>Heavy
<script>
window.kept =
    new Uint8Array((Number(location.search.slice(1)) || 100) * 1024 * 1024);
for (let i = 0; i < kept.length; i += 4096) {
  kept[i] = 1;
}
</script>)";

// A page that plays a tone once play() is called.
constexpr char kAudioPage[] = R"(<!doctype html><title>Audio</title>Audio
<script>
function play() {
  const context = new AudioContext();
  const tone = context.createOscillator();
  tone.connect(context.destination);
  tone.start();
  return context.resume().then(() => 'OK');
}
</script>)";

// The size of /cached.bin.
constexpr int kCachedFileBytes = 4 * 1024 * 1024;

// The test server's pages: /busy.html, /heavy.html[?MB], /audio.html,
// /form.html, /leave.html, and /quiet.html?<name>, titled <name>; a site's
// sign-in, /signin.html, which sets a cookie, and a file the browser keeps in
// its cache for an hour, /cached.bin.
std::unique_ptr<net::test_server::HttpResponse> ServeTestPages(
    const net::test_server::HttpRequest& request) {
  const GURL url = request.GetURL();
  if (url.path() == "/signin.html") {
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_content_type("text/html");
    response->AddCustomHeader("Set-Cookie", "signed_in=yes; Max-Age=3600");
    response->set_content("<!doctype html><title>Signed in</title>Signed in");
    return response;
  }
  if (url.path() == "/cached.bin") {
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_content_type("application/octet-stream");
    response->AddCustomHeader("Cache-Control", "max-age=3600");
    response->set_content(std::string(kCachedFileBytes, 'x'));
    return response;
  }
  std::string content;
  if (url.path() == "/busy.html") {
    content = kBusyPage;
  } else if (url.path() == "/heavy.html") {
    content = kHeavyPage;
  } else if (url.path() == "/audio.html") {
    content = kAudioPage;
  } else if (url.path() == "/leave.html") {
    // As Chromium's own tests write a "leave site?" page.
    content = "<!doctype html><title>Leave</title><script>"
              "window.onbeforeunload = function(e) { return 'foo'; };"
              "</script>Leave";
  } else if (url.path() == "/form.html") {
    content = "<!doctype html><title>Form</title><form><input id=t></form>";
  } else if (url.path() == "/quiet.html") {
    content = "<!doctype html><title>" + std::string(url.query()) +
              "</title>Quiet";
  } else {
    return nullptr;
  }
  auto response = std::make_unique<net::test_server::BasicHttpResponse>();
  response->set_content_type("text/html");
  response->set_content(content);
  return response;
}

// The heaviest tabs and extensions, and what the panel shows of incognito
// windows (task 2.2, design D5, D12).
class HealthRowsTest : public HealthMetricsTest {
 protected:
  void SetUpOnMainThread() override {
    HealthMetricsTest::SetUpOnMainThread();
    embedded_test_server()->RegisterRequestHandler(
        base::BindRepeating(&ServeTestPages));
    ASSERT_TRUE(embedded_test_server()->Start());
  }

  // Opens `path` in a new tab of `window` and returns that tab's id.
  int AddTab(BrowserWindowInterface* window,
             const std::string& path,
             WindowOpenDisposition disposition) {
    ui_test_utils::NavigateToURLWithDisposition(
        window, embedded_test_server()->GetURL(path), disposition,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP);
    TabStripModel* tabs = window->GetTabStripModel();
    content::WebContents* contents = tabs->GetWebContentsAt(tabs->count() - 1);
    return sessions::SessionTabHelper::IdForTab(contents).id();
  }

  // The row of `rows` with `id`, if there is one.
  static const base::DictValue* RowWithId(const base::ListValue* rows,
                                          const base::Value& id) {
    if (!rows) {
      return nullptr;
    }
    for (const base::Value& row : *rows) {
      if (row.is_dict() && row.GetDict().Find("id") &&
          *row.GetDict().Find("id") == id) {
        return &row.GetDict();
      }
    }
    return nullptr;
  }
};

// covers: resource-monitoring/heaviest-tabs-and-extensions#a-cpu-heavy-page
IN_PROC_BROWSER_TEST_F(HealthRowsTest, ACpuHeavyPage) {
  AddTab(browser(), "/quiet.html?Quiet", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  const int busy = AddTab(browser(), "/busy.html",
                          WindowOpenDisposition::NEW_BACKGROUND_TAB);

  // The panel's list in CPU order: the busy tab first, once two readings
  // give a CPU value. Before that the rows have no CPU value, and the busy
  // tab can already be first (seen on Windows): wait for the value too.
  OpenPanel();
  base::DictValue metrics;
  const base::ListValue* by_cpu = nullptr;
  for (int update = 0; update < 6; ++update) {
    metrics = NextMetrics(PanelPage());
    by_cpu = metrics.FindListByDottedPath("heaviest.cpu");
    if (by_cpu && !by_cpu->empty() &&
        (*by_cpu)[0].GetDict().FindInt("id") == busy &&
        (*by_cpu)[0].GetDict().FindDouble("cpuPercent")) {
      break;
    }
  }
  ASSERT_TRUE(by_cpu) << metrics.DebugString();
  ASSERT_FALSE(by_cpu->empty()) << metrics.DebugString();
  const base::DictValue& first = (*by_cpu)[0].GetDict();
  EXPECT_EQ(first.FindInt("id"), busy) << metrics.DebugString();
  EXPECT_EQ(*first.FindString("kind"), "tab");
  EXPECT_EQ(*first.FindString("title"), "Busy");
  ASSERT_TRUE(first.FindDouble("cpuPercent"));
  EXPECT_GT(*first.FindDouble("cpuPercent"), 0);
  EXPECT_GT(first.FindDouble("memory").value_or(0), 0);
  // Memory order is the other list; both have at most 5 rows.
  ASSERT_TRUE(metrics.FindListByDottedPath("heaviest.memory"));
  EXPECT_LE(metrics.FindListByDottedPath("heaviest.memory")->size(), 5u);
  EXPECT_LE(by_cpu->size(), 5u);
  LOG(INFO) << "busy tab " << *first.FindDouble("cpuPercent")
            << "% of the computer, " << base::SysInfo::NumberOfProcessors()
            << " cores";
}

// covers: resource-monitoring/heaviest-tabs-and-extensions#an-extension-with-a-background-page
IN_PROC_BROWSER_TEST_F(HealthRowsTest, AnExtensionWithABackgroundWorker) {
  extensions::TestExtensionDir folder;
  folder.WriteManifest(R"({
      "name": "Health test worker",
      "version": "1",
      "manifest_version": 3,
      "background": {"service_worker": "worker.js"}
  })");
  folder.WriteFile(FILE_PATH_LITERAL("worker.js"),
                   "chrome.test.sendMessage('ready');"
                   "setInterval(() => {}, 500);");
  ExtensionTestMessageListener ready("ready");
  extensions::ChromeTestExtensionLoader loader(browser()->GetProfile());
  scoped_refptr<const extensions::Extension> extension =
      loader.LoadExtension(folder.UnpackedPath());
  ASSERT_TRUE(extension);
  ASSERT_TRUE(ready.WaitUntilSatisfied()) << "the worker did not start";

  // The user opens the page.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL(kHealthPageURL), WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  content::WebContents* page =
      browser()->tab_strip_model()->GetActiveWebContents();
  const base::Value id(extension->id());
  base::DictValue metrics;
  const base::DictValue* row = nullptr;
  for (int update = 0; update < 6; ++update) {
    metrics = NextMetrics(page);
    row = RowWithId(metrics.FindList("extensions"), id);
    if (row && row->FindDouble("cpuPercent") && row->FindDouble("memory")) {
      break;
    }
  }
  ASSERT_TRUE(row) << metrics.DebugString();
  EXPECT_EQ(*row->FindString("kind"), "extension");
  EXPECT_EQ(*row->FindString("title"), "Health test worker");
  EXPECT_GT(row->FindDouble("memory").value_or(0), 0) << metrics.DebugString();
  ASSERT_TRUE(row->FindDouble("cpuPercent")) << metrics.DebugString();
  EXPECT_GE(*row->FindDouble("cpuPercent"), 0);
  // Chromium's own extensions are not listed.
  EXPECT_EQ(metrics.FindList("extensions")->size(), 1u)
      << metrics.DebugString();
}

// covers: health-center/incognito-and-other-profiles-stay-private#incognito-tabs-open
IN_PROC_BROWSER_TEST_F(HealthRowsTest, IncognitoTabsOpen) {
  AddTab(browser(), "/quiet.html?Visible", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  BrowserWindowInterface* incognito = CreateIncognitoBrowser();
  const int private_a = AddTab(incognito, "/quiet.html?PrivateA",
                               WindowOpenDisposition::CURRENT_TAB);
  const int private_b = AddTab(incognito, "/quiet.html?PrivateB",
                               WindowOpenDisposition::NEW_FOREGROUND_TAB);
  ASSERT_EQ(incognito->GetTabStripModel()->count(), 2);

  // The user opens the panel from the normal window.
  OpenPanel();
  base::DictValue metrics;
  for (int update = 0; update < 4; ++update) {
    metrics = NextMetrics(PanelPage());
    if (metrics.FindDoubleByDottedPath("incognito.memory")) {
      break;
    }
  }
  const base::DictValue* row = metrics.FindDict("incognito");
  ASSERT_TRUE(row) << metrics.DebugString();
  EXPECT_EQ(row->FindInt("tabs"), 2);
  EXPECT_GT(row->FindDouble("memory").value_or(0), 0) << metrics.DebugString();
  EXPECT_FALSE(row->contains("name"));

  // Neither tab's title or address, nor its id, reaches the panel; the
  // normal window's tab does.
  std::string json;
  ASSERT_TRUE(base::JSONWriter::Write(metrics, &json));
  EXPECT_NE(json.find("Visible"), std::string::npos) << json;
  EXPECT_EQ(json.find("Private"), std::string::npos) << json;
  EXPECT_EQ(json.find("quiet.html"), std::string::npos) << json;
  EXPECT_EQ(json.find(embedded_test_server()->host_port_pair().ToString()),
            std::string::npos)
      << json;
  for (const char* order : {"heaviest.memory", "heaviest.cpu"}) {
    const base::ListValue* rows = metrics.FindListByDottedPath(order);
    ASSERT_TRUE(rows) << order;
    EXPECT_FALSE(RowWithId(rows, base::Value(private_a))) << order;
    EXPECT_FALSE(RowWithId(rows, base::Value(private_b))) << order;
  }
}

// Putting tabs to sleep from the panel and the page (task 3.1, design D7).
// These tests read the rows the panel receives and send its requests as its
// buttons do; the drawn buttons are tested with task 4.1, further down.
class HealthSleepTest : public HealthRowsTest {
 protected:
  static constexpr double kMiB = 1024.0 * 1024.0;

  TabStripModel* tabs() { return browser()->GetTabStripModel(); }

  static int IdOf(content::WebContents* contents) {
    return sessions::SessionTabHelper::IdForTab(contents).id();
  }

  // Sends `message` with `args` as the panel's or the page's script does,
  // and returns the answer.
  static base::DictValue Send(content::WebContents* page,
                              const std::string& message,
                              const std::string& args = "") {
    const std::string json =
        content::EvalJs(
            page, "import('chrome://resources/js/cr.js').then(cr => "
                  "cr.sendWithPromise('" +
                      message + "'" + (args.empty() ? "" : ", " + args) +
                      ")).then(result => JSON.stringify(result))")
            .ExtractString();
    std::optional<base::DictValue> answer =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    if (!answer) {
      ADD_FAILURE() << "not a dictionary: " << json;
      return base::DictValue();
    }
    return std::move(*answer);
  }

  // A string of the panel's or the page's, as its script has it.
  static std::string PageString(content::WebContents* page,
                                const std::string& key) {
    return content::EvalJs(
               page,
               "import('chrome://resources/js/load_time_data.js').then(m => "
               "m.loadTimeData.getString('" +
                   key + "'))")
        .ExtractString();
  }

  // Opens the Health page in a window of its own, so that every tab of
  // browser() but its current one is in the background. The page receives
  // every tab's row.
  content::WebContents* OpenPageInOwnWindow() {
    BrowserWindowInterface* window = CreateBrowser(browser()->GetProfile());
    EXPECT_TRUE(ui_test_utils::NavigateToURL(window, GURL(kHealthPageURL)));
    return window->GetTabStripModel()->GetActiveWebContents();
  }

  // Updates until `done` holds for the rows of `page`, at most `updates`.
  static base::DictValue MetricsWhen(
      content::WebContents* page,
      base::RepeatingCallback<bool(const base::DictValue&)> done,
      int updates = 6) {
    base::DictValue metrics;
    for (int update = 0; update < updates; ++update) {
      metrics = NextMetrics(page);
      if (done.Run(metrics)) {
        break;
      }
    }
    return metrics;
  }
};

// covers: resource-optimization/put-a-tab-to-sleep#sleeping-a-heavy-tab
IN_PROC_BROWSER_TEST_F(HealthSleepTest, SleepingAHeavyTab) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?Current")));
  const int current = IdOf(tabs()->GetActiveWebContents());
  const int heavy = AddTab(browser(), "/heavy.html",
                           WindowOpenDisposition::NEW_BACKGROUND_TAB);
  const int count = tabs()->count();
  const int index = count - 1;

  // Its row, once measured, with 100 MB or more, offers "Sleep"; the
  // current tab's does not.
  OpenPanel();
  base::DictValue metrics = MetricsWhen(
      PanelPage(), base::BindLambdaForTesting([&](const base::DictValue& m) {
        const base::DictValue* row = RowWithId(
            m.FindListByDottedPath("heaviest.memory"), base::Value(heavy));
        return row && row->FindDouble("memory").value_or(0) >= 100 * kMiB;
      }));
  const base::ListValue* rows = metrics.FindListByDottedPath("heaviest.memory");
  const base::DictValue* row = RowWithId(rows, base::Value(heavy));
  ASSERT_TRUE(row) << metrics.DebugString();
  const double memory_before = row->FindDouble("memory").value_or(0);
  EXPECT_GE(memory_before, 100 * kMiB);
  EXPECT_EQ(*row->FindString("sleep"), "canSleep");
  const base::DictValue* current_row = RowWithId(rows, base::Value(current));
  ASSERT_TRUE(current_row) << metrics.DebugString();
  EXPECT_EQ(*current_row->FindString("sleep"), "currentTab");

  // The current tab is never put to sleep, even when asked.
  EXPECT_EQ(Send(PanelPage(), "sleepTab", base::NumberToString(current))
                .FindInt("tabs"),
            0);
  EXPECT_FALSE(tabs()->GetActiveWebContents()->WasDiscarded());

  // "Sleep": the tab stays in the strip, asleep, with its title.
  const base::DictValue result =
      Send(PanelPage(), "sleepTab", base::NumberToString(heavy));
  EXPECT_EQ(result.FindInt("tabs"), 1) << result.DebugString();
  EXPECT_GE(result.FindDouble("memory").value_or(0), 50 * kMiB)
      << result.DebugString();
  ASSERT_EQ(tabs()->count(), count);
  content::WebContents* asleep = tabs()->GetWebContentsAt(index);
  EXPECT_TRUE(asleep->WasDiscarded());
  EXPECT_EQ(asleep->GetTitle(), u"Heavy");

  // Its memory is released at the next update.
  const int asleep_id = IdOf(asleep);
  metrics = MetricsWhen(
      PanelPage(), base::BindLambdaForTesting([&](const base::DictValue& m) {
        const base::DictValue* r = RowWithId(
            m.FindListByDottedPath("heaviest.memory"), base::Value(asleep_id));
        return r && *r->FindString("sleep") == "asleep";
      }),
      3);
  row = RowWithId(metrics.FindListByDottedPath("heaviest.memory"),
                  base::Value(asleep_id));
  ASSERT_TRUE(row) << metrics.DebugString();
  EXPECT_EQ(*row->FindString("sleep"), "asleep");
  const double memory_after = row->FindDouble("memory").value_or(0);
  EXPECT_LT(memory_after, 20 * kMiB) << metrics.DebugString();
  LOG(INFO) << "heavy tab " << memory_before / kMiB << " MiB, asleep "
            << memory_after / kMiB << " MiB, estimate freed "
            << result.FindDouble("memory").value_or(0) / kMiB << " MiB";

  // Selecting it reloads the page. Chromium reloads a tab selected in the
  // window in use, which the window is when the user clicks a tab; the
  // tests run several windows at once, so it is set as that window.
  base::ScopedClosureRunner window_in_use =
      resource_coordinator::GetTabLifecycleUnitSource()
          ->SetFocusedTabStripModelForTesting(tabs());
  content::WebContents* reloaded = tabs()->GetWebContentsAt(index);
  content::TestNavigationObserver reload(reloaded);
  tabs()->ActivateTabAt(index);
  reload.Wait();
  EXPECT_EQ(content::EvalJs(reloaded, "document.wasDiscarded"), true);
  EXPECT_EQ(content::EvalJs(reloaded, "kept.length"), 100 * 1024 * 1024);
}

// covers: resource-optimization/protected-tabs-are-not-put-to-sleep#tab-playing-audio
IN_PROC_BROWSER_TEST_F(HealthSleepTest, TabPlayingAudio) {
  const int audio = AddTab(browser(), "/audio.html",
                           WindowOpenDisposition::NEW_BACKGROUND_TAB);
  content::WebContents* contents = tabs()->GetWebContentsAt(tabs()->count() - 1);
  ASSERT_EQ(content::EvalJs(contents, "play()"), "OK");
  ASSERT_TRUE(
      base::test::RunUntil([&] { return contents->IsCurrentlyAudible(); }))
      << "the tab did not become audible";

  // Its row gives the reason instead of offering "Sleep".
  OpenPanel();
  const base::DictValue metrics = MetricsWhen(
      PanelPage(), base::BindLambdaForTesting([&](const base::DictValue& m) {
        const base::DictValue* row = RowWithId(
            m.FindListByDottedPath("heaviest.memory"), base::Value(audio));
        return row && *row->FindString("sleep") == "playingAudio";
      }));
  const base::DictValue* row = RowWithId(
      metrics.FindListByDottedPath("heaviest.memory"), base::Value(audio));
  ASSERT_TRUE(row) << metrics.DebugString();
  EXPECT_EQ(*row->FindString("sleep"), "playingAudio");
  EXPECT_EQ(PageString(PanelPage(), "sleepState_playingAudio"),
            l10n_util::GetStringUTF8(
                IDS_VIETBROWSER_HEALTH_SLEEP_STATE_PLAYING_AUDIO));
  // The preview does not count it.
  EXPECT_EQ(metrics.FindIntByDottedPath("sleepInactive.tabs"), 0)
      << metrics.DebugString();

  // Asked anyway, it keeps playing.
  EXPECT_EQ(
      Send(PanelPage(), "sleepTab", base::NumberToString(audio)).FindInt("tabs"),
      0);
  EXPECT_FALSE(contents->WasDiscarded());
  EXPECT_TRUE(contents->IsCurrentlyAudible());
}

// covers: resource-optimization/protected-tabs-are-not-put-to-sleep#sleeping-all-inactive-tabs-skips-a-form
IN_PROC_BROWSER_TEST_F(HealthSleepTest, SleepingAllInactiveTabsSkipsAForm) {
  // Text typed into the form in the first tab, not sent, as Chromium's own
  // tests type.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/form.html")));
  content::WebContents* form_contents = tabs()->GetActiveWebContents();
  const int form = IdOf(form_contents);
  ASSERT_TRUE(content::ExecJs(form_contents,
                              "document.getElementById('t').focus();"));
  content::SimulateKeyPress(form_contents, ui::DomKey::FromCharacter('a'),
                            ui::DomCode::US_A, ui::VKEY_A, false, false, false,
                            false);
  ASSERT_TRUE(base::test::RunUntil([&] {
    const base::WeakPtr<performance_manager::PageNode> page =
        performance_manager::PerformanceManager::
            GetPrimaryPageNodeForWebContents(form_contents);
    return page && page->HadFormInteraction();
  })) << "the typing was not seen as form input: the field holds \""
      << content::EvalJs(form_contents, "document.getElementById('t').value")
             .ExtractString()
      << "\"";
  // Four quiet tabs, then a tab in front: five tabs in the background.
  for (int tab = 1; tab <= 4; ++tab) {
    AddTab(browser(), "/quiet.html?Tab" + base::NumberToString(tab),
           WindowOpenDisposition::NEW_BACKGROUND_TAB);
  }
  AddTab(browser(), "/quiet.html?Current",
         WindowOpenDisposition::NEW_FOREGROUND_TAB);
  ASSERT_EQ(tabs()->active_index(), 5);

  content::WebContents* page = OpenPageInOwnWindow();
  const base::DictValue metrics = MetricsWhen(
      page, base::BindLambdaForTesting([&](const base::DictValue& m) {
        const base::DictValue* row =
            RowWithId(m.FindList("tabs"), base::Value(form));
        return m.FindIntByDottedPath("sleepInactive.tabs") == 4 && row &&
               *row->FindString("sleep") == "unsavedInput";
      }));
  EXPECT_EQ(metrics.FindIntByDottedPath("sleepInactive.tabs"), 4)
      << metrics.DebugString();
  const base::DictValue* form_row =
      RowWithId(metrics.FindList("tabs"), base::Value(form));
  ASSERT_TRUE(form_row) << metrics.DebugString();
  EXPECT_EQ(*form_row->FindString("sleep"), "unsavedInput");

  // "Sleep 4 inactive tabs": the four quiet tabs; the form keeps running,
  // with its text.
  const base::DictValue result = Send(page, "sleepInactiveTabs");
  EXPECT_EQ(result.FindInt("tabs"), 4) << result.DebugString();
  for (int index = 1; index <= 4; ++index) {
    EXPECT_TRUE(tabs()->GetWebContentsAt(index)->WasDiscarded()) << index;
  }
  EXPECT_FALSE(tabs()->GetWebContentsAt(0)->WasDiscarded());
  EXPECT_EQ(content::EvalJs(tabs()->GetWebContentsAt(0),
                            "document.getElementById('t').value"),
            "a");
  EXPECT_FALSE(tabs()->GetWebContentsAt(5)->WasDiscarded());
}

// covers: resource-optimization/sleep-inactive-tabs-with-a-preview#preview-and-result
IN_PROC_BROWSER_TEST_F(HealthSleepTest, PreviewAndResult) {
  for (int tab = 1; tab <= 7; ++tab) {
    AddTab(browser(), "/quiet.html?Tab" + base::NumberToString(tab),
           WindowOpenDisposition::NEW_BACKGROUND_TAB);
  }
  content::WebContents* page = OpenPageInOwnWindow();

  // The preview: seven tabs, and the sum of their memory.
  base::DictValue metrics = MetricsWhen(
      page, base::BindLambdaForTesting([&](const base::DictValue& m) {
        return m.FindIntByDottedPath("sleepInactive.tabs") == 7 &&
               m.FindDoubleByDottedPath("sleepInactive.memory");
      }));
  EXPECT_EQ(metrics.FindIntByDottedPath("sleepInactive.tabs"), 7)
      << metrics.DebugString();
  double sum = 0;
  int can_sleep = 0;
  for (const base::Value& row : *metrics.FindList("tabs")) {
    if (*row.GetDict().FindString("sleep") == "canSleep") {
      ++can_sleep;
      sum += row.GetDict().FindDouble("memory").value_or(0);
    }
  }
  EXPECT_EQ(can_sleep, 7);
  const double preview =
      metrics.FindDoubleByDottedPath("sleepInactive.memory").value_or(0);
  EXPECT_GT(preview, 0);
  EXPECT_DOUBLE_EQ(preview, sum);

  // The result: seven tabs asleep, and the memory they used.
  const base::DictValue result = Send(page, "sleepInactiveTabs");
  EXPECT_EQ(result.FindInt("tabs"), 7) << result.DebugString();
  const double freed = result.FindDouble("memory").value_or(0);
  EXPECT_GT(freed, 0) << result.DebugString();
  for (int index = 1; index <= 7; ++index) {
    EXPECT_TRUE(tabs()->GetWebContentsAt(index)->WasDiscarded()) << index;
  }
  // Nothing left to put to sleep.
  metrics = MetricsWhen(
      page, base::BindLambdaForTesting([&](const base::DictValue& m) {
        return m.FindIntByDottedPath("sleepInactive.tabs") == 0;
      }),
      3);
  EXPECT_EQ(metrics.FindIntByDottedPath("sleepInactive.tabs"), 0);
  LOG(INFO) << "preview " << preview / kMiB << " MiB for 7 tabs, estimate "
            << "freed " << freed / kMiB << " MiB";
}

// Closing duplicate tabs, and Undo (task 3.3, design D8). As with sleeping,
// the tests send the panel's requests; the drawn button is tested further
// down.
class HealthDuplicatesTest : public HealthSleepTest {
 protected:
  // The addresses of `window`'s tabs, in order.
  std::vector<std::string> PathsOf(BrowserWindowInterface* window) {
    std::vector<std::string> paths;
    TabStripModel* strip = window->GetTabStripModel();
    for (int index = 0; index < strip->count(); ++index) {
      const GURL url = strip->GetWebContentsAt(index)->GetLastCommittedURL();
      paths.push_back(url.PathForRequest());
    }
    return paths;
  }

  size_t RecentlyClosedTabs() {
    sessions::TabRestoreService* service =
        TabRestoreServiceFactory::GetForProfile(browser()->GetProfile());
    size_t count = 0;
    for (const auto& entry : service->entries()) {
      count += entry->type == sessions::tab_restore::Type::TAB ? 1 : 0;
    }
    return count;
  }
};

// covers: resource-optimization/close-duplicate-tabs#same-page-open-three-times
// covers: resource-optimization/undo-closing-duplicates#undo
IN_PROC_BROWSER_TEST_F(HealthDuplicatesTest, SamePageOpenThreeTimesThenUndo) {
  // The window in use: the page in front, and another page.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?Same")));
  AddTab(browser(), "/quiet.html?Other",
         WindowOpenDisposition::NEW_BACKGROUND_TAB);
  // A second window: another page in front, the same page twice behind.
  BrowserWindowInterface* second = CreateBrowser(browser()->GetProfile());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      second, embedded_test_server()->GetURL("/quiet.html?Front")));
  AddTab(second, "/quiet.html?Same", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  AddTab(second, "/quiet.html?Back", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  AddTab(second, "/quiet.html?Same", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  const std::vector<std::string> before = PathsOf(second);
  const size_t closed_before = RecentlyClosedTabs();

  // The panel of the window in use counts 2 to close.
  OpenPanel();
  const base::DictValue metrics = MetricsWhen(
      PanelPage(), base::BindLambdaForTesting([&](const base::DictValue& m) {
        return m.FindIntByDottedPath("duplicates.tabs") == 2;
      }));
  EXPECT_EQ(metrics.FindIntByDottedPath("duplicates.tabs"), 2)
      << metrics.DebugString();
  EXPECT_EQ(metrics.FindIntByDottedPath("duplicates.inUse"), 0);

  // "Close 2 duplicate tabs": the active tab stays, the two others close,
  // and go to Recently closed.
  const base::DictValue result = Send(PanelPage(), "closeDuplicateTabs");
  EXPECT_EQ(result.FindInt("closed"), 2) << result.DebugString();
  EXPECT_EQ(result.FindInt("waiting"), 0);
  EXPECT_EQ(result.FindBool("canUndo"), true);
  EXPECT_EQ(PathsOf(browser()), (std::vector<std::string>{
                                    "/quiet.html?Same", "/quiet.html?Other"}));
  EXPECT_EQ(PathsOf(second), (std::vector<std::string>{"/quiet.html?Front",
                                                       "/quiet.html?Back"}));
  EXPECT_EQ(RecentlyClosedTabs(), closed_before + 2);

  // Undo: each tab back in its window, at its place, behind the tab in
  // front.
  const base::DictValue undo = Send(PanelPage(), "undoCloseDuplicateTabs");
  EXPECT_EQ(undo.FindInt("reopened"), 2) << undo.DebugString();
  EXPECT_EQ(PathsOf(second), before);
  EXPECT_EQ(second->GetTabStripModel()->active_index(), 0);
  EXPECT_EQ(PathsOf(browser()), (std::vector<std::string>{
                                    "/quiet.html?Same", "/quiet.html?Other"}));
  EXPECT_EQ(RecentlyClosedTabs(), closed_before);
}

// covers: resource-optimization/close-duplicate-tabs#different-fragments-are-not-duplicates
IN_PROC_BROWSER_TEST_F(HealthDuplicatesTest,
                       DifferentFragmentsAreNotDuplicates) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?Mail#inbox")));
  AddTab(browser(), "/quiet.html?Mail#sent",
         WindowOpenDisposition::NEW_BACKGROUND_TAB);
  const int count = tabs()->count();

  OpenPanel();
  const base::DictValue metrics = MetricsWhen(
      PanelPage(), base::BindLambdaForTesting([&](const base::DictValue& m) {
        return m.FindIntByDottedPath("duplicates.tabs").has_value();
      }));
  EXPECT_EQ(metrics.FindIntByDottedPath("duplicates.tabs"), 0)
      << metrics.DebugString();
  EXPECT_EQ(Send(PanelPage(), "closeDuplicateTabs").FindInt("closed"), 0);
  EXPECT_EQ(tabs()->count(), count);
}

// A page's "leave site?" prompt stops its own close.
IN_PROC_BROWSER_TEST_F(HealthDuplicatesTest, ALeaveSitePromptStopsItsClose) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?Current")));
  AddTab(browser(), "/leave.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  AddTab(browser(), "/leave.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  // Chromium asks only on a page the user has interacted with.
  for (int index = 1; index <= 2; ++index) {
    content::PrepContentsForBeforeUnloadTest(tabs()->GetWebContentsAt(index));
  }
  const int count = tabs()->count();

  OpenPanel();
  const base::DictValue result = Send(PanelPage(), "closeDuplicateTabs");
  EXPECT_EQ(result.FindInt("closed"), 0) << result.DebugString();
  EXPECT_EQ(result.FindInt("waiting"), 1);
  EXPECT_EQ(result.FindBool("canUndo"), false);

  // The page asks; the user stays.
  javascript_dialogs::AppModalDialogController* dialog =
      ui_test_utils::WaitForAppModalDialog();
  ASSERT_TRUE(dialog);
  EXPECT_TRUE(dialog->is_before_unload_dialog());
  dialog->view()->CancelAppModalDialog();
  Wait(base::Seconds(1));
  EXPECT_EQ(tabs()->count(), count);
  EXPECT_EQ(PathsOf(browser()),
            (std::vector<std::string>{"/quiet.html?Current", "/leave.html",
                                      "/leave.html"}));
  // So that the test's end can close the window without asking.
  for (int index = 1; index <= 2; ++index) {
    ASSERT_TRUE(content::ExecJs(tabs()->GetWebContentsAt(index),
                                "window.onbeforeunload = null;"));
  }
}

// Clearing cached files (task 3.4, design D9).
class HealthCacheTest : public HealthSleepTest {
 protected:
  void SetUpOnMainThread() override {
    // Counted before the server starts, in HealthRowsTest.
    embedded_test_server()->RegisterRequestMonitor(base::BindRepeating(
        [](std::atomic<int>* count,
           const net::test_server::HttpRequest& request) {
          if (request.GetURL().path() == "/cached.bin") {
            ++*count;
          }
        },
        &cached_file_requests_));
    HealthSleepTest::SetUpOnMainThread();
  }

  // Fetches /cached.bin in `tab`, from the cache when it holds it.
  static int FetchCachedFile(content::WebContents* tab) {
    return content::EvalJs(tab,
                           "fetch('/cached.bin').then(r => r.arrayBuffer())"
                           ".then(b => b.byteLength)")
        .ExtractInt();
  }

  // The cache's size, as the panel asks, once it reaches `at_least` bytes:
  // the cache writes its entries a moment after a load.
  base::DictValue CachedFilesOnceAtLeast(double at_least) {
    base::DictValue answer;
    for (int attempt = 0; attempt < 50; ++attempt) {
      answer = Send(PanelPage(), "getCachedFiles");
      if (answer.FindDouble("bytes").value_or(0) >= at_least) {
        break;
      }
      Wait(base::Milliseconds(100));
    }
    return answer;
  }

  std::atomic<int> cached_file_requests_{0};
};

// covers: resource-optimization/clear-cached-files-keeping-sign-ins#clearing-keeps-the-user-signed-in
IN_PROC_BROWSER_TEST_F(HealthCacheTest, ClearingKeepsTheUserSignedIn) {
  // Signed in to a site, with data of its own, in history, and a file of it
  // in the cache: the second fetch comes from the cache.
  const GURL site = embedded_test_server()->GetURL("/signin.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), site));
  content::WebContents* tab = tabs()->GetActiveWebContents();
  ASSERT_TRUE(content::ExecJs(tab, "localStorage.setItem('kept', 'yes');"));
  EXPECT_EQ(FetchCachedFile(tab), kCachedFileBytes);
  EXPECT_EQ(FetchCachedFile(tab), kCachedFileBytes);
  EXPECT_EQ(cached_file_requests_, 1);

  OpenPanel();
  const base::DictValue before = CachedFilesOnceAtLeast(kCachedFileBytes);
  const double size_before = before.FindDouble("bytes").value_or(-1);
  EXPECT_GE(size_before, kCachedFileBytes) << before.DebugString();

  // "Xóa tệp lưu tạm": the size drops to near zero.
  const base::DictValue cleared = Send(PanelPage(), "clearCachedFiles");
  EXPECT_EQ(cleared.FindBool("cleared"), true) << cleared.DebugString();
  const double size_after = cleared.FindDouble("bytes").value_or(-1);
  EXPECT_GE(size_after, 0);
  EXPECT_LT(size_after, 64 * 1024);
  LOG(INFO) << "cache " << size_before / kMiB << " MiB, then " << size_after
            << " B after clearing";

  // The cache is empty: the file comes from the server again.
  EXPECT_EQ(FetchCachedFile(tab), kCachedFileBytes);
  EXPECT_EQ(cached_file_requests_, 2);
  // Still signed in, the site still in history, and its data kept.
  EXPECT_EQ(content::GetCookies(browser()->GetProfile(), site),
            "signed_in=yes");
  ui_test_utils::HistoryEnumerator history(browser()->GetProfile());
  EXPECT_TRUE(std::ranges::find(history.urls(), site) != history.urls().end());
  EXPECT_EQ(content::EvalJs(tab, "localStorage.getItem('kept')"), "yes");
}

// For anything more, Chromium's Delete browsing data dialog.
IN_PROC_BROWSER_TEST_F(HealthCacheTest, DeleteBrowsingDataForAnythingMore) {
  OpenPanel();
  EXPECT_EQ(Send(PanelPage(), "openDeleteBrowsingData").FindBool("opened"),
            true);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tabs()->GetActiveWebContents()->GetVisibleURL() ==
           GURL("chrome://settings/clearBrowserData");
  })) << tabs()->GetActiveWebContents()->GetVisibleURL();
}

// The Memory Saver and Energy Saver switches (task 3.4, design D10), checked
// against what Settings > Performance reads and writes: its prefs, through
// its own chrome.settingsPrivate.
class HealthSaversTest : public HealthSleepTest {
 protected:
  static constexpr char kMemorySaverPref[] =
      "performance_tuning.high_efficiency_mode.state";
  static constexpr char kEnergySaverPref[] =
      "performance_tuning.battery_saver_mode.state";

  // Settings > Performance in a background tab, so that the panel stays
  // open.
  content::WebContents* OpenSettingsBehind() {
    ui_test_utils::NavigateToURLWithDisposition(
        browser(), GURL("chrome://settings/performance"),
        WindowOpenDisposition::NEW_BACKGROUND_TAB,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP);
    return tabs()->GetWebContentsAt(tabs()->count() - 1);
  }

  // A pref as Settings reads it: its value, or its enforcement.
  static base::Value SettingsPref(content::WebContents* settings,
                                  const std::string& pref,
                                  const std::string& field = "value") {
    return content::EvalJs(settings, "chrome.settingsPrivate.getPref('" +
                                         pref + "').then(p => p." + field +
                                         " ?? null)")
        .TakeValue();
  }

  // Waits, from now, for the page's next "savers-changed" event; Take()
  // returns it.
  class NextSavers {
   public:
    explicit NextSavers(content::WebContents* page) : page_(page) {
      EXPECT_TRUE(content::ExecJs(page_, R"(
          window.nextSavers = import('chrome://resources/js/cr.js').then(
              cr => new Promise(resolve => {
                const listener = cr.addWebUiListener('savers-changed',
                    savers => {
                      cr.removeWebUiListener(listener);
                      resolve(JSON.stringify(savers));
                    });
              }));
          // Not the promise, which ExecJs would wait for.
          null;)"));
    }
    base::DictValue Take() {
      const std::string json =
          content::EvalJs(page_, "window.nextSavers").ExtractString();
      std::optional<base::DictValue> savers =
          base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
      return savers ? std::move(*savers) : base::DictValue();
    }

   private:
    raw_ptr<content::WebContents> page_;
  };
};

// covers: resource-optimization/memory-saver-and-energy-saver-switches#switch-and-settings-agree
IN_PROC_BROWSER_TEST_F(HealthSaversTest, SwitchAndSettingsAgree) {
  content::WebContents* settings = OpenSettingsBehind();
  OpenPanel();
  PrefService* local_state = g_browser_process->local_state();
  const int level = local_state->GetInteger(
      performance_manager::user_tuning::prefs::kMemorySaverModeAggressiveness);

  // The panel turns Memory Saver on: Settings reads it on.
  base::DictValue savers = Send(PanelPage(), "setMemorySaver", "true");
  EXPECT_EQ(savers.FindBoolByDottedPath("memorySaver.on"), true)
      << savers.DebugString();
  EXPECT_EQ(savers.FindBoolByDottedPath("memorySaver.managed"), false);
  EXPECT_EQ(SettingsPref(settings, kMemorySaverPref),
            base::Value(static_cast<int>(
                performance_manager::user_tuning::prefs::MemorySaverModeState::
                    kEnabled)));
  // At the level it had.
  EXPECT_EQ(local_state->GetInteger(performance_manager::user_tuning::prefs::
                                        kMemorySaverModeAggressiveness),
            level);

  // Settings turns it off: the open panel hears it.
  NextSavers next(PanelPage());
  ASSERT_EQ(content::EvalJs(settings, std::string("chrome.settingsPrivate.setPref('") +
                                          kMemorySaverPref + "', 0)"),
            true);
  savers = next.Take();
  EXPECT_EQ(savers.FindBoolByDottedPath("memorySaver.on"), false)
      << savers.DebugString();
  EXPECT_EQ(Send(PanelPage(), "getSavers").FindBoolByDottedPath(
                "memorySaver.on"),
            false);

  // No battery on this computer (Linux has no battery sampler; the Windows
  // test machine has none): no Energy Saver switch, and the panel cannot set
  // it. HealthEnergySaverTest is the computer with one.
  ASSERT_FALSE(performance_manager::user_tuning::BatterySaverModeManager::
                   GetInstance()
                       ->DeviceHasBattery());
  const base::Value energy_before = SettingsPref(settings, kEnergySaverPref);
  savers = Send(PanelPage(), "setEnergySaver", "false");
  EXPECT_EQ(savers.FindBoolByDottedPath("energySaver.shown"), false)
      << savers.DebugString();
  EXPECT_EQ(SettingsPref(settings, kEnergySaverPref), energy_before);
}

// A laptop on battery: the Energy Saver switch.
class HealthEnergySaverTest : public HealthBatteryTest {
 protected:
  std::optional<base::BatteryLevelProvider::BatteryState> BatteryState()
      override {
    return base::test::TestBatteryLevelProvider::CreateBatteryState(
        /*battery_count=*/1, /*is_external_power_connected=*/false,
        /*charge_percent=*/64);
  }
};

// covers: resource-optimization/memory-saver-and-energy-saver-switches#switch-and-settings-agree
IN_PROC_BROWSER_TEST_F(HealthEnergySaverTest, EnergySaverAndSettingsAgree) {
  ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://settings/performance"),
      WindowOpenDisposition::NEW_BACKGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP);
  TabStripModel* tabs = browser()->GetTabStripModel();
  content::WebContents* settings = tabs->GetWebContentsAt(tabs->count() - 1);
  OpenPanel();
  const auto settings_value = [&] {
    return content::EvalJs(settings,
                           "chrome.settingsPrivate.getPref('performance_tuning"
                           ".battery_saver_mode.state').then(p => p.value)")
        .ExtractInt();
  };
  using performance_manager::user_tuning::prefs::BatterySaverModeState;
  // As the panel's script sends a request.
  const auto send = [&](const std::string& message,
                        const std::string& args = "") {
    const std::string json =
        content::EvalJs(PanelPage(),
                        "import('chrome://resources/js/cr.js').then(cr => "
                        "cr.sendWithPromise('" +
                            message + "'" + (args.empty() ? "" : ", " + args) +
                            ")).then(result => JSON.stringify(result))")
            .ExtractString();
    std::optional<base::DictValue> answer =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    return answer ? std::move(*answer) : base::DictValue();
  };

  // Shown once the battery is known.
  base::DictValue savers;
  for (int attempt = 0; attempt < 50; ++attempt) {
    savers = send("getSavers");
    if (savers.FindBoolByDottedPath("energySaver.shown") == true) {
      break;
    }
    Wait(base::Milliseconds(100));
  }
  EXPECT_EQ(savers.FindBoolByDottedPath("energySaver.shown"), true)
      << savers.DebugString();

  // Off, then on at Chromium's default of 20% battery.
  savers = send("setEnergySaver", "false");
  EXPECT_EQ(savers.FindBoolByDottedPath("energySaver.on"), false);
  EXPECT_EQ(settings_value(), static_cast<int>(BatterySaverModeState::kDisabled));
  savers = send("setEnergySaver", "true");
  EXPECT_EQ(savers.FindBoolByDottedPath("energySaver.on"), true);
  EXPECT_EQ(settings_value(),
            static_cast<int>(BatterySaverModeState::kEnabledBelowThreshold));

  // "On whenever unplugged", chosen in Settings, reads on, and turning the
  // panel's switch on keeps it.
  ASSERT_EQ(content::EvalJs(settings,
                            "chrome.settingsPrivate.setPref('performance_tuning"
                            ".battery_saver_mode.state', 2)"),
            true);
  savers = send("setEnergySaver", "true");
  EXPECT_EQ(savers.FindBoolByDottedPath("energySaver.on"), true);
  EXPECT_EQ(settings_value(),
            static_cast<int>(BatterySaverModeState::kEnabledOnBattery));
}

// A policy turns Memory Saver off.
class HealthManagedSaverTest : public HealthSaversTest {
 protected:
  void SetUpInProcessBrowserTestFixture() override {
    HealthSaversTest::SetUpInProcessBrowserTestFixture();
    provider_.SetDefaultReturns(
        /*is_initialization_complete_return=*/true,
        /*is_first_policy_load_complete_return=*/true);
    policy::PolicyMap policies;
    policies.Set(policy::key::kHighEfficiencyModeEnabled,
                 policy::POLICY_LEVEL_MANDATORY, policy::POLICY_SCOPE_MACHINE,
                 policy::POLICY_SOURCE_PLATFORM, base::Value(false),
                 /*external_data_fetcher=*/nullptr);
    provider_.UpdateChromePolicy(policies);
    policy::BrowserPolicyConnector::SetPolicyProviderForTesting(&provider_);
  }

  testing::NiceMock<policy::MockConfigurationPolicyProvider> provider_;
};

// covers: resource-optimization/memory-saver-and-energy-saver-switches#managed-by-policy
IN_PROC_BROWSER_TEST_F(HealthManagedSaverTest, ManagedByPolicy) {
  content::WebContents* settings = OpenSettingsBehind();
  OpenPanel();
  base::DictValue savers = Send(PanelPage(), "getSavers");
  EXPECT_EQ(savers.FindBoolByDottedPath("memorySaver.on"), false)
      << savers.DebugString();
  EXPECT_EQ(savers.FindBoolByDottedPath("memorySaver.managed"), true);
  EXPECT_EQ(PageString(PanelPage(), "managedByOrganization"),
            l10n_util::GetStringUTF8(IDS_VIETBROWSER_HEALTH_MANAGED));
  // Settings shows it fixed too.
  EXPECT_EQ(SettingsPref(settings, kMemorySaverPref, "enforcement"),
            base::Value("ENFORCED"));

  // The switch cannot be changed.
  savers = Send(PanelPage(), "setMemorySaver", "true");
  EXPECT_EQ(savers.FindBoolByDottedPath("memorySaver.on"), false)
      << savers.DebugString();
  EXPECT_EQ(SettingsPref(settings, kMemorySaverPref), base::Value(0));
}

// Every action of the panel and the page, watched from outside the
// browser's own folders (task 3.4).
using FileList = std::map<base::FilePath, std::pair<int64_t, base::Time>>;

// Every file and folder under `root`, with its size and the time it last
// changed.
FileList ListFiles(const base::FilePath& root) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  FileList files;
  base::FileEnumerator walk(
      root, /*recursive=*/true,
      base::FileEnumerator::FILES | base::FileEnumerator::DIRECTORIES);
  for (base::FilePath path = walk.Next(); !path.empty(); path = walk.Next()) {
    // Each entry's own record, not the listing's copy of it: on Windows the
    // listing can give a folder's time from before its last change (NTFS
    // updates that copy later).
    base::File::Info info;
    files[path] = base::GetFileInfo(path, &info)
                      ? std::make_pair(info.size, info.last_modified)
                      : std::make_pair(int64_t{-1}, base::Time());
  }
  return files;
}

class HealthActionsStayInsideTest : public HealthCacheTest {
 protected:
  // Another application's folders, as a browser lays them out: a profile
  // with cookies and a cache.
  static void PlantOtherApplication(const base::FilePath& root) {
    base::ScopedAllowBlockingForTesting allow_blocking;
    for (const char* file :
         {"Default/Cookies", "Default/History", "Default/Cache/Cache_Data/data_0",
          "Default/Cache/Cache_Data/f_000001", "Local State"}) {
      const base::FilePath path = root.AppendASCII(file);
      ASSERT_TRUE(base::CreateDirectory(path.DirName()));
      ASSERT_TRUE(base::WriteFile(path, std::string(4096, 'o')));
    }
  }
};

// covers: resource-optimization/actions-stay-inside-the-browser#no-action-on-other-applications
IN_PROC_BROWSER_TEST_F(HealthActionsStayInsideTest,
                       NoActionOnOtherApplications) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  // Another application next to the browser's folder, where a wrong path
  // would land first, and one in a folder of its own.
  base::FilePath user_data;
  ASSERT_TRUE(base::PathService::Get(chrome::DIR_USER_DATA, &user_data));
  base::ScopedTempDir next_to_browser;
  ASSERT_TRUE(next_to_browser.Set(
      user_data.AddExtensionASCII("other-application")));
  base::ScopedTempDir elsewhere;
  ASSERT_TRUE(elsewhere.CreateUniqueTempDir());
  PlantOtherApplication(next_to_browser.GetPath());
  PlantOtherApplication(elsewhere.GetPath());
  const FileList next_before = ListFiles(next_to_browser.GetPath());
  const FileList elsewhere_before = ListFiles(elsewhere.GetPath());
  // Five files in three folders.
  ASSERT_EQ(next_before.size(), 8u);
  // Another application's process, waiting 300 s.
#if BUILDFLAG(IS_WIN)
  base::FilePath system;
  ASSERT_TRUE(base::PathService::Get(base::DIR_SYSTEM, &system));
  base::CommandLine waiting(system.Append(L"PING.EXE"));
  waiting.AppendArg("-n");
  waiting.AppendArg("300");
  waiting.AppendArg("127.0.0.1");
  base::LaunchOptions options;
  options.start_hidden = true;
#else
  base::CommandLine waiting(
      base::CommandLine::StringVector{"/bin/sleep", "300"});
  base::LaunchOptions options;
#endif
  base::Process other = base::LaunchProcess(waiting, options);
  ASSERT_TRUE(other.IsValid());

  // Tabs for every action: a page, its duplicate, and cached files.
  const GURL site = embedded_test_server()->GetURL("/signin.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), site));
  EXPECT_EQ(FetchCachedFile(tabs()->GetActiveWebContents()), kCachedFileBytes);
  const int heavy = AddTab(browser(), "/heavy.html",
                           WindowOpenDisposition::NEW_BACKGROUND_TAB);
  AddTab(browser(), "/quiet.html?Twice",
         WindowOpenDisposition::NEW_BACKGROUND_TAB);
  AddTab(browser(), "/quiet.html?Twice",
         WindowOpenDisposition::NEW_BACKGROUND_TAB);

  // Every action of the panel.
  OpenPanel();
  content::WebContents* panel = PanelPage();
  EXPECT_EQ(Send(panel, "sleepTab", base::NumberToString(heavy)).FindInt("tabs"),
            1);
  EXPECT_GE(Send(panel, "sleepInactiveTabs").FindInt("tabs").value_or(-1), 0);
  EXPECT_EQ(Send(panel, "closeDuplicateTabs").FindInt("closed"), 1);
  EXPECT_EQ(Send(panel, "undoCloseDuplicateTabs").FindInt("reopened"), 1);
  EXPECT_TRUE(Send(panel, "getCachedFiles").FindDouble("bytes"));
  EXPECT_EQ(Send(panel, "clearCachedFiles").FindBool("cleared"), true);
  Send(panel, "setMemorySaver", "true");
  Send(panel, "setMemorySaver", "false");
  Send(panel, "setEnergySaver", "true");
  Send(panel, "getSavers");
  // And the page's, which shares them, ending with the dialog it opens.
  content::WebContents* page = OpenPageInOwnWindow();
  EXPECT_EQ(Send(page, "clearCachedFiles").FindBool("cleared"), true);
  EXPECT_EQ(Send(page, "openDeleteBrowsingData").FindBool("opened"), true);
  Wait(base::Seconds(1));

  // Nothing of the other application changed, and its process runs.
  EXPECT_EQ(ListFiles(next_to_browser.GetPath()), next_before);
  EXPECT_EQ(ListFiles(elsewhere.GetPath()), elsewhere_before);
  int exit_code = 0;
  EXPECT_FALSE(other.WaitForExitWithTimeout(base::TimeDelta(), &exit_code))
      << "the other application's process ended, with " << exit_code;
  other.Terminate(/*exit_code=*/0, /*wait=*/true);
}

// On battery, at 15%: under Energy Saver's threshold.
class HealthLowBatteryTest : public HealthBatteryTest {
 protected:
  std::optional<base::BatteryLevelProvider::BatteryState> BatteryState()
      override {
    return base::test::TestBatteryLevelProvider::CreateBatteryState(
        /*battery_count=*/1, /*is_external_power_connected=*/false,
        /*charge_percent=*/15);
  }
};

IN_PROC_BROWSER_TEST_F(HealthLowBatteryTest, BatteryLowOnBatteryPower) {
  ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return controller()->GetAlertMarkForTesting(); }))
      << "no alert mark for a low battery";
  EXPECT_EQ(button()->GetTooltipText(),
            l10n_util::GetStringFUTF16(
                IDS_VIETBROWSER_HEALTH_ALERT_TOOLTIP,
                l10n_util::GetStringUTF16(
                    IDS_VIETBROWSER_HEALTH_CAUSE_BATTERY)));
}

// With the feature off: no Health button, and Chromium's alert keeps its
// own default.
class HealthCenterOffTest : public InProcessBrowserTest {
 public:
  HealthCenterOffTest() {
    feature_list_.InitAndDisableFeature(kVietBrowserHealthCenter);
  }

 private:
  base::test::ScopedFeatureList feature_list_;
};

IN_PROC_BROWSER_TEST_F(HealthCenterOffTest, ChromiumAlertKeepsItsDefault) {
  EXPECT_FALSE(HealthPanelController::From(browser()));
  const PrefService::Preference* setting =
      g_browser_process->local_state()->FindPreference(
          kPerformanceInterventionNotificationEnabled);
  ASSERT_TRUE(setting);
  EXPECT_TRUE(setting->IsDefaultValue());
  EXPECT_TRUE(setting->GetValue()->GetBool());
}


// The panel and the page as drawn (task 4.1, design D2, D5).

// Runs `expression` in `page` until its value is truthy, for at most
// `timeout`, and returns that value; after `timeout`, {timedOut: <the
// page's text>}, to show in a failure. The expression can use:
//   q(selector): the element, as document.querySelector gives it;
//   shown(element): whether neither it nor a parent is hidden;
//   clean(text): the text with its spaces collapsed;
//   text(selector): the element's text, cleaned, or null while it is not
//     shown;
//   within(root, selector): the same, inside `root`;
//   row(name): the shown list item or table row whose first cell reads
//     `name`, or null.
base::Value DrawnWhen(content::WebContents* page,
                      const std::string& expression,
                      base::TimeDelta timeout = base::Seconds(15)) {
  if (!page) {
    ADD_FAILURE() << "no page: the panel closed";
    return base::Value();
  }
  const std::string script = R"js((() => {
    const q = selector => document.querySelector(selector);
    const shown = e => !!e && !e.closest('[hidden]');
    const clean = s => s.replace(/\s+/g, ' ').trim();
    const within = (root, selector) => {
      const e = root && root.querySelector(selector);
      return shown(e) ? clean(e.textContent) : null;
    };
    const text = selector => within(document, selector);
    const row = name => [...document.querySelectorAll('li.row, tbody tr')]
        .find(r => shown(r) && r.firstElementChild &&
                   clean(r.firstElementChild.textContent) === name) || null;
    const end = performance.now() + )js" +
                             base::NumberToString(timeout.InMilliseconds()) +
                             R"js(;
    return new Promise(resolve => {
      const check = () => {
        let value = null;
        try {
          value = ()js" + expression + R"js();
        } catch (e) {}
        if (value) {
          resolve(JSON.stringify(value));
        } else if (performance.now() > end) {
          resolve(JSON.stringify({timedOut: clean(document.body.innerText)}));
        } else {
          setTimeout(check, 100);
        }
      };
      check();
    });
  })())js";
  std::optional<base::Value> value = base::JSONReader::Read(
      content::EvalJs(page, script).ExtractString(), base::JSON_PARSE_RFC);
  return value ? std::move(*value) : base::Value();
}

// DrawnWhen's value as text: the string it gives, or the value written out.
std::string DrawnText(content::WebContents* page,
                      const std::string& expression,
                      base::TimeDelta timeout = base::Seconds(15)) {
  const base::Value value = DrawnWhen(page, expression, timeout);
  return value.is_string() ? value.GetString() : value.DebugString();
}

// Clicks the element `element` gives, once it is shown and enabled, as the
// user does.
void ClickWhenReady(content::WebContents* page, const std::string& element) {
  EXPECT_EQ(DrawnText(page, "(e => shown(e) && !e.disabled && "
                            "(e.click(), 'clicked'))(" +
                                element + ")"),
            "clicked")
      << element;
}

// A fixture whose interface is in Vietnamese: the words of the panel and
// the page are checked as a Vietnamese user reads them.
template <class Base>
class InVietnamese : public Base {
 private:
  ScopedSystemUiLanguages system_languages_{"vi"};
};

class HealthDrawnTest : public InVietnamese<HealthDuplicatesTest> {};

// covers: health-center/full-health-page#opening-the-page
// covers: builtin-page-addresses/short-names-for-vietbrowsers-own-pages#health-page
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, OpeningThePage) {
  ASSERT_EQ(g_browser_process->GetApplicationLocale(), "vi");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?First")));
  AddTab(browser(), "/heavy.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  BrowserWindowInterface* second = CreateBrowser(browser()->GetProfile());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      second, embedded_test_server()->GetURL("/quiet.html?Second")));

  // "Xem chi tiết" opens the page in a new tab of the panel's window.
  OpenPanel();
  const int count = tabs()->count();
  EXPECT_EQ(DrawnText(PanelPage(), "text('#details')"), "Xem chi tiết");
  ClickWhenReady(PanelPage(), "q('#details')");
  ASSERT_TRUE(
      base::test::RunUntil([&] { return tabs()->count() == count + 1; }));
  content::WebContents* page = tabs()->GetActiveWebContents();
  ASSERT_TRUE(content::WaitForLoadStop(page));
  EXPECT_EQ(page->GetLastCommittedURL(), GURL(kHealthPageURL));
  // The address bar shows the page's short address
  // (change rebrand-addresses-and-program-name).
  EXPECT_EQ(BrowserView::GetBrowserViewForBrowser(browser())
                ->GetLocationBarView()
                ->omnibox_view()
                ->GetText(),
            u"vietbrowser://health");

  // Every tab of the profile, in both windows, with its window, its memory,
  // CPU and network use, and "Cho ngủ" or why not, once each was measured
  // twice. Two windows: the window column shows.
  const std::map<std::string, std::string> expected = {
      {"First", "Cửa sổ 1"},
      {"Heavy", "Cửa sổ 1"},
      {base::UTF16ToUTF8(page->GetTitle()), "Cửa sổ 1"},
      {"Second", "Cửa sổ 2"}};
  const base::Value rows = DrawnWhen(page, R"js(
      (rows => rows.length === 4 &&
               rows.every(r => r[2] !== '—' && r[3] !== '—') && rows)(
          [...document.querySelectorAll('#tabs tr')].map(
              r => [...r.cells].map(c => clean(c.textContent)))))js");
  ASSERT_TRUE(rows.is_list()) << rows.DebugString();
  std::map<std::string, std::string> windows;
  for (const base::Value& row : rows.GetList()) {
    const base::ListValue& cells = row.GetList();
    ASSERT_EQ(cells.size(), 6u) << row.DebugString();
    windows[cells[0].GetString()] = cells[1].GetString();
    const std::string& memory = cells[2].GetString();
    EXPECT_TRUE(base::EndsWith(memory, " MB") || base::EndsWith(memory, " GB"))
        << row.DebugString();
    EXPECT_TRUE(base::EndsWith(cells[3].GetString(), "%")) << row.DebugString();
    EXPECT_TRUE(base::EndsWith(cells[4].GetString(), "/s"))
        << row.DebugString();
    EXPECT_FALSE(cells[5].GetString().empty()) << row.DebugString();
  }
  EXPECT_EQ(windows, expected) << rows.DebugString();
  EXPECT_EQ(DrawnText(page, "!q('#tabs-table').classList.contains("
                            "'one-window') && shown(q('th.window-column')) && "
                            "text('th.window-column')"),
            "Cửa sổ");
  // A tab in the background can sleep: its last cell is the button alone.
  EXPECT_EQ(DrawnText(page, "(r => r && within(r, 'td:nth-child(6)'))("
                            "row('Heavy'))"),
            "Cho ngủ");
  // The browser's other processes, as one row with their memory.
  EXPECT_EQ(
      DrawnText(page, "(r => r && /[MG]B$/.test(within(r, 'td:nth-child(3)')) "
                      "&& 'measured')(row('Các phần khác của trình duyệt'))"),
      "measured");
  EXPECT_EQ(content::EvalJs(page, "document.querySelectorAll('tbody#tab-groups"
                                  " tr').length"),
            1);
}

// One window, no extension: no window column and no section about
// extensions (task 4.3).
// covers: health-center/full-health-page#one-window-no-extension
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, OneWindowNoExtension) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?First")));
  AddTab(browser(), "/heavy.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL(kHealthPageURL), WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  content::WebContents* page = tabs()->GetActiveWebContents();
  EXPECT_EQ(DrawnText(page, "(rows => rows.length === 3 && "
                            "q('#tabs-table').classList.contains('one-window')"
                            " && getComputedStyle(q('th.window-column')).display)("
                            "q('#tabs').rows)"),
            "none");
  EXPECT_EQ(DrawnText(page, "row('Heavy') && "
                            "getComputedStyle(row('Heavy').cells[1]).display"),
            "none");
  // One table, one heading over it: "Tab và tiện ích".
  EXPECT_EQ(content::EvalJs(page, "[...document.querySelectorAll('table')]"
                                  ".length"),
            1);
  EXPECT_EQ(content::EvalJs(page, "[...document.querySelectorAll('h2')]"
                                  ".map(h => h.textContent.trim()).join('|')"),
            "Tab và tiện ích");
  EXPECT_EQ(content::EvalJs(page, "document.body.innerText.includes("
                                  "'Không có tiện ích nào')"),
            false);
}

// covers: health-center/language-and-accessibility#vietnamese-number-format
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, VietnameseNumberFormat) {
  ASSERT_EQ(g_browser_process->GetApplicationLocale(), "vi");
  OpenPanel();
  // The panel's formatter, and the values it drew from an update: its own
  // listener, added when it loaded, runs before this one.
  const std::string json = content::EvalJs(PanelPage(), R"js(
      Promise.all([
        import('./format.js'),
        import('chrome://resources/js/cr.js'),
        import('chrome://resources/js/load_time_data.js'),
      ]).then(([format, cr, {loadTimeData}]) => new Promise(resolve => {
        const listener = cr.addWebUiListener('metrics-changed', metrics => {
          const memory = metrics.browser && metrics.browser.memory;
          const total = metrics.computer && metrics.computer.memoryTotal;
          if (memory === undefined || !total) {
            return;
          }
          cr.removeWebUiListener(listener);
          const lines =
              document.querySelectorAll('#card-memory .card-lines span');
          resolve(JSON.stringify({
            language: document.documentElement.lang,
            twoAndAHalfGB: format.formatBytes(2.5 * 1024 ** 3),
            smallPercent: format.formatPercent(3.45),
            drawnBrowserMemory: lines[0].textContent,
            browserMemory: loadTimeData.getString('browser') + ' ' +
                format.formatBytes(memory),
          }));
        });
      })))js")
                               .ExtractString();
  const std::optional<base::DictValue> values =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  ASSERT_TRUE(values) << json;
  EXPECT_EQ(*values->FindString("language"), "vi");
  // With a space that does not break between the number and its unit.
  EXPECT_EQ(*values->FindString("twoAndAHalfGB"), "2,5\u00a0GB");
  EXPECT_EQ(*values->FindString("smallPercent"), "3,5%");
  EXPECT_EQ(*values->FindString("drawnBrowserMemory"),
            *values->FindString("browserMemory"));
  LOG(INFO) << "drawn: " << *values->FindString("drawnBrowserMemory");
}

// The panel's values, then the CPU order chosen with the toggle (tasks 2.1,
// 2.2).
// covers: resource-monitoring/heaviest-tabs-and-extensions#a-cpu-heavy-page
// covers: resource-monitoring/platform-support#a-value-the-platform-cannot-provide
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, ValuesAndTheCpuOrder) {
  AddTab(browser(), "/heavy.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  AddTab(browser(), "/busy.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  OpenPanel();

  // Memory, CPU and disk, each with a value; no battery card on a computer
  // without a battery.
  const base::Value cards = DrawnWhen(PanelPage(), R"js(
      (cards => cards.length === 4 &&
                cards.slice(0, 3).every(c => c && !c.includes('—')) &&
                cards)(
          [...document.querySelectorAll('#values .card')].map(
              c => shown(c) ? clean(c.textContent) : null)))js");
  ASSERT_TRUE(cards.is_list()) << cards.DebugString();
  EXPECT_TRUE(cards.GetList()[3].is_none()) << cards.DebugString();
  LOG(INFO) << "cards: " << cards.DebugString();

  // Memory order first: the heavy tab leads.
  EXPECT_EQ(DrawnText(PanelPage(),
                      "text('#heaviest li .row-name') === 'Heavy' && "
                      "q('#order-memory').getAttribute('aria-pressed')"),
            "true");
  // CPU order: the busy tab leads, and the toggle shows the choice.
  ClickWhenReady(PanelPage(), "q('#order-cpu')");
  EXPECT_EQ(DrawnText(PanelPage(),
                      "text('#heaviest li .row-name') === 'Busy' && "
                      "[q('#order-cpu').getAttribute('aria-pressed'), "
                      "q('#order-memory').getAttribute('aria-pressed')]"
                      ".join()"),
            "true,false");
}

// The browser's memory appears once, on the memory card; "Máy tính" is not
// written on every card, and no sentence repeats a card's value (task 4.3).
// covers: health-center/one-card-per-resource#each-value-once
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, EachValueOnce) {
  AddTab(browser(), "/heavy.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  OpenPanel();
  const base::Value drawn = DrawnWhen(PanelPage(), R"js(
      (line => line && !line.includes('—') && (value => ({
        line,
        times: clean(document.body.innerText).split(value).length - 1,
        computer: document.body.innerText.includes('Máy tính'),
        summary: !!document.getElementById('summary'),
        icons: [...document.querySelectorAll('#values .card')].filter(shown)
            .every(c => !!c.querySelector(
                'dt svg.icon[aria-hidden="true"]')),
      }))(line.replace('Trình duyệt ', '')))(
          text('#card-memory .card-lines span')))js");
  ASSERT_TRUE(drawn.is_dict()) << drawn.DebugString();
  const base::DictValue& values = drawn.GetDict();
  EXPECT_TRUE(base::StartsWith(*values.FindString("line"), "Trình duyệt "))
      << drawn.DebugString();
  EXPECT_EQ(values.FindInt("times"), 1) << drawn.DebugString();
  EXPECT_EQ(values.FindBool("computer"), false) << drawn.DebugString();
  EXPECT_EQ(values.FindBool("summary"), false) << drawn.DebugString();
  EXPECT_EQ(values.FindBool("icons"), true) << drawn.DebugString();
}

// covers: health-center/each-action-where-it-helps#actions-on-their-cards
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, ActionsOnTheirCards) {
  AddTab(browser(), "/heavy.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  OpenPanel();
  EXPECT_EQ(DrawnText(PanelPage(),
                      "shown(q('#sleep-inactive')) && "
                      "text('#sleep-inactive span:first-child') && "
                      "shown(q('#memory-saver')) && "
                      "q('#card-memory').contains(q('#sleep-inactive')) && "
                      "q('#card-memory').contains(q('#memory-saver')) && "
                      "q('#card-disk').contains(q('#clear-cache')) && "
                      "!q('#card-cpu .card-actions').checkVisibility() && "
                      "'on their cards'"),
            "on their cards");
}

// Only the visible tab, open once: neither tab action is shown, and no
// button stands disabled in their place.
// covers: health-center/each-action-where-it-helps#nothing-to-do
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, NothingToDo) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?Only")));
  OpenPanel();
  // Once the values are drawn, the actions have been told what can be done.
  EXPECT_EQ(
      DrawnText(PanelPage(),
                "(v => v && !v.includes('—') && "
                "!shown(q('#sleep-inactive')) && "
                "!shown(q('#close-duplicates')) && q('#suggestions').hidden && "
                "!q('#sleep-inactive').closest('.action').checkVisibility() && "
                "[...document.querySelectorAll('button')].filter(b => "
                "b.disabled && b.checkVisibility()).length === 0 && "
                "'nothing shown')(text('#card-memory .card-value'))"),
      "nothing shown");
  EXPECT_EQ(content::EvalJs(PanelPage(),
                            "document.body.innerText.includes('Không có tab "
                            "trùng') || document.body.innerText.includes("
                            "'Hiện không có tab nào')"),
            false);
}

// covers: health-center/incognito-and-other-profiles-stay-private#incognito-tabs-open
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, IncognitoTabsRow) {
  BrowserWindowInterface* incognito = CreateIncognitoBrowser();
  AddTab(incognito, "/quiet.html?PrivateA", WindowOpenDisposition::CURRENT_TAB);
  AddTab(incognito, "/quiet.html?PrivateB",
         WindowOpenDisposition::NEW_FOREGROUND_TAB);
  OpenPanel();
  const std::string memory = DrawnText(
      PanelPage(),
      "(r => r && (m => m && !m.includes('—') && m)("
      "within(r, '.row-value')))(row('2 tab ẩn danh'))");
  EXPECT_TRUE(base::EndsWith(memory, " MB")) << memory;
  EXPECT_EQ(content::EvalJs(PanelPage(),
                            "document.body.textContent.includes('Private')"),
            false);
}

// covers: resource-optimization/put-a-tab-to-sleep#sleeping-a-heavy-tab
// covers: resource-optimization/protected-tabs-are-not-put-to-sleep#tab-playing-audio
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, SleepButtonAndAReasonInItsPlace) {
  AddTab(browser(), "/heavy.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  const int heavy = tabs()->count() - 1;
  AddTab(browser(), "/audio.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  content::WebContents* audio = tabs()->GetWebContentsAt(tabs()->count() - 1);
  ASSERT_EQ(content::EvalJs(audio, "play()"), "OK");
  ASSERT_TRUE(base::test::RunUntil([&] { return audio->IsCurrentlyAudible(); }));
  OpenPanel();

  // The heavy tab's row offers "Cho ngủ", named with the tab's title; the
  // audio tab's row gives the reason in its place.
  EXPECT_EQ(DrawnText(PanelPage(),
                      "(r => r && (b => b && [clean(b.textContent), "
                      "b.getAttribute('aria-label')].join(' | '))("
                      "r.querySelector('button')))(row('Heavy'))"),
            "Cho ngủ | Cho ngủ Heavy");
  EXPECT_EQ(DrawnText(PanelPage(),
                      "(r => r && !r.querySelector('button') && "
                      "within(r, '.reason'))(row('Audio'))"),
            "Đang phát âm thanh");

  // "Cho ngủ": the tab sleeps, and its row says so.
  ClickWhenReady(PanelPage(),
                 "(r => r && r.querySelector('button'))(row('Heavy'))");
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return tabs()->GetWebContentsAt(heavy)->WasDiscarded(); }));
  EXPECT_EQ(
      DrawnText(PanelPage(), "(r => r && within(r, '.reason'))(row('Heavy'))"),
      l10n_util::GetStringUTF8(IDS_VIETBROWSER_HEALTH_SLEEP_STATE_ASLEEP));
  EXPECT_TRUE(audio->IsCurrentlyAudible());
}

// covers: resource-optimization/sleep-inactive-tabs-with-a-preview#preview-and-result
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, SleepInactiveTabsPreviewAndResult) {
  // Seven tabs of 160 MB in the background: more than 1 GB together.
  for (int tab = 1; tab <= 7; ++tab) {
    AddTab(browser(), "/heavy.html?160",
           WindowOpenDisposition::NEW_BACKGROUND_TAB);
  }
  OpenPanel();

  // The preview: "Cho 7 tab không dùng ngủ", about the memory those tabs
  // use, in GB with a decimal comma.
  const base::Value preview = DrawnWhen(
      PanelPage(),
      "(label => label === 'Cho 7 tab không dùng ngủ' && "
      "/ GB$/.test(text('#sleep-inactive .estimate')) && "
      "[label, text('#sleep-inactive .estimate')])("
      "text('#sleep-inactive span:first-child'))",
      base::Seconds(25));
  ASSERT_TRUE(preview.is_list()) << preview.DebugString();
  const std::string& estimate = preview.GetList()[1].GetString();
  EXPECT_TRUE(base::StartsWith(estimate, "khoảng ")) << estimate;
  EXPECT_NE(estimate.find(','), std::string::npos) << estimate;

  // The result: the memory freed, and seven tabs asleep.
  ClickWhenReady(PanelPage(), "q('#sleep-inactive')");
  const std::string freed = DrawnText(PanelPage(), "text('#sleep-result')");
  EXPECT_TRUE(base::StartsWith(freed, "Đã giải phóng khoảng ")) << freed;
  EXPECT_TRUE(base::EndsWith(freed, " GB") || base::EndsWith(freed, " MB"))
      << freed;
  for (int index = 1; index <= 7; ++index) {
    EXPECT_TRUE(tabs()->GetWebContentsAt(index)->WasDiscarded()) << index;
  }
  // Nothing left to put to sleep, from the next update: the button goes,
  // and the result stays on the memory card (task 4.3).
  EXPECT_EQ(DrawnText(PanelPage(),
                      "!shown(q('#sleep-inactive')) && "
                      "q('#card-memory').contains(q('#sleep-result')) && "
                      "text('#sleep-result')"),
            freed);
  LOG(INFO) << "preview " << estimate << "; " << freed;
}

// covers: resource-optimization/close-duplicate-tabs#same-page-open-three-times
// covers: resource-optimization/undo-closing-duplicates#undo
IN_PROC_BROWSER_TEST_F(HealthDrawnTest, CloseDuplicatesThenUndo) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?Same")));
  AddTab(browser(), "/quiet.html?Same",
         WindowOpenDisposition::NEW_BACKGROUND_TAB);
  AddTab(browser(), "/quiet.html?Same",
         WindowOpenDisposition::NEW_BACKGROUND_TAB);
  OpenPanel();
  constexpr char kCloseWhenTwo[] =
      "(e => shown(e) && !e.disabled && "
      "text('#close-duplicates') === 'Đóng 2 tab trùng' && "
      "(window.clickedAt = performance.now(), e.click(), 'clicked'))("
      "q('#close-duplicates'))";

  // "Đóng 2 tab trùng", then "Đã đóng 2 tab." with "Hoàn tác"; Undo
  // reopens them.
  EXPECT_EQ(DrawnText(PanelPage(), kCloseWhenTwo), "clicked");
  EXPECT_EQ(DrawnText(PanelPage(),
                      "text('#undo') && [text('#duplicates-result span'), "
                      "text('#undo')].join(' ')"),
            "Đã đóng 2 tab. Hoàn tác");
  EXPECT_EQ(tabs()->count(), 1);
  ClickWhenReady(PanelPage(), "q('#undo')");
  EXPECT_EQ(DrawnText(PanelPage(),
                      "(t => t === 'Đã mở lại 2 tab' && t)("
                      "text('#duplicates-result span'))"),
            "Đã mở lại 2 tab");
  // Back at their places, behind the tab in front, and the panel stays
  // open.
  EXPECT_EQ(tabs()->count(), 3);
  EXPECT_EQ(tabs()->active_index(), 0);
  EXPECT_TRUE(PanelShown());

  // Closed again: "Hoàn tác" stays for 10 seconds, and the tabs stay
  // closed.
  EXPECT_EQ(DrawnText(PanelPage(), kCloseWhenTwo), "clicked");
  EXPECT_EQ(DrawnText(PanelPage(), "text('#undo')"), "Hoàn tác");
  const base::Value shown_for =
      DrawnWhen(PanelPage(), "!text('#undo') && performance.now() - clickedAt",
                base::Seconds(14));
  ASSERT_TRUE(shown_for.is_double() || shown_for.is_int())
      << shown_for.DebugString();
  EXPECT_GE(shown_for.GetDouble(), 10000);
  EXPECT_LE(shown_for.GetDouble(), 11000);
  EXPECT_EQ(tabs()->count(), 1);
  LOG(INFO) << "Undo shown for " << shown_for.GetDouble() << " ms";
}

class HealthDrawnCacheTest : public InVietnamese<HealthCacheTest> {};

// covers: resource-optimization/clear-cached-files-keeping-sign-ins#clearing-keeps-the-user-signed-in
IN_PROC_BROWSER_TEST_F(HealthDrawnCacheTest, ClearWithItsSizeAndAConfirmation) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/signin.html")));
  content::WebContents* site = tabs()->GetActiveWebContents();
  ASSERT_EQ(FetchCachedFile(site), kCachedFileBytes);
  // In the cache once fetched again without asking the server.
  for (int attempt = 0; attempt < 50; ++attempt) {
    Wait(base::Milliseconds(100));
    ASSERT_EQ(FetchCachedFile(site), kCachedFileBytes);
    if (cached_file_requests_ == 1) {
      break;
    }
  }
  ASSERT_EQ(cached_file_requests_, 1) << "the file was not cached";
  OpenPanel();

  // "Xóa tệp lưu tạm" with the cache's size.
  const base::Value button = DrawnWhen(
      PanelPage(),
      "(e => e && [text('#clear-cache span:first-child'), e])("
      "text('#clear-cache .estimate'))");
  ASSERT_TRUE(button.is_list()) << button.DebugString();
  EXPECT_EQ(button.GetList()[0].GetString(), "Xóa tệp lưu tạm");
  const std::string& size = button.GetList()[1].GetString();
  EXPECT_TRUE(base::StartsWith(size, "khoảng ") && base::EndsWith(size, " MB"))
      << size;

  // The confirmation names what is kept, and starts on "Xóa".
  ClickWhenReady(PanelPage(), "q('#clear-cache')");
  EXPECT_EQ(DrawnText(PanelPage(), "text('#cache-confirm-text')"),
            "Xóa ảnh và tệp đã lưu tạm? Thông tin đăng nhập, lịch sử, mật "
            "khẩu và dữ liệu trang web vẫn được giữ lại.");
  EXPECT_EQ(content::EvalJs(
                PanelPage(),
                "[document.getElementById('clear-cache')"
                ".getAttribute('aria-expanded'), document.activeElement.id,"
                " document.getElementById('cache-clear').textContent]"
                ".join()"),
            "true,cache-clear,Xóa");

  // Cleared; the site's sign-in is kept.
  ClickWhenReady(PanelPage(), "q('#cache-clear')");
  EXPECT_EQ(DrawnText(PanelPage(), "text('#cache-result')"),
            "Đã xóa tệp lưu tạm");
  EXPECT_EQ(DrawnText(PanelPage(), "(e => e === 'khoảng 0 B' && e)("
                                   "text('#clear-cache .estimate'))"),
            "khoảng 0 B");
  EXPECT_EQ(content::EvalJs(site, "document.cookie"), "signed_in=yes");
  LOG(INFO) << "cache before: " << size;
}

class HealthDrawnSaversTest : public InVietnamese<HealthSaversTest> {};

// covers: resource-optimization/memory-saver-and-energy-saver-switches#switch-and-settings-agree
IN_PROC_BROWSER_TEST_F(HealthDrawnSaversTest, MemorySaverSwitch) {
  OpenPanel();
  // "Tiết kiệm bộ nhớ", off; no Energy Saver on a computer without a
  // battery.
  EXPECT_EQ(DrawnText(PanelPage(),
                      "text('#memory-saver-label') && "
                      "[text('#memory-saver-label'), "
                      "q('#memory-saver').getAttribute('aria-checked'), "
                      "String(text('#energy-saver-label'))].join(' | ')"),
            "Tiết kiệm bộ nhớ | false | null");
  PrefService* local_state = g_browser_process->local_state();
  EXPECT_EQ(local_state->GetInteger(kMemorySaverPref), 0);

  // On, then off again, as Settings has it.
  ClickWhenReady(PanelPage(), "q('#memory-saver')");
  EXPECT_EQ(DrawnText(PanelPage(),
                      "q('#memory-saver').getAttribute('aria-checked') === "
                      "'true' && 'on'"),
            "on");
  EXPECT_EQ(local_state->GetInteger(kMemorySaverPref), 2);
  ClickWhenReady(PanelPage(), "q('#memory-saver')");
  EXPECT_EQ(DrawnText(PanelPage(),
                      "q('#memory-saver').getAttribute('aria-checked') === "
                      "'false' && 'off'"),
            "off");
  EXPECT_EQ(local_state->GetInteger(kMemorySaverPref), 0);
}

class HealthDrawnEnergySaverTest : public InVietnamese<HealthEnergySaverTest> {
};

// covers: resource-optimization/memory-saver-and-energy-saver-switches#switch-and-settings-agree
IN_PROC_BROWSER_TEST_F(HealthDrawnEnergySaverTest, EnergySaverSwitch) {
  OpenPanel();
  // "Tiết kiệm pin", with a battery; a click turns it the other way.
  const std::string before = DrawnText(
      PanelPage(), "text('#energy-saver-label') === 'Tiết kiệm pin' && "
                   "q('#energy-saver').getAttribute('aria-checked')");
  ASSERT_TRUE(before == "true" || before == "false") << before;
  const std::string after = before == "true" ? "false" : "true";
  ClickWhenReady(PanelPage(), "q('#energy-saver')");
  EXPECT_EQ(DrawnText(PanelPage(),
                      "(c => c === '" + after +
                          "' && c)(q('#energy-saver').getAttribute("
                          "'aria-checked'))"),
            after);
  using performance_manager::user_tuning::prefs::BatterySaverModeState;
  EXPECT_EQ(g_browser_process->local_state()->GetInteger(
                performance_manager::user_tuning::prefs::
                    kBatterySaverModeState),
            static_cast<int>(after == "true"
                                 ? BatterySaverModeState::kEnabledBelowThreshold
                                 : BatterySaverModeState::kDisabled));
}

class HealthDrawnManagedSaverTest
    : public InVietnamese<HealthManagedSaverTest> {};

// covers: resource-optimization/memory-saver-and-energy-saver-switches#managed-by-policy
IN_PROC_BROWSER_TEST_F(HealthDrawnManagedSaverTest, ManagedSwitch) {
  OpenPanel();
  // "Do tổ chức của bạn quản lý" under the switch, which reads it, and does
  // not change.
  EXPECT_EQ(DrawnText(PanelPage(),
                      "text('#memory-saver-managed') && "
                      "[text('#memory-saver-managed'), "
                      "q('#memory-saver').getAttribute('aria-disabled'), "
                      "q('#memory-saver').getAttribute('aria-describedby'), "
                      "q('#memory-saver').getAttribute('aria-checked')]"
                      ".join(' | ')"),
            "Do tổ chức của bạn quản lý | true | memory-saver-managed | false");
  ASSERT_TRUE(content::ExecJs(
      PanelPage(), "document.getElementById('memory-saver').click();"));
  Wait(base::Seconds(1));
  EXPECT_EQ(content::EvalJs(PanelPage(),
                            "document.getElementById('memory-saver')"
                            ".getAttribute('aria-checked')"),
            "false");
  EXPECT_EQ(g_browser_process->local_state()->GetInteger(kMemorySaverPref), 0);
}

// Logs the HTTP and HTTPS requests made while it exists, by the browser or
// by any page, and fails each one, so that nothing leaves the machine. As
// the new tab page's tests log them.
class RequestLog {
 public:
  struct Entry {
    GURL url;
    std::optional<url::Origin> initiator;
  };

  RequestLog()
      : interceptor_(std::make_unique<content::URLLoaderInterceptor>(
            base::BindRepeating(&RequestLog::Intercept,
                                base::Unretained(this)))) {}

  std::vector<Entry> Entries() const {
    base::AutoLock lock(lock_);
    return entries_;
  }

 private:
  bool Intercept(content::URLLoaderInterceptor::RequestParams* params) {
    const GURL& url = params->url_request.url;
    if (!url.SchemeIsHTTPOrHTTPS()) {
      return false;
    }
    {
      base::AutoLock lock(lock_);
      entries_.push_back({url, params->url_request.request_initiator});
    }
    params->client->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_CONNECTION_REFUSED));
    return true;
  }

  mutable base::Lock lock_;
  std::vector<Entry> entries_ GUARDED_BY(lock_);
  std::unique_ptr<content::URLLoaderInterceptor> interceptor_;
};

class HealthTrafficTest : public HealthMetricsTest {
 protected:
  void SetUpOnMainThread() override {
    HealthMetricsTest::SetUpOnMainThread();
    requests_ = std::make_unique<RequestLog>();
  }
  void TearDownOnMainThread() override {
    requests_.reset();
    HealthMetricsTest::TearDownOnMainThread();
  }

  std::unique_ptr<RequestLog> requests_;
};

// covers: health-center/no-network-request-and-no-web-access#traffic-while-open
IN_PROC_BROWSER_TEST_F(HealthTrafficTest, TrafficWhileOpen) {
  // The page in front, the panel over it; no other tab loads.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL(kHealthPageURL), WindowOpenDisposition::NEW_FOREGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  content::WebContents* page =
      browser()->tab_strip_model()->GetActiveWebContents();
  OpenPanel();
  int snapshots = 0;
  base::CallbackListSubscription listener = GetMetricsHub().SubscribeForTesting(
      base::BindLambdaForTesting([&](const HealthSnapshot&) { ++snapshots; }));
  const int page_updates =
      content::EvalJs(page, "window.healthPage.updates()").ExtractInt();
  const size_t before = requests_->Entries().size();
  const base::TimeTicks opened = base::TimeTicks::Now();

  // 60 seconds, both open and updating.
  for (int period = 0; period < 6; ++period) {
    Wait(base::Seconds(10));
    ASSERT_TRUE(PanelShown()) << "the panel closed after " << period * 10
                              << " s";
  }
  const base::TimeDelta open_for = base::TimeTicks::Now() - opened;
  EXPECT_GE(open_for, base::Seconds(60));
  EXPECT_GE(snapshots, 25);
  EXPECT_GE(content::EvalJs(page, "window.healthPage.updates()").ExtractInt() -
                page_updates,
            25);

  // No request at all, from them or for them.
  std::vector<std::string> during;
  const std::vector<RequestLog::Entry> entries = requests_->Entries();
  for (size_t index = before; index < entries.size(); ++index) {
    during.push_back(entries[index].url.spec() + " from " +
                     (entries[index].initiator
                          ? entries[index].initiator->Serialize()
                          : std::string("the browser")));
  }
  EXPECT_THAT(during, testing::IsEmpty());

  // The log sees a request when one is made.
  ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("https://control.test/"),
      WindowOpenDisposition::NEW_BACKGROUND_TAB,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP);
  bool control_seen = false;
  for (const RequestLog::Entry& entry : requests_->Entries()) {
    control_seen |= entry.url.host() == "control.test";
  }
  EXPECT_TRUE(control_seen) << "the request log missed a request";
  LOG(INFO) << "open for " << open_for.InSecondsF() << " s, " << snapshots
            << " updates, " << during.size() << " requests";
}

// The budgets of design D4, measured (task 6.3). The tests are MANUAL_: the
// launcher runs them only with --run-manual, as the measuring job
// tools/windows-vm/guest/health-budgets.ps1 does, 20 times each. Each test
// prints its numbers as "health budget: {json}" lines, which the job
// collects. They check only that the numbers were taken: the budgets are
// indicative until reference machines exist, and the record compares them.
class HealthBudgetTest : public HealthMetricsTest {
 protected:
  static void Report(std::string_view measure, double value) {
    base::DictValue entry;
    entry.Set("measure", measure);
    entry.Set("value", value);
    LOG(INFO) << "health budget: " << base::WriteJson(entry).value_or("");
  }

  // The time from the button's click to the panel's window being shown,
  // which the page asks for once it has drawn its first view.
  base::TimeDelta TimeToShow() {
    base::TimeTicks shown;
    views::AnyWidgetObserver observer(views::test::AnyWidgetTestPasskey{});
    observer.set_shown_callback(
        base::BindLambdaForTesting([&](views::Widget* widget) {
          if (shown.is_null() && widget == panel()) {
            shown = base::TimeTicks::Now();
          }
        }));
    EXPECT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
    const base::TimeTicks pressed = base::TimeTicks::Now();
    Click(button());
    EXPECT_TRUE(base::test::RunUntil([&] { return !shown.is_null(); }))
        << "the Health panel did not open";
    return shown - pressed;
  }

  // Opens the panel and reports, in ms from the click: its window shown,
  // the first values sent to it, and every value sent to it.
  void OpenAndReport(std::string_view kind) {
    base::TimeTicks first_sent;
    base::TimeTicks all_sent;
    base::CallbackListSubscription listener =
        GetMetricsHub().SubscribeForTesting(
            base::BindLambdaForTesting([&](const HealthSnapshot& snapshot) {
              const base::TimeTicks now = base::TimeTicks::Now();
              if (first_sent.is_null()) {
                first_sent = now;
              }
              if (all_sent.is_null() && snapshot.computer.cpu_percent &&
                  snapshot.browser && snapshot.browser->cpu_percent &&
                  snapshot.network) {
                all_sent = now;
              }
            }));
    const base::TimeTicks pressed = base::TimeTicks::Now();
    const base::TimeDelta to_show = TimeToShow();
    ASSERT_TRUE(base::test::RunUntil([&] { return !all_sent.is_null(); }))
        << "not every value came";
    Report(base::StrCat({"open_ms_", kind}), to_show.InMillisecondsF());
    Report(base::StrCat({"first_values_ms_", kind}),
           (first_sent - pressed).InMillisecondsF());
    Report(base::StrCat({"all_values_ms_", kind}),
           (all_sent - pressed).InMillisecondsF());
  }

  void CloseAndWaitForTheMeasuringToStop() {
    ClosePanel();
    ASSERT_TRUE(base::test::RunUntil([&] { return !Sampling(); }))
        << "the measuring did not stop";
  }

  // The CPU time of every process of the browser over a period: the browser,
  // its renderers and its other child processes. A process seen at the first
  // look counts from then; one seen later started in the period and counts
  // whole. A process that ends counts until the last look that read it.
  class CpuMeter {
   public:
    void Look() {
      Add(base::Process::Current());
      for (content::RenderProcessHost::iterator it =
               content::RenderProcessHost::AllHostsIterator();
           !it.IsAtEnd(); it.Advance()) {
        Add(it.GetCurrentValue()->GetProcess());
      }
      for (content::BrowserChildProcessHostIterator it; !it.Done(); ++it) {
        Add(it.GetProcess());
      }
      first_look_ = false;
    }
    base::TimeDelta Total() const {
      base::TimeDelta total;
      for (const auto& [pid, entry] : processes_) {
        total += entry.last - entry.first;
      }
      return total;
    }

   private:
    struct Entry {
      std::unique_ptr<base::ProcessMetrics> metrics;
      base::TimeDelta first;
      base::TimeDelta last;
    };
    void Add(const base::Process& process) {
      if (!process.IsValid()) {
        return;
      }
      Entry& entry = processes_[process.Pid()];
      if (!entry.metrics) {
#if BUILDFLAG(IS_MAC)
        entry.metrics = base::ProcessMetrics::CreateProcessMetrics(
            process.Handle(), content::BrowserChildProcessHost::GetPortProvider());
#else
        entry.metrics = base::ProcessMetrics::CreateProcessMetrics(process.Handle());
#endif
        const base::TimeDelta now =
            entry.metrics->GetCumulativeCPUUsage().value_or(base::TimeDelta());
        entry.first = first_look_ ? now : base::TimeDelta();
        entry.last = now;
        return;
      }
      entry.last =
          entry.metrics->GetCumulativeCPUUsage().value_or(entry.last);
    }

    std::map<base::ProcessId, Entry> processes_;
    bool first_look_ = true;
  };

  // The browser's CPU over `period`, as a percent of one core, looking once
  // a second.
  double CpuOver(base::TimeDelta period) {
    CpuMeter meter;
    meter.Look();
    const base::TimeTicks started = base::TimeTicks::Now();
    while (base::TimeTicks::Now() - started < period) {
      Wait(base::Seconds(1));
      meter.Look();
    }
    return 100.0 * meter.Total() / (base::TimeTicks::Now() - started);
  }

  // The private memory footprint of the panel's renderer, in MB, as the
  // Task Manager shows it.
  std::optional<double> PanelRendererFootprintMb() {
    const base::ProcessId pid =
        PanelPage()->GetPrimaryMainFrame()->GetProcess()->GetProcess().Pid();
    base::test::TestFuture<memory_instrumentation::mojom::RequestOutcome,
                           std::unique_ptr<memory_instrumentation::GlobalMemoryDump>>
        future;
    memory_instrumentation::MemoryInstrumentation::GetInstance()
        ->RequestPrivateMemoryFootprint(pid, future.GetCallback());
    auto [outcome, dump] = future.Take();
    if (outcome != memory_instrumentation::mojom::RequestOutcome::kSuccess ||
        !dump) {
      return std::nullopt;
    }
    for (const memory_instrumentation::GlobalMemoryDump::ProcessDump& process :
         dump->process_dumps()) {
      if (process.pid() == pid) {
        return process.os_dump().private_footprint_kb / 1024.0;
      }
    }
    return std::nullopt;
  }
};

// The panel appearing and its values (D4: panel visible within 500 ms, the
// median of 20; first values within 2.5 s). Three openings: the first in a
// browser just started; a new page in a running browser, the budget's
// "warm" opening; and a reopening within 30 s, which reuses the kept page.
IN_PROC_BROWSER_TEST_F(HealthBudgetTest, MANUAL_OpeningAndFirstValues) {
  // Start-up work settles first.
  Wait(base::Seconds(5));
  OpenAndReport("first");
  CloseAndWaitForTheMeasuringToStop();
  controller()->DropClosedPanelPageForTesting();
  Wait(base::Seconds(2));
  OpenAndReport("new_page");
  CloseAndWaitForTheMeasuringToStop();
  Wait(base::Seconds(2));
  OpenAndReport("kept_page");
  const std::optional<double> footprint = PanelRendererFootprintMb();
  ASSERT_TRUE(footprint);
  Report("panel_renderer_mb_at_first_values", *footprint);
}

// The browser's CPU with the panel closed, open and closed again, 60 s
// each, and the panel's renderer's memory after its 60 s (D4: at most 1% of
// one core added while open; at most 50 MB). The two closed periods around
// the open one cancel a slow drift of the computer's own load.
// covers: resource-monitoring/measured-cost-within-budget#cpu-cost-while-open
IN_PROC_BROWSER_TEST_F(HealthBudgetTest, MANUAL_CpuWhileOpen) {
  // A blank tab; start-up work settles first.
  Wait(base::Seconds(10));
  const double closed_before = CpuOver(base::Seconds(60));
  OpenPanel();
  const double open = CpuOver(base::Seconds(60));
  const std::optional<double> footprint = PanelRendererFootprintMb();
  CloseAndWaitForTheMeasuringToStop();
  const double closed_after = CpuOver(base::Seconds(60));
  Report("cpu_percent_of_a_core_closed_before", closed_before);
  Report("cpu_percent_of_a_core_open", open);
  Report("cpu_percent_of_a_core_closed_after", closed_after);
  Report("cpu_percent_of_a_core_added",
         open - (closed_before + closed_after) / 2);
  ASSERT_TRUE(footprint);
  Report("panel_renderer_mb_after_60_s", *footprint);
}

// The page's trends start empty after a restart (spec resource-monitoring,
// nothing-kept-nothing-sent).
class HealthRestartTest : public HealthMetricsTest {
 protected:
  content::WebContents* OpenPage() {
    EXPECT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
        browser(), GURL(kHealthPageURL),
        WindowOpenDisposition::NEW_FOREGROUND_TAB,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
    return browser()->tab_strip_model()->GetActiveWebContents();
  }
};

// The user views the page until its CPU and memory trends hold several
// values, then closes it. Nothing the Health Center keeps appears in the
// profile folder.
IN_PROC_BROWSER_TEST_F(HealthRestartTest, PRE_ReopeningAfterARestart) {
  // Listed once the files Chromium creates as it starts are there.
  Wait(base::Seconds(3));
  const base::FilePath profile = browser()->GetProfile()->GetPath();
  const FileList before = ListFiles(profile);
  content::WebContents* page = OpenPage();
  const base::Value lengths = DrawnWhen(
      page,
      "(l => l[0] >= 3 && l[1] >= 3 && l)(window.healthPage.trendLengths())");
  ASSERT_TRUE(lengths.is_list()) << lengths.DebugString();
  TabStripModel* strip = browser()->tab_strip_model();
  strip->CloseWebContentsAt(strip->GetIndexOfWebContents(page),
                            TabCloseTypes::CLOSE_USER_GESTURE);
  ASSERT_TRUE(base::test::RunUntil([] { return !Sampling(); }));
  Wait(MetricsHub::kInterval);

  std::vector<std::string> added;
  for (const auto& [path, info] : ListFiles(profile)) {
    if (!before.contains(path)) {
      base::FilePath relative;
      profile.AppendRelativePath(path, &relative);
      added.push_back(relative.AsUTF8Unsafe());
    }
  }
  for (const std::string& name : added) {
    EXPECT_EQ(base::ToLowerASCII(name).find("health"), std::string::npos)
        << name;
  }
  LOG(INFO) << "trends " << lengths.DebugString() << "; new in the profile "
            << "folder: " << base::JoinString(added, ", ");
}

// covers: resource-monitoring/nothing-kept-nothing-sent#reopening-after-a-restart
IN_PROC_BROWSER_TEST_F(HealthRestartTest, ReopeningAfterARestart) {
  content::WebContents* page = OpenPage();
  // At the first update drawn, each trend holds at most one value per
  // update: none from before the restart.
  const base::Value first = DrawnWhen(
      page,
      "window.healthPage.updates() >= 1 && "
      "{updates: window.healthPage.updates(), "
      "lengths: window.healthPage.trendLengths()}");
  ASSERT_TRUE(first.is_dict()) << first.DebugString();
  const int updates = first.GetDict().FindInt("updates").value_or(0);
  ASSERT_GE(updates, 1) << first.DebugString();
  const base::ListValue* lengths = first.GetDict().FindList("lengths");
  ASSERT_TRUE(lengths) << first.DebugString();
  for (const base::Value& length : *lengths) {
    EXPECT_LE(length.GetInt(), updates) << first.DebugString();
  }
  EXPECT_LE(updates, 2) << first.DebugString();
}

// Web pages cannot open, embed or script the panel or the page (spec
// health-center, no-network-request-and-no-web-access).
// covers: health-center/no-network-request-and-no-web-access
IN_PROC_BROWSER_TEST_F(HealthRowsTest, AWebPageCannotReachThem) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/quiet.html?Web")));
  content::WebContents* web =
      browser()->tab_strip_model()->GetActiveWebContents();
  for (const char* url : {kHealthPageURL, kHealthPanelURL}) {
    // Read: refused.
    EXPECT_EQ(content::EvalJs(
                  web, content::JsReplace(
                           "fetch($1).then(() => 'read', () => 'refused')",
                           std::string(url) + "health.css")),
              "refused")
        << url;
    // Embedded, and opened in a window.
    EXPECT_TRUE(content::ExecJs(
        web, content::JsReplace(
                 "document.body.append(Object.assign("
                 "document.createElement('iframe'), {src: $1}));"
                 "window.open($1); null;",
                 url)));
  }
  // Opened in place of the page.
  EXPECT_TRUE(content::ExecJs(
      web, content::JsReplace("location.href = $1;", kHealthPageURL)));
  Wait(base::Seconds(2));

  // No frame anywhere shows either, and the web page cannot send them a
  // message.
  for (BrowserWindowInterface* window : GetAllBrowserWindowInterfaces()) {
    TabStripModel* strip = window->GetTabStripModel();
    for (int index = 0; index < strip->count(); ++index) {
      for (content::RenderFrameHost* frame :
           content::CollectAllRenderFrameHosts(
               strip->GetWebContentsAt(index))) {
        const std::string host(frame->GetLastCommittedURL().host());
        EXPECT_NE(host, kHealthPageHost) << frame->GetLastCommittedURL();
        EXPECT_NE(host, GURL(kHealthPanelURL).host())
            << frame->GetLastCommittedURL();
      }
    }
  }
  EXPECT_EQ(web->GetLastCommittedURL().path(), "/quiet.html");
  EXPECT_EQ(content::EvalJs(web, "typeof (window.chrome && chrome.send)"),
            "undefined");
}

// --- Accessibility (task 4.2, design D5) ------------------------------------
// The panel and the page as a keyboard and a screen reader use them, through
// Chromium's accessibility tree: the order the Tab key follows, what each
// stop is announced as, the polite live region, the colours in light and
// dark mode, and twice the text size.

// A key as the keyboard sends it to `page`: down, its character for Enter
// and Space, and up. It goes to the page's own widget, as content's
// SimulateKeyPress does not reach the panel's page (ClosingWithTheKeyboard).
void PressKey(content::WebContents* page,
              ui::DomKey key,
              ui::DomCode code,
              ui::KeyboardCode key_code) {
  using Type = blink::WebInputEvent::Type;
  content::RenderWidgetHost* widget =
      page->GetRenderWidgetHostView()->GetRenderWidgetHost();
  const bool has_character =
      key_code == ui::VKEY_RETURN || key_code == ui::VKEY_SPACE;
  for (const Type type : {Type::kRawKeyDown, Type::kChar, Type::kKeyUp}) {
    if (type == Type::kChar && !has_character) {
      continue;
    }
    input::NativeWebKeyboardEvent event(type, blink::WebInputEvent::kNoModifiers,
                                        base::TimeTicks::Now());
    event.dom_key = key;
    event.dom_code = static_cast<int>(code);
    event.native_key_code = ui::KeycodeConverter::DomCodeToNativeKeycode(code);
    event.windows_key_code = key_code;
    if (type != Type::kKeyUp) {
      event.text[0] = key.IsCharacter() ? key.ToCharacter() : key_code;
      event.unmodified_text[0] = event.text[0];
    }
    widget->ForwardKeyboardEvent(event);
  }
}

void PressTab(content::WebContents* page) {
  PressKey(page, ui::DomKey::TAB, ui::DomCode::TAB, ui::VKEY_TAB);
}

bool IsControl(ax::mojom::Role role) {
  switch (role) {
    case ax::mojom::Role::kButton:
    case ax::mojom::Role::kCheckBox:
    case ax::mojom::Role::kLink:
    case ax::mojom::Role::kSwitch:
    case ax::mojom::Role::kToggleButton:
      return true;
    default:
      return false;
  }
}

// A node as a screen reader announces it: its role, its name, then its
// states, its description and, for a live region, how it speaks.
std::string AnnouncedAs(const ui::AXNodeData& data) {
  std::string line = ui::ToString(data.role);
  const std::string& name =
      data.GetStringAttribute(ax::mojom::StringAttribute::kName);
  if (!name.empty()) {
    line += " \"" + name + "\"";
  }
  if (data.role == ax::mojom::Role::kHeading &&
      data.HasIntAttribute(ax::mojom::IntAttribute::kHierarchicalLevel)) {
    line += " level " + base::NumberToString(data.GetIntAttribute(
                            ax::mojom::IntAttribute::kHierarchicalLevel));
  }
  switch (data.GetCheckedState()) {
    case ax::mojom::CheckedState::kTrue:
      line += data.role == ax::mojom::Role::kToggleButton ? " pressed"
                                                          : " checked";
      break;
    case ax::mojom::CheckedState::kFalse:
      line += data.role == ax::mojom::Role::kToggleButton ? " not-pressed"
                                                          : " not-checked";
      break;
    case ax::mojom::CheckedState::kMixed:
      line += " mixed";
      break;
    default:
      break;
  }
  if (data.HasState(ax::mojom::State::kExpanded)) {
    line += " expanded";
  }
  if (data.HasState(ax::mojom::State::kCollapsed)) {
    line += " collapsed";
  }
  if (data.GetRestriction() == ax::mojom::Restriction::kDisabled) {
    line += " unavailable";
  }
  const std::string& description =
      data.GetStringAttribute(ax::mojom::StringAttribute::kDescription);
  if (!description.empty()) {
    line += " (" + description + ")";
  }
  // Which live region: the status's, or an action's result.
  const std::string& id =
      data.GetStringAttribute(ax::mojom::StringAttribute::kHtmlId);
  if (data.role == ax::mojom::Role::kStatus && !id.empty()) {
    line += " #" + id;
  }
  const std::string& live =
      data.GetStringAttribute(ax::mojom::StringAttribute::kLiveStatus);
  if (!live.empty() && live != "off") {
    line += " live:" + live;
  }
  return line;
}

// What a screen reader is given of `page`: its accessibility tree, one line a
// node, indented. Left out: the nodes that only group others, their children
// taking their place, and the text a control or a heading reads as its name.
// `problems` receives each control without a name, and each picture a
// screen reader would meet.
class ScreenReaderView {
 public:
  explicit ScreenReaderView(content::WebContents* page) {
    const ui::AXTree tree(content::GetAccessibilityTreeSnapshot(page));
    Visit(tree.root(), 0, false);
  }

  const std::string& text() const { return text_; }
  const std::vector<std::string>& problems() const { return problems_; }
  // The lines that start with `prefix`, without their indent.
  std::vector<std::string> Lines(std::string_view prefix) const {
    std::vector<std::string> lines;
    for (const std::string& line : base::SplitString(
             text_, "\n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      if (base::StartsWith(line, prefix)) {
        lines.push_back(line);
      }
    }
    return lines;
  }

 private:
  void Visit(const ui::AXNode* node, int depth, bool named_by_parent) {
    if (!node) {
      return;
    }
    const ui::AXNodeData& data = node->data();
    const ax::mojom::Role role = data.role;
    if (role == ax::mojom::Role::kInlineTextBox) {
      return;
    }
    const std::string& name =
        data.GetStringAttribute(ax::mojom::StringAttribute::kName);
    bool shown = !data.IsIgnored();
    if (shown && (role == ax::mojom::Role::kGenericContainer ||
                  role == ax::mojom::Role::kNone ||
                  ((role == ax::mojom::Role::kParagraph ||
                    role == ax::mojom::Role::kGroup ||
                    role == ax::mojom::Role::kSection ||
                    role == ax::mojom::Role::kSectionWithoutName ||
                    role == ax::mojom::Role::kListItem) &&
                   name.empty()))) {
      shown = false;
    }
    if (role == ax::mojom::Role::kStaticText && named_by_parent) {
      shown = false;
    }
    if (shown) {
      text_ += std::string(2 * depth, ' ') +
               (role == ax::mojom::Role::kStaticText
                    ? "\"" + name + "\""
                    : AnnouncedAs(data)) +
               "\n";
      if (IsControl(role) && name.empty()) {
        problems_.push_back("a control without a name: " + AnnouncedAs(data));
      }
      if ((role == ax::mojom::Role::kImage ||
           role == ax::mojom::Role::kSvgRoot ||
           role == ax::mojom::Role::kGraphicsDocument ||
           role == ax::mojom::Role::kCanvas) &&
          name.empty()) {
        problems_.push_back("a picture without words: " + AnnouncedAs(data));
      }
    }
    const bool names_children =
        named_by_parent ||
        (shown && (IsControl(role) || role == ax::mojom::Role::kHeading ||
                   role == ax::mojom::Role::kColumnHeader ||
                   role == ax::mojom::Role::kRowHeader ||
                   role == ax::mojom::Role::kCell ||
                   role == ax::mojom::Role::kListItem) &&
         !name.empty());
    for (const ui::AXNode* child : node->children()) {
      Visit(child, shown ? depth + 1 : depth, names_children);
    }
  }

  std::string text_;
  std::vector<std::string> problems_;
};

// `page`'s ScreenReaderView once the accessibility tree has the page's last
// changes: a snapshot can come before the renderer has sent its pending
// updates, with a label just drawn still missing. Up to 5 tries, one at
// each change of the tree.
ScreenReaderView SettledView(content::WebContents* page) {
  for (int attempt = 1;; ++attempt) {
    ScreenReaderView view(page);
    if (view.problems().empty() || attempt == 5) {
      return view;
    }
    content::WaitForAccessibilityTreeToChange(page, base::Seconds(1));
  }
}

// The panel's state for the keyboard test, after a Tab press: the element
// the focus moved to, whether it follows the previous one in the document
// and on the screen (below it, or on its line to its right), whether the
// focus ring shows, and whether the element is in view. {moved: false} when the focus stays, for 3 s;
// {outside: true} when it leaves the page.
constexpr char kNextStop[] = R"js(new Promise(resolve => {
  const end = performance.now() + 3000;
  const clean = s => s.replace(/\s+/g, ' ').trim();
  const check = () => {
    const e = document.activeElement;
    const previous = window.lastStop;
    if (e === previous && performance.now() < end) {
      setTimeout(check, 50);
      return;
    }
    window.lastStop = e;
    if (e === previous) {
      resolve(JSON.stringify({moved: false}));
      return;
    }
    if (!e || e === document.body) {
      resolve(JSON.stringify({moved: true, outside: true}));
      return;
    }
    const seen = window.stops.has(e);
    window.stops.add(e);
    let after = true;
    let readingOrder = true;
    if (previous && previous !== document.body && previous.isConnected) {
      after = !!(previous.compareDocumentPosition(e) &
                 Node.DOCUMENT_POSITION_FOLLOWING);
      const a = previous.getBoundingClientRect();
      const b = e.getBoundingClientRect();
      readingOrder = b.top >= a.bottom - 2 ||
                     (b.top < a.bottom && b.left >= a.right - 2);
    }
    const style = getComputedStyle(e);
    resolve(JSON.stringify({
      moved: true,
      seen,
      after,
      readingOrder,
      ring: e.matches(':focus-visible') && style.outlineStyle !== 'none' &&
            parseFloat(style.outlineWidth) >= 2,
      inView: (r => r.top >= -1 && r.left >= -1 &&
                    r.bottom <= innerHeight + 1 &&
                    r.right <= innerWidth + 1)(e.getBoundingClientRect()),
      element: e.id || clean(e.getAttribute('aria-label') || e.textContent),
    }));
  };
  check();
}))js";

// The elements the keyboard can reach that no Tab press reached.
constexpr char kNotReached[] = R"js(
  [...document.querySelectorAll('button, a[href], input, [tabindex]')]
      .filter(e => e.getClientRects().length &&
                   !e.closest('[hidden], .visually-hidden') &&
                   !e.disabled && e.tabIndex >= 0 && !window.stops.has(e))
      .map(e => e.id || e.textContent.replace(/\s+/g, ' ').trim()))js";

// The contrast of each text against what is behind it, by WCAG 2.2's
// formula: at least 4.5:1, or 3:1 for large text; and 3:1 for the focus ring
// and each switch against what is around them. A disabled button and a
// switch a policy sets are inactive, which WCAG leaves out. Colours are read
// back from a canvas, so that any CSS colour syntax counts.
constexpr char kContrast[] = R"js((async () => {
  // The colours at rest. The panel's page is kept for 30 s after it
  // closes, so a switch to dark mode reaches it as a change and the buttons'
  // colour transitions run when it shows again (seen on Windows).
  await Promise.all(document.getAnimations()
      .filter(a => a instanceof CSSTransition)
      .map(a => a.finished.catch(() => {})));
  const canvas = new OffscreenCanvas(1, 1);
  const context = canvas.getContext('2d', {willReadFrequently: true});
  const rgba = colour => {
    context.clearRect(0, 0, 1, 1);
    context.fillStyle = 'rgba(0, 0, 0, 0)';
    context.fillStyle = colour;
    context.fillRect(0, 0, 1, 1);
    const [r, g, b, a] = context.getImageData(0, 0, 1, 1).data;
    return [r, g, b, a / 255];
  };
  const over = (top, bottom) => {
    const a = top[3] + bottom[3] * (1 - top[3]);
    if (!a) {
      return [0, 0, 0, 0];
    }
    return [0, 1, 2].map(i => (top[i] * top[3] +
                               bottom[i] * bottom[3] * (1 - top[3])) / a)
        .concat(a);
  };
  const probe = document.createElement('div');
  probe.style.background = 'Canvas';
  document.body.append(probe);
  const canvasColour = rgba(getComputedStyle(probe).backgroundColor);
  probe.remove();
  const behind = element => {
    let colour = [0, 0, 0, 0];
    for (let e = element; e && colour[3] < 0.999; e = e.parentElement) {
      colour = over(colour, rgba(getComputedStyle(e).backgroundColor));
    }
    return over(colour, canvasColour);
  };
  const opacity = element => {
    let value = 1;
    for (let e = element; e; e = e.parentElement) {
      value *= Number(getComputedStyle(e).opacity);
    }
    return value;
  };
  const luminance = c => {
    const [r, g, b] = c.slice(0, 3).map(v => {
      v /= 255;
      return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
    });
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
  };
  const ratio = (a, b) => {
    const [l1, l2] = [luminance(a), luminance(b)].sort((x, y) => y - x);
    return (l1 + 0.05) / (l2 + 0.05);
  };
  const clean = s => s.replace(/\s+/g, ' ').trim();
  const shown = e => e.getClientRects().length &&
      !e.closest('[hidden], .visually-hidden') &&
      getComputedStyle(e).visibility !== 'hidden';
  const inactive = e => e.closest('button:disabled, [aria-disabled="true"]');
  const failures = [];
  let lowest = null;
  let checked = 0;
  const note = (what, value, needed) => {
    checked++;
    const entry = {what, ratio: Math.round(value * 100) / 100, needed};
    if (!lowest || value < lowest.ratio) {
      lowest = entry;
    }
    if (value < needed) {
      failures.push(entry);
    }
  };
  for (const e of document.body.querySelectorAll('*')) {
    const own = [...e.childNodes].filter(
        n => n.nodeType === Node.TEXT_NODE && n.textContent.trim());
    if (!own.length || !shown(e) || inactive(e)) {
      continue;
    }
    const style = getComputedStyle(e);
    const size = parseFloat(style.fontSize);
    const large = size >= 24 || (size >= 18.66 && Number(style.fontWeight) >= 700);
    // A glyph hidden from screen readers is a picture: 3:1.
    const picture = !!e.closest('[aria-hidden="true"]');
    const background = behind(e);
    const text = rgba(style.color);
    text[3] *= opacity(e);
    note(clean(own.map(n => n.textContent).join(' ')).slice(0, 48),
         ratio(over(text, background), background),
         large || picture ? 3 : 4.5);
  }
  const ring = rgba(getComputedStyle(document.body).getPropertyValue('--vs-ring'));
  for (const e of document.querySelectorAll('button, a[href]')) {
    if (!shown(e) || e.disabled) {
      continue;
    }
    const around = behind(e.parentElement);
    note('focus ring of ' + (e.id || clean(e.textContent).slice(0, 32)),
         ratio(over(ring, around), around), 3);
    if (e.matches('.switch') && !inactive(e)) {
      const style = getComputedStyle(e);
      const border = over(rgba(style.borderTopColor), around);
      const fill = over(rgba(style.backgroundColor), around);
      note('switch ' + e.id + ' ' + e.getAttribute('aria-checked'),
           Math.max(ratio(border, around), ratio(fill, around)), 3);
    }
  }
  return JSON.stringify({
    dark: matchMedia('(prefers-color-scheme: dark)').matches,
    checked,
    lowest,
    failures,
  });
})())js";

// The layout at a large text size: the body's text size, whether the page
// is wider than its window, the elements that cut their text, and the
// controls out of the window's width outside a scrolling area. A tab's or an
// extension's name may end in "…": its whole name is its tooltip and what a
// screen reader reads.
constexpr char kLayout[] = R"js((() => {
  const clean = s => s.replace(/\s+/g, ' ').trim();
  const shown = e => e.getClientRects().length &&
      !e.closest('[hidden], .visually-hidden');
  const label = e => e.id || e.className ||
      clean(e.getAttribute('aria-label') || e.textContent).slice(0, 40);
  const scrolls = e => {
    for (let p = e.parentElement; p; p = p.parentElement) {
      if (['auto', 'scroll'].includes(getComputedStyle(p).overflowX)) {
        return true;
      }
    }
    return false;
  };
  const cut = [];
  const outside = [];
  for (const e of document.body.querySelectorAll('*')) {
    if (!shown(e) || e.matches('.row-name')) {
      continue;
    }
    const style = getComputedStyle(e);
    if (['hidden', 'clip'].includes(style.overflowX) &&
        e.scrollWidth > e.clientWidth + 1) {
      cut.push(label(e));
    }
    if (['hidden', 'clip'].includes(style.overflowY) &&
        e.scrollHeight > e.clientHeight + 1) {
      cut.push(label(e) + ' (height)');
    }
  }
  const width = document.documentElement.clientWidth;
  for (const e of document.querySelectorAll('button, a[href]')) {
    if (!shown(e) || scrolls(e)) {
      continue;
    }
    const r = e.getBoundingClientRect();
    if (r.left < -1 || r.right > width + 1) {
      outside.push(label(e));
    }
  }
  return JSON.stringify({
    body: getComputedStyle(document.body).fontSize,
    wider: document.documentElement.scrollWidth > width + 1,
    width,
    cut,
    outside,
  });
})())js";

class HealthAccessibilityTest : public InVietnamese<HealthDuplicatesTest> {
 protected:
  void SetUpOnMainThread() override {
    InVietnamese<HealthDuplicatesTest>::SetUpOnMainThread();
    // All a screen reader asks the browser for.
    accessibility_.emplace(ui::kAXModeComplete);
  }
  void TearDownOnMainThread() override {
    accessibility_.reset();
    InVietnamese<HealthDuplicatesTest>::TearDownOnMainThread();
  }

  // The tab in front, a copy of it behind, and a heavy tab: each action of
  // the panel can be used.
  void OpenTabsForEveryAction() {
    ASSERT_TRUE(ui_test_utils::NavigateToURL(
        browser(), embedded_test_server()->GetURL("/quiet.html?Same")));
    AddTab(browser(), "/quiet.html?Same",
           WindowOpenDisposition::NEW_BACKGROUND_TAB);
    AddTab(browser(), "/heavy.html", WindowOpenDisposition::NEW_BACKGROUND_TAB);
  }

  // Until the panel, or the page, offers each of them, in words.
  void WaitForEveryAction(content::WebContents* page) {
    EXPECT_EQ(DrawnText(page,
                        "(r => r && r.querySelector('button') && "
                        "!q('#sleep-inactive').disabled && "
                        "text('#sleep-inactive span:first-child') && "
                        "!q('#close-duplicates').disabled && "
                        "text('#close-duplicates') && "
                        "shown(q('#memory-saver')) && "
                        "text('#clear-cache .estimate') && 'ready')("
                        "row('Heavy'))"),
              "ready");
  }

  // As ClosingWithTheKeyboard: the toolbar, then Enter on the Health
  // button.
  void OpenPanelWithTheKeyboard() {
    ASSERT_TRUE(base::test::RunUntil([&] { return ButtonSettled(); }));
    PinnedActionToolbarButton* health = button();
    ASSERT_TRUE(browser_view()->toolbar()->SetPaneFocus(health));
    ASSERT_TRUE(base::test::RunUntil([&] { return health->HasFocus(); }));
    health->OnKeyPressed(ui::KeyEvent(ui::EventType::kKeyPressed,
                                      ui::VKEY_RETURN, ui::EF_NONE));
    ASSERT_TRUE(
        base::test::RunUntil([&] { return PanelShown() && PanelHasFocus(); }))
        << "the Health panel did not open from the keyboard";
  }

  struct Stop {
    std::string element;
    std::string announced;
    bool after = true;
    bool reading_order = true;
    bool ring = true;
    bool in_view = true;
  };

  // Presses Tab in `page` until the focus comes back to an element it was
  // on, stays, or leaves the page; each stop with what the screen reader
  // announces there.
  std::vector<Stop> TabThrough(content::WebContents* page) {
    std::vector<Stop> stops;
    EXPECT_TRUE(content::ExecJs(
        page, "window.lastStop = document.activeElement; "
              "window.stops = new Set();"));
    int focus_id = content::GetFocusedAccessibilityNodeInfo(page).id;
    for (int press = 0; press < 40; ++press) {
      PressTab(page);
      const std::string json = content::EvalJs(page, kNextStop).ExtractString();
      const std::optional<base::DictValue> stop =
          base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
      if (!stop) {
        ADD_FAILURE() << json;
        break;
      }
      if (!stop->FindBool("moved").value_or(false) ||
          stop->FindBool("outside").value_or(false) ||
          stop->FindBool("seen").value_or(false)) {
        break;
      }
      // The screen reader's focus follows the keyboard's.
      ui::AXNodeData focused;
      EXPECT_TRUE(base::test::RunUntil([&] {
        focused = content::GetFocusedAccessibilityNodeInfo(page);
        return focused.id != focus_id &&
               focused.role != ax::mojom::Role::kRootWebArea;
      })) << "the screen reader's focus did not follow, at "
          << *stop->FindString("element");
      focus_id = focused.id;
      stops.push_back({*stop->FindString("element"), AnnouncedAs(focused),
                       stop->FindBool("after").value_or(false),
                       stop->FindBool("readingOrder").value_or(false),
                       stop->FindBool("ring").value_or(false),
                       stop->FindBool("inView").value_or(false)});
    }
    return stops;
  }

  static void ExpectInOrderAndNamed(const std::vector<Stop>& stops) {
    for (const Stop& stop : stops) {
      EXPECT_TRUE(stop.after) << stop.element << " comes before the last stop";
      EXPECT_TRUE(stop.reading_order)
          << stop.element << " is above or left of the last stop";
      EXPECT_TRUE(stop.ring) << "no focus ring on " << stop.element;
      EXPECT_TRUE(stop.in_view) << stop.element << " is out of view";
      EXPECT_NE(stop.announced.find('"'), std::string::npos)
          << stop.element << " is announced without a name: "
          << stop.announced;
    }
  }

  static std::string Joined(const std::vector<Stop>& stops) {
    std::string text;
    for (const Stop& stop : stops) {
      text += "\n  " + stop.announced;
    }
    return text;
  }

  base::DictValue Measure(content::WebContents* page, const char* script) {
    const std::string json = content::EvalJs(page, script).ExtractString();
    std::optional<base::DictValue> value =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    if (!value) {
      ADD_FAILURE() << json;
      return base::DictValue();
    }
    return std::move(*value);
  }

  content::WebContents* OpenPage() {
    EXPECT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
        browser(), GURL(kHealthPageURL),
        WindowOpenDisposition::NEW_FOREGROUND_TAB,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
    content::WebContents* page = tabs()->GetActiveWebContents();
    WaitForEveryAction(page);
    return page;
  }

  ui::MockOsSettingsProvider os_settings_;

 private:
  std::optional<content::ScopedAccessibilityModeOverride> accessibility_;
};

// covers: health-center/language-and-accessibility#keyboard-only
IN_PROC_BROWSER_TEST_F(HealthAccessibilityTest, KeyboardOnly) {
  OpenTabsForEveryAction();
  const int heavy = tabs()->count() - 1;
  OpenPanelWithTheKeyboard();
  content::WebContents* panel = PanelPage();
  WaitForEveryAction(panel);

  // Tab after Tab: each action in reading order, with the ring, announced
  // with its name and what it does.
  const std::vector<Stop> stops = TabThrough(panel);
  ExpectInOrderAndNamed(stops);
  EXPECT_EQ(content::EvalJs(panel, kNotReached), base::ListValue())
      << "not reached by Tab";
  const std::string announced = Joined(stops);
  for (const char* expected :
       {"button \"Đóng\"", "toggleButton \"Bộ nhớ\" pressed",
        "toggleButton \"CPU\" not-pressed", "button \"Cho ngủ Heavy\"",
        "button \"Cho 2 tab không dùng ngủ", "button \"Đóng 1 tab trùng\"",
        "button \"Xóa tệp lưu tạm", "switch \"Tiết kiệm bộ nhớ\" not-checked",
        "button \"Xem chi tiết\""}) {
    EXPECT_NE(announced.find(expected), std::string::npos)
        << expected << " in" << announced;
  }
  EXPECT_NE(announced.find("collapsed"), std::string::npos)
      << "the cache button does not say it opens a confirmation"
      << announced;
  LOG(INFO) << "the panel, Tab after Tab:" << announced;

  // Used from the keyboard: Enter puts the heavy tab to sleep, Space turns
  // Memory Saver on.
  ASSERT_TRUE(content::ExecJs(
      panel, "[...document.querySelectorAll('li.row')].find(r => "
             "r.firstElementChild.textContent === 'Heavy')"
             ".querySelector('button').focus()"));
  PressKey(panel, ui::DomKey::ENTER, ui::DomCode::ENTER, ui::VKEY_RETURN);
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return tabs()->GetWebContentsAt(heavy)->WasDiscarded(); }))
      << "Enter did not put the tab to sleep";
  ASSERT_TRUE(
      content::ExecJs(panel, "document.getElementById('memory-saver').focus()"));
  PressKey(panel, ui::DomKey::FromCharacter(' '), ui::DomCode::SPACE,
           ui::VKEY_SPACE);
  EXPECT_EQ(DrawnText(panel,
                      "q('#memory-saver').getAttribute('aria-checked') === "
                      "'true' && 'on'"),
            "on");
  EXPECT_TRUE(base::test::RunUntil([&] {
    return content::GetFocusedAccessibilityNodeInfo(panel).GetCheckedState() ==
           ax::mojom::CheckedState::kTrue;
  })) << "the screen reader is not told that the switch is on";

  // The page, from the panel's last stop, with Enter: its controls in
  // reading order too.
  ASSERT_TRUE(
      content::ExecJs(panel, "document.getElementById('details').focus()"));
  const int count = tabs()->count();
  PressKey(panel, ui::DomKey::ENTER, ui::DomCode::ENTER, ui::VKEY_RETURN);
  ASSERT_TRUE(
      base::test::RunUntil([&] { return tabs()->count() == count + 1; }));
  content::WebContents* page = tabs()->GetActiveWebContents();
  ASSERT_TRUE(content::WaitForLoadStop(page));
  EXPECT_EQ(DrawnText(page, "(r => r && text('#close-duplicates') && "
                            "within(r, 'td:nth-child(6)'))(row('Same'))"),
            "Cho ngủ");
  const std::vector<Stop> page_stops = TabThrough(page);
  ExpectInOrderAndNamed(page_stops);
  EXPECT_EQ(content::EvalJs(page, kNotReached), base::ListValue())
      << "not reached by Tab on the page";
  LOG(INFO) << "the page, Tab after Tab:" << Joined(page_stops);
}

// The trees a screen reader is given: every control named, no picture
// without words (the trend lines are hidden; their values are in text), and
// the status's polite live region.
// covers: health-center/language-and-accessibility
IN_PROC_BROWSER_TEST_F(HealthAccessibilityTest, WhatAScreenReaderIsGiven) {
  OpenTabsForEveryAction();
  OpenPanel();
  WaitForEveryAction(PanelPage());
  // The cards' values, drawn.
  EXPECT_TRUE(DrawnWhen(PanelPage(),
                        "[...document.querySelectorAll('#values .card')]"
                        ".filter(shown).every(c => !c.textContent"
                        ".includes('—'))")
                  .is_bool());
  const ScreenReaderView panel = SettledView(PanelPage());
  EXPECT_THAT(panel.problems(), testing::IsEmpty()) << panel.text();
  EXPECT_EQ(panel.Lines("status #live live:polite").size(), 1u)
      << panel.text();
  EXPECT_EQ(panel.Lines("heading").size(), 2u) << panel.text();
  LOG(INFO) << "the panel's tree:\n" << panel.text();

  content::WebContents* page = OpenPage();
  EXPECT_TRUE(DrawnWhen(page,
                        "document.querySelectorAll('svg.trend').length > 0 && "
                        "true")
                  .is_bool());
  const ScreenReaderView page_view = SettledView(page);
  EXPECT_THAT(page_view.problems(), testing::IsEmpty()) << page_view.text();
  EXPECT_EQ(page_view.Lines("status #live live:polite").size(), 1u)
      << page_view.text();
  EXPECT_FALSE(page_view.Lines("columnHeader").empty()) << page_view.text();
  LOG(INFO) << "the page's tree:\n" << page_view.text();
}

// Every text at 4.5:1 or more against what is behind it (3:1 when large),
// and the focus ring and the switches at 3:1, in light and in dark mode.
// covers: health-center/language-and-accessibility
IN_PROC_BROWSER_TEST_F(HealthAccessibilityTest, ColoursInLightAndDarkMode) {
  OpenTabsForEveryAction();
  for (const bool dark : {false, true}) {
    SCOPED_TRACE(dark ? "dark" : "light");
    os_settings_.SetPreferredColorScheme(
        dark ? ui::NativeTheme::PreferredColorScheme::kDark
             : ui::NativeTheme::PreferredColorScheme::kLight);
    OpenPanel();
    WaitForEveryAction(PanelPage());
    const base::DictValue panel = Measure(PanelPage(), kContrast);
    EXPECT_EQ(panel.FindBool("dark"), dark);
    EXPECT_GT(panel.FindInt("checked").value_or(0), 20) << panel.DebugString();
    EXPECT_TRUE(panel.FindList("failures")->empty()) << panel.DebugString();
    LOG(INFO) << (dark ? "dark" : "light") << " panel: "
              << panel.FindInt("checked").value_or(0) << " checked, lowest "
              << panel.Find("lowest")->DebugString();
    ClosePanel();

    content::WebContents* page = OpenPage();
    const base::DictValue page_colours = Measure(page, kContrast);
    EXPECT_EQ(page_colours.FindBool("dark"), dark);
    EXPECT_TRUE(page_colours.FindList("failures")->empty())
        << page_colours.DebugString();
    LOG(INFO) << (dark ? "dark" : "light") << " page: "
              << page_colours.FindInt("checked").value_or(0)
              << " checked, lowest "
              << page_colours.Find("lowest")->DebugString();
    tabs()->CloseWebContentsAt(tabs()->active_index(),
                               TabCloseTypes::CLOSE_USER_GESTURE);
  }
}

// The page zoomed to 200%, as Chromium grows its chrome:// pages: their
// text does not follow Settings' font size, which Chromium keeps at its
// default for them. The text doubles, nothing is cut or out of reach, and
// Tab still reaches each control in reading order.
// covers: health-center/language-and-accessibility
IN_PROC_BROWSER_TEST_F(HealthAccessibilityTest, PageAtTwoHundredPercent) {
  OpenTabsForEveryAction();
  content::WebContents* page = OpenPage();
  const double normal = content::EvalJs(page, "window.innerWidth").ExtractDouble();
  content::HostZoomMap::SetZoomLevel(page, blink::ZoomFactorToZoomLevel(2.0));
  // Half as many CSS pixels across the 1280 dip window.
  EXPECT_TRUE(
      DrawnWhen(page, "window.innerWidth <= " +
                          base::NumberToString(normal / 2 + 1) + " && true")
          .is_bool());
  const base::DictValue zoomed = Measure(page, kLayout);
  EXPECT_EQ(zoomed.FindBool("wider"), false) << zoomed.DebugString();
  EXPECT_TRUE(zoomed.FindList("cut")->empty()) << zoomed.DebugString();
  EXPECT_TRUE(zoomed.FindList("outside")->empty()) << zoomed.DebugString();
  const std::vector<Stop> stops = TabThrough(page);
  ExpectInOrderAndNamed(stops);
  EXPECT_EQ(content::EvalJs(page, kNotReached), base::ListValue());
  LOG(INFO) << "page at 200%: " << zoomed.DebugString() << stops.size()
            << " stops";
}

// The panel, as Chromium draws its toolbar bubbles, does not zoom: it grows
// with the system's display scale, here 200% on a 2560 x 1720 screen, 1280 x
// 860 dip. The bubble stays on the screen, nothing is cut, and Tab reaches
// each action in reading order, in view.
class HealthDisplayScaleTest : public HealthAccessibilityTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    HealthAccessibilityTest::SetUpCommandLine(command_line);
#if BUILDFLAG(IS_OZONE)
    // The headless screen, 1280 x 860 dip.
    command_line->AppendSwitchASCII("screen-info",
                                    "{2560x1720 devicePixelRatio=2}");
#else
    // The real screen at twice its scale.
    command_line->AppendSwitchASCII("force-device-scale-factor", "2");
#endif
  }
};

// covers: health-center/language-and-accessibility
IN_PROC_BROWSER_TEST_F(HealthDisplayScaleTest, PanelAtTwiceTheDisplayScale) {
  OpenTabsForEveryAction();
  OpenPanel();
  WaitForEveryAction(PanelPage());
  EXPECT_EQ(content::EvalJs(PanelPage(), "window.devicePixelRatio === 2"),
            true);
  const gfx::Rect bubble = panel()->GetWindowBoundsInScreen();
  const gfx::Rect screen = display::Screen::Get()
                               ->GetDisplayNearestView(
                                   panel()->GetNativeView())
                               .work_area();
  EXPECT_TRUE(screen.Contains(bubble))
      << bubble.ToString() << " is not inside " << screen.ToString();
  // The header and the footer in view; the middle scrolls.
  EXPECT_EQ(content::EvalJs(PanelPage(), R"js(
      [q => document.querySelector(q)].map(q =>
          [q('header'), q('footer')].every(e => {
            const r = e.getBoundingClientRect();
            return r.top >= 0 && r.bottom <= innerHeight;
          }) && q('main').scrollHeight > q('main').clientHeight)[0])js"),
            true);
  const base::DictValue layout = Measure(PanelPage(), kLayout);
  EXPECT_EQ(layout.FindBool("wider"), false) << layout.DebugString();
  EXPECT_TRUE(layout.FindList("cut")->empty()) << layout.DebugString();
  EXPECT_TRUE(layout.FindList("outside")->empty()) << layout.DebugString();
  const std::vector<Stop> stops = TabThrough(PanelPage());
  ExpectInOrderAndNamed(stops);
  EXPECT_EQ(content::EvalJs(PanelPage(), kNotReached), base::ListValue());
  LOG(INFO) << "panel at 200% display scale: bubble " << bubble.ToString()
            << " on " << screen.ToString() << ", " << stops.size()
            << " stops";
}

// A change of status is announced politely, at most once every 10 seconds:
// two changes in two seconds give one announcement, of the status as it then
// is, and a change just after it waits its turn.
class HealthAnnouncementTest : public InVietnamese<HealthStatusInputsTest> {
 protected:
  void SetUpOnMainThread() override {
    InVietnamese<HealthStatusInputsTest>::SetUpOnMainThread();
    accessibility_.emplace(ui::kAXModeComplete);
  }
  void TearDownOnMainThread() override {
    accessibility_.reset();
    InVietnamese<HealthStatusInputsTest>::TearDownOnMainThread();
  }

  static void Wait(base::TimeDelta delay) {
    base::RunLoop run_loop;
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), delay);
    run_loop.Run();
  }

  // The live region's texts so far, with when each came (performance.now()).
  base::ListValue Announced(content::WebContents* panel, size_t at_least) {
    const base::Value value =
        DrawnWhen(panel,
                  "window.announced.length >= " +
                      base::NumberToString(at_least) + " && window.announced",
                  base::Seconds(15));
    return value.is_list() ? value.GetList().Clone() : base::ListValue();
  }

 private:
  std::optional<content::ScopedAccessibilityModeOverride> accessibility_;
};

// covers: health-center/language-and-accessibility
IN_PROC_BROWSER_TEST_F(HealthAnnouncementTest, AtMostOnceEveryTenSeconds) {
  OpenPanel();
  const base::TimeTicks shown = base::TimeTicks::Now();
  content::WebContents* panel = controller()->GetPanelContentsForTesting();
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return PanelReads(HealthLevel::kHealthy, 0); }));
  ASSERT_TRUE(content::ExecJs(panel, R"js(
      window.announced = [];
      const live = document.getElementById('live');
      new MutationObserver(() => window.announced.push(
          {at: performance.now(), text: live.textContent}))
          .observe(live, {childList: true, characterData: true,
                          subtree: true});
      window.watchedFrom = performance.now();)js"));
  const base::TimeDelta watched_after = base::TimeTicks::Now() - shown;

  const std::string cause =
      l10n_util::GetStringUTF8(IDS_VIETBROWSER_HEALTH_CAUSE_MEMORY_PRESSURE);
  SetMemoryPressure(base::MEMORY_PRESSURE_LEVEL_CRITICAL);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return PanelReads(HealthLevel::kUnhealthy,
                      IDS_VIETBROWSER_HEALTH_CAUSE_MEMORY_PRESSURE);
  }));
  Wait(base::Seconds(1));
  SetMemoryPressure(base::MEMORY_PRESSURE_LEVEL_MODERATE);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return PanelReads(HealthLevel::kDegraded,
                      IDS_VIETBROWSER_HEALTH_CAUSE_MEMORY_PRESSURE);
  }));
  const std::string degraded =
      base::UTF16ToUTF8(HealthLevelLabel(HealthLevel::kDegraded)) + ". " +
      cause;

  // One announcement, of the status as it is now.
  const base::ListValue first = Announced(panel, 1);
  ASSERT_EQ(first.size(), 1u) << first.DebugString();
  EXPECT_EQ(*first[0].GetDict().FindString("text"), degraded);
  const double first_at = first[0].GetDict().FindDouble("at").value_or(0);
  const double watched_from =
      content::EvalJs(panel, "window.watchedFrom").ExtractDouble();
  // At least this long after the panel showed its first status, which it
  // drew before it was shown.
  const double after_first_status_ms =
      watched_after.InMillisecondsF() + first_at - watched_from;
  EXPECT_GE(after_first_status_ms, 9000);
  // In the tree, inside the polite live region.
  content::WaitForAccessibilityTreeToContainNodeWithName(panel, degraded);
  content::FindAccessibilityNodeCriteria criteria;
  criteria.name = degraded;
  ui::AXPlatformNodeDelegate* node =
      content::FindAccessibilityNode(panel, criteria);
  ASSERT_TRUE(node);
  EXPECT_EQ(node->GetStringAttribute(
                ax::mojom::StringAttribute::kContainerLiveStatus),
            "polite");

  // Recovered at once: announced 10 seconds after the last announcement.
  SetMemoryPressure(base::MEMORY_PRESSURE_LEVEL_NONE);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return PanelReads(HealthLevel::kHealthy, 0); }));
  const base::ListValue both = Announced(panel, 2);
  ASSERT_EQ(both.size(), 2u) << both.DebugString();
  const std::string healthy =
      base::UTF16ToUTF8(HealthLevelLabel(HealthLevel::kHealthy));
  EXPECT_EQ(*both[1].GetDict().FindString("text"), healthy);
  const double gap_ms = both[1].GetDict().FindDouble("at").value_or(0) -
                        both[0].GetDict().FindDouble("at").value_or(0);
  // The observer notes each change a fraction of a millisecond after it:
  // a millisecond of tolerance.
  EXPECT_GE(gap_ms, 9999);
  LOG(INFO) << "announced \"" << degraded << "\" " << after_first_status_ms
            << " ms or more after the first status, then \"" << healthy
            << "\" " << gap_ms << " ms later";
}

}  // namespace
}  // namespace vietbrowser::health
