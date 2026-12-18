// The Health panel and the Health page (add-health-center, design D2). See
// health_ui.h.

#include "vietbrowser/browser/health/health_ui.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/strcat.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/webui/plural_string_handler.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "content/public/browser/visibility.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "content/public/common/url_constants.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "ui/base/window_open_disposition.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/health/cache_files.h"
#include "vietbrowser/browser/health/close_duplicates.h"
#include "vietbrowser/browser/health/duplicate_tabs.h"
#include "vietbrowser/browser/health/features.h"
#include "vietbrowser/browser/health/grit/vietbrowser_health_resources.h"
#include "vietbrowser/browser/health/grit/vietbrowser_health_resources_map.h"
#include "vietbrowser/browser/health/health_status.h"
#include "vietbrowser/browser/health/health_values.h"
#include "vietbrowser/browser/health/metrics_hub.h"
#include "vietbrowser/browser/health/metrics_source.h"
#include "vietbrowser/browser/health/savers.h"
#include "vietbrowser/browser/health/tab_sleep.h"

namespace vietbrowser::health {

namespace {

// Serves the pages' files, the brand tokens and fonts, and the strings.
// Design D2: scripts only from the page and Chromium's shared resources; the
// brand fonts from the page; no images, connections or forms. Chromium keeps
// object-src 'none', frame-ancestors 'none' and Trusted Types.
content::WebUIDataSource* CreateDataSource(content::WebUI* web_ui,
                                           const char* host,
                                           int default_resource) {
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      Profile::FromWebUI(web_ui), host);
  source->AddResourcePaths(kVietbrowserHealthResources);
  source->SetDefaultResource(default_resource);
  source->UseStringsJs();

  using network::mojom::CSPDirectiveName;
  source->OverrideContentSecurityPolicy(CSPDirectiveName::DefaultSrc,
                                        "default-src 'none';");
  source->OverrideContentSecurityPolicy(
      CSPDirectiveName::ScriptSrc, "script-src 'self' chrome://resources;");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::StyleSrc,
                                        "style-src 'self';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::FontSrc,
                                        "font-src 'self';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::ImgSrc,
                                        "img-src 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::ConnectSrc,
                                        "connect-src 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::FormAction,
                                        "form-action 'none';");
  source->OverrideContentSecurityPolicy(CSPDirectiveName::BaseURI,
                                        "base-uri 'none';");

  source->AddLocalizedString("title", IDS_VIETBROWSER_HEALTH_TITLE);
  source->AddLocalizedString("close", IDS_VIETBROWSER_HEALTH_CLOSE);
  source->AddLocalizedString("seeDetails", IDS_VIETBROWSER_HEALTH_SEE_DETAILS);
  source->AddLocalizedString("checking", IDS_VIETBROWSER_HEALTH_CHECKING);
  source->AddLocalizedString("managedByOrganization",
                             IDS_VIETBROWSER_HEALTH_MANAGED);
  // The words of the panel and the page (design D5).
  static constexpr struct {
    const char* key;
    int id;
  } kStrings[] = {
      {"browserSummary", IDS_VIETBROWSER_HEALTH_BROWSER_SUMMARY},
      {"cpu", IDS_VIETBROWSER_HEALTH_CPU},
      {"memory", IDS_VIETBROWSER_HEALTH_MEMORY},
      {"disk", IDS_VIETBROWSER_HEALTH_DISK},
      {"battery", IDS_VIETBROWSER_HEALTH_BATTERY},
      {"graphicsMemory", IDS_VIETBROWSER_HEALTH_GRAPHICS_MEMORY},
      {"network", IDS_VIETBROWSER_HEALTH_NETWORK},
      {"computer", IDS_VIETBROWSER_HEALTH_COMPUTER},
      {"browser", IDS_VIETBROWSER_HEALTH_BROWSER},
      {"memoryOfTotal", IDS_VIETBROWSER_HEALTH_MEMORY_OF_TOTAL},
      {"diskFree", IDS_VIETBROWSER_HEALTH_DISK_FREE},
      {"charging", IDS_VIETBROWSER_HEALTH_CHARGING},
      {"notCharging", IDS_VIETBROWSER_HEALTH_NOT_CHARGING},
      {"timeLeft", IDS_VIETBROWSER_HEALTH_TIME_LEFT},
      {"hoursMinutes", IDS_VIETBROWSER_HEALTH_HOURS_MINUTES},
      {"minutes", IDS_VIETBROWSER_HEALTH_MINUTES},
      {"download", IDS_VIETBROWSER_HEALTH_DOWNLOAD},
      {"upload", IDS_VIETBROWSER_HEALTH_UPLOAD},
      {"heaviest", IDS_VIETBROWSER_HEALTH_HEAVIEST},
      {"sortBy", IDS_VIETBROWSER_HEALTH_SORT_BY},
      {"extensionRow", IDS_VIETBROWSER_HEALTH_EXTENSION_ROW},
      {"sleep", IDS_VIETBROWSER_HEALTH_SLEEP},
      {"sleepTab", IDS_VIETBROWSER_HEALTH_SLEEP_TAB},
      {"otherProfile", IDS_VIETBROWSER_HEALTH_OTHER_PROFILE},
      {"about", IDS_VIETBROWSER_HEALTH_ABOUT},
      {"freed", IDS_VIETBROWSER_HEALTH_FREED},
      {"nothingToSleep", IDS_VIETBROWSER_HEALTH_NOTHING_TO_SLEEP},
      {"noDuplicates", IDS_VIETBROWSER_HEALTH_NO_DUPLICATES},
      {"undo", IDS_VIETBROWSER_HEALTH_UNDO},
      {"clearCache", IDS_VIETBROWSER_HEALTH_CLEAR_CACHE},
      {"clearCacheConfirm", IDS_VIETBROWSER_HEALTH_CLEAR_CACHE_CONFIRM},
      {"clear", IDS_VIETBROWSER_HEALTH_CLEAR},
      {"cancel", IDS_VIETBROWSER_HEALTH_CANCEL},
      {"cacheCleared", IDS_VIETBROWSER_HEALTH_CACHE_CLEARED},
      {"cacheNotCleared", IDS_VIETBROWSER_HEALTH_CACHE_NOT_CLEARED},
      {"memorySaver", IDS_VIETBROWSER_HEALTH_MEMORY_SAVER},
      {"energySaver", IDS_VIETBROWSER_HEALTH_ENERGY_SAVER},
      {"tabs", IDS_VIETBROWSER_HEALTH_TABS},
      {"extensions", IDS_VIETBROWSER_HEALTH_EXTENSIONS},
      {"noExtensions", IDS_VIETBROWSER_HEALTH_NO_EXTENSIONS},
      {"parts", IDS_VIETBROWSER_HEALTH_PARTS},
      {"actions", IDS_VIETBROWSER_HEALTH_ACTIONS},
      {"name", IDS_VIETBROWSER_HEALTH_NAME},
      {"window", IDS_VIETBROWSER_HEALTH_WINDOW},
      {"state", IDS_VIETBROWSER_HEALTH_STATE},
      {"processesColumn", IDS_VIETBROWSER_HEALTH_PROCESSES},
      {"windowNumber", IDS_VIETBROWSER_HEALTH_WINDOW_NUMBER},
      {"active", IDS_VIETBROWSER_HEALTH_ACTIVE},
      {"extensionOn", IDS_VIETBROWSER_HEALTH_EXTENSION_ON},
      {"part_browser", IDS_VIETBROWSER_HEALTH_PART_BROWSER},
      {"part_gpu", IDS_VIETBROWSER_HEALTH_PART_GPU},
      {"part_utility", IDS_VIETBROWSER_HEALTH_PART_UTILITY},
      {"part_other", IDS_VIETBROWSER_HEALTH_PART_OTHER},
      {"taskManager", IDS_VIETBROWSER_HEALTH_TASK_MANAGER},
      {"performanceSettings", IDS_VIETBROWSER_HEALTH_PERFORMANCE_SETTINGS},
      {"deleteBrowsingData", IDS_VIETBROWSER_HEALTH_DELETE_BROWSING_DATA},
  };
  for (const auto& [key, id] : kStrings) {
    source->AddLocalizedString(key, id);
  }

  // A tab row's state in words, under "sleepState_" and the state's name
  // (design D7).
  static constexpr struct {
    SleepState state;
    int id;
  } kSleepStates[] = {
      {SleepState::kAsleep, IDS_VIETBROWSER_HEALTH_SLEEP_STATE_ASLEEP},
      {SleepState::kCurrentTab,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_CURRENT_TAB},
      {SleepState::kPlayingAudio,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_PLAYING_AUDIO},
      {SleepState::kPlayedAudioRecently,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_PLAYED_AUDIO_RECENTLY},
      {SleepState::kUsingCameraOrMicrophone,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_USING_CAMERA_OR_MICROPHONE},
      {SleepState::kSharingScreen,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_SHARING_SCREEN},
      {SleepState::kPictureInPicture,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_PICTURE_IN_PICTURE},
      {SleepState::kUnsavedInput,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_UNSAVED_INPUT},
      {SleepState::kPdf, IDS_VIETBROWSER_HEALTH_SLEEP_STATE_PDF},
      {SleepState::kConnectedToDevice,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_CONNECTED_TO_DEVICE},
      {SleepState::kPinned, IDS_VIETBROWSER_HEALTH_SLEEP_STATE_PINNED},
      {SleepState::kSendsNotifications,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_SENDS_NOTIFICATIONS},
      {SleepState::kUpdatesInBackground,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_UPDATES_IN_BACKGROUND},
      {SleepState::kDeveloperTools,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_DEVELOPER_TOOLS},
      {SleepState::kKeptActive,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_KEPT_ACTIVE},
      {SleepState::kCannotSleep,
       IDS_VIETBROWSER_HEALTH_SLEEP_STATE_CANNOT_SLEEP},
  };
  for (const auto& [state, id] : kSleepStates) {
    source->AddLocalizedString(
        base::StrCat({"sleepState_", SleepStateName(state)}), id);
  }
  return source;
}

// The words with a count, which the panel and the page ask for with
// "getPluralString", so that English says "1 tab" and "2 tabs".
std::unique_ptr<PluralStringHandler> PluralStrings() {
  auto handler = std::make_unique<PluralStringHandler>();
  handler->AddLocalizedString("incognitoTabs", IDS_VIETBROWSER_HEALTH_INCOGNITO_TABS);
  handler->AddLocalizedString("sleepInactive", IDS_VIETBROWSER_HEALTH_SLEEP_INACTIVE);
  handler->AddLocalizedString("closeDuplicates", IDS_VIETBROWSER_HEALTH_CLOSE_DUPLICATES);
  handler->AddLocalizedString("closedTabs", IDS_VIETBROWSER_HEALTH_CLOSED_TABS);
  handler->AddLocalizedString("reopenedTabs", IDS_VIETBROWSER_HEALTH_REOPENED_TABS);
  handler->AddLocalizedString("tabsInUse", IDS_VIETBROWSER_HEALTH_TABS_IN_USE);
  handler->AddLocalizedString("pagesAsking", IDS_VIETBROWSER_HEALTH_PAGES_ASKING);
  handler->AddLocalizedString("processCount", IDS_VIETBROWSER_HEALTH_PROCESS_COUNT);
  return handler;
}

const char* LevelName(HealthLevel level) {
  switch (level) {
    case HealthLevel::kHealthy:
      return "healthy";
    case HealthLevel::kDegraded:
      return "degraded";
    case HealthLevel::kUnhealthy:
      return "unhealthy";
  }
  return "healthy";
}

// The status line as the panel shows it (design D6): the level's name, its
// words and the cause in words.
base::DictValue StatusValue(const HealthStatus& status) {
  const HealthLevel level = status.level();
  return base::DictValue()
      .Set("level", LevelName(level))
      .Set("label", HealthLevelLabel(level))
      .Set("cause", status.Cause());
}

// The status line of the panel and the page (design D6): "getStatus"
// answers with it, and "status-changed" brings each change while the panel
// or the page is open.
class HealthStatusHandler : public content::WebUIMessageHandler {
 public:
  HealthStatusHandler()
      : status_(base::BindRepeating(&HealthStatusHandler::OnStatusChanged,
                                    base::Unretained(this))) {}
  HealthStatusHandler(const HealthStatusHandler&) = delete;
  HealthStatusHandler& operator=(const HealthStatusHandler&) = delete;
  ~HealthStatusHandler() override = default;

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "getStatus", base::BindRepeating(&HealthStatusHandler::HandleGetStatus,
                                         base::Unretained(this)));
  }

 private:
  void HandleGetStatus(const base::ListValue& args) {
    if (args.empty()) {
      return;
    }
    // The free disk space is read every few minutes; the panel's opening
    // reads it again, and a change comes as "status-changed".
    SystemStatus::Get().RefreshDisk();
    AllowJavascript();
    ResolveJavascriptCallback(args[0], StatusValue(status_));
  }

  void OnStatusChanged() {
    if (IsJavascriptAllowed()) {
      FireWebUIListener("status-changed", StatusValue(status_));
    }
  }

  HealthStatus status_;
};

// The least height HandleGetMaxHeight gives, in dip.
constexpr int kMinPanelHeight = 240;

// The panel's requests. The page sends no address: "openDetails" opens the
// Health page, whose address the browser holds (design D12).
class HealthPanelHandler : public content::WebUIMessageHandler {
 public:
  HealthPanelHandler() = default;
  HealthPanelHandler(const HealthPanelHandler&) = delete;
  HealthPanelHandler& operator=(const HealthPanelHandler&) = delete;
  ~HealthPanelHandler() override = default;

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "showUI", base::BindRepeating(&HealthPanelHandler::HandleShowUI,
                                      base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "close", base::BindRepeating(&HealthPanelHandler::HandleClose,
                                     base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openDetails",
        base::BindRepeating(&HealthPanelHandler::HandleOpenDetails,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "getMaxHeight",
        base::BindRepeating(&HealthPanelHandler::HandleGetMaxHeight,
                            base::Unretained(this)));
  }

 private:
  base::WeakPtr<TopChromeWebUIController::Embedder> embedder() {
    auto* controller = web_ui()->GetController()->GetAs<HealthPanelUI>();
    return controller ? controller->embedder() : nullptr;
  }

  // The tallest the panel's page may be, in dip, so that the bubble stays
  // on the screen: from the page's top to the bottom of the screen's work
  // area, less the bubble's frame below the page. Chromium's bubble keeps no
  // more than the whole work area, not the room under the button; at a large
  // display scale, or on a small screen, the panel is taller than that room
  // (task 4.2). 0, no limit, until the page's place on a screen is known.
  void HandleGetMaxHeight(const base::ListValue& args) {
    if (args.empty()) {
      return;
    }
    int max_height = 0;
    content::WebContents* const contents = web_ui()->GetWebContents();
    views::Widget* const bubble =
        views::Widget::GetTopLevelWidgetForNativeView(contents->GetNativeView());
    const gfx::Rect page = contents->GetContainerBounds();
    if (bubble && !page.IsEmpty()) {
      const gfx::Rect work_area =
          display::Screen::Get()
              ->GetDisplayNearestView(contents->GetNativeView())
              .work_area();
      const int frame_below =
          std::max(0, bubble->GetWindowBoundsInScreen().bottom() -
                          page.bottom());
      if (work_area.Contains(page.origin())) {
        // Never smaller than the header, the status and the footer.
        max_height = std::max(kMinPanelHeight,
                              work_area.bottom() - page.y() - frame_below);
      }
    }
    AllowJavascript();
    ResolveJavascriptCallback(args[0], base::Value(max_height));
  }

  void HandleShowUI(const base::ListValue& args) {
    if (auto embedder = this->embedder()) {
      embedder->ShowUI();
    }
  }

  void HandleClose(const base::ListValue& args) {
    if (auto embedder = this->embedder()) {
      embedder->CloseUI();
    }
  }

  void HandleOpenDetails(const base::ListValue& args) {
    BrowserWindowInterface* browser =
        webui::GetBrowserWindowInterface(web_ui()->GetWebContents());
    if (!browser) {
      return;
    }
    // Closing first: the new tab takes the focus, which would close the
    // bubble anyway.
    if (auto embedder = this->embedder()) {
      embedder->CloseUI();
    }
    browser->OpenGURL(GURL(kHealthPageURL),
                      WindowOpenDisposition::NEW_FOREGROUND_TAB);
  }
};

// What an action did, for the panel or the page to report.
base::DictValue SleepResultValue(const SleepResult& result) {
  return base::DictValue()
      .Set("tabs", result.tabs)
      .Set("memory", static_cast<double>(result.memory_bytes));
}

// The window of the panel or the page: the window in use when the user
// chooses an action.
BrowserWindowInterface* WindowOf(content::WebUI* web_ui) {
  return webui::GetBrowserWindowInterface(web_ui->GetWebContents());
}

base::DictValue CacheSizeValue(const CacheSize& size) {
  base::DictValue value;
  if (size.bytes) {
    value.Set("bytes", static_cast<double>(*size.bytes));
  }
  value.Set("upperLimit", size.upper_limit);
  return value;
}

base::DictValue SaverValue(const SaverSwitch& saver) {
  return base::DictValue()
      .Set("shown", saver.shown)
      .Set("on", saver.on)
      .Set("managed", saver.managed);
}

// The two switches as the panel shows them (design D10).
base::DictValue SaversValue() {
  return base::DictValue()
      .Set("memorySaver", SaverValue(MemorySaverSwitch()))
      .Set("energySaver", SaverValue(EnergySaverSwitch()));
}

// The actions of the panel and the page. Each answers with what it did.
// Tabs are named by the ids their rows carry, and only the viewer's own
// profile's tabs are acted on, never an incognito window's (design D7, D8,
// D12):
// - "sleepTab", with a tab's id, puts that tab to sleep if it can sleep;
// - "sleepInactiveTabs" puts to sleep every tab that can sleep;
// - "closeDuplicateTabs" closes the duplicate tabs, and
//   "undoCloseDuplicateTabs" reopens the tabs it last closed;
// - "getCachedFiles" answers with the size of the cached images and files,
//   "clearCachedFiles" clears them and answers with the new size, and
//   "openDeleteBrowsingData" opens Chromium's dialog for anything more
//   (design D9);
// - "getSavers" answers with the Memory Saver and Energy Saver switches,
//   "setMemorySaver" and "setEnergySaver", with true or false, change them,
//   and "savers-changed" brings each change, wherever it was made (D10);
// - "openTaskManager" and "openPerformanceSettings" open Chromium's Task
//   Manager and Settings > Performance (D5).
class HealthActionsHandler : public content::WebUIMessageHandler {
 public:
  HealthActionsHandler() = default;
  HealthActionsHandler(const HealthActionsHandler&) = delete;
  HealthActionsHandler& operator=(const HealthActionsHandler&) = delete;
  ~HealthActionsHandler() override = default;

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    web_ui()->RegisterMessageCallback(
        "sleepTab", base::BindRepeating(&HealthActionsHandler::HandleSleepTab,
                                        base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "sleepInactiveTabs",
        base::BindRepeating(&HealthActionsHandler::HandleSleepInactiveTabs,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "closeDuplicateTabs",
        base::BindRepeating(&HealthActionsHandler::HandleCloseDuplicateTabs,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "undoCloseDuplicateTabs",
        base::BindRepeating(
            &HealthActionsHandler::HandleUndoCloseDuplicateTabs,
            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "getCachedFiles",
        base::BindRepeating(&HealthActionsHandler::HandleGetCachedFiles,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "clearCachedFiles",
        base::BindRepeating(&HealthActionsHandler::HandleClearCachedFiles,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openDeleteBrowsingData",
        base::BindRepeating(
            &HealthActionsHandler::HandleOpenDeleteBrowsingData,
            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openTaskManager",
        base::BindRepeating(&HealthActionsHandler::HandleOpenTaskManager,
                            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "openPerformanceSettings",
        base::BindRepeating(
            &HealthActionsHandler::HandleOpenPerformanceSettings,
            base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "getSavers", base::BindRepeating(&HealthActionsHandler::HandleGetSavers,
                                         base::Unretained(this)));
    web_ui()->RegisterMessageCallback(
        "setMemorySaver",
        base::BindRepeating(&HealthActionsHandler::HandleSetSaver,
                            base::Unretained(this), &SetMemorySaver));
    web_ui()->RegisterMessageCallback(
        "setEnergySaver",
        base::BindRepeating(&HealthActionsHandler::HandleSetSaver,
                            base::Unretained(this), &SetEnergySaver));
  }
  void OnJavascriptAllowed() override {
    savers_observer_ = std::make_unique<SaversObserver>(base::BindRepeating(
        &HealthActionsHandler::OnSaversChanged, base::Unretained(this)));
  }
  void OnJavascriptDisallowed() override {
    savers_observer_.reset();
    weak_factory_.InvalidateWeakPtrs();
  }

 private:
  // The viewer's profile: an incognito window's panel acts on the tabs of
  // the profile it comes from.
  Profile* profile() {
    return Profile::FromWebUI(web_ui())->GetOriginalProfile();
  }

  void HandleSleepTab(const base::ListValue& args) {
    if (args.size() != 2 || !args[1].is_int()) {
      return;
    }
    AllowJavascript();
    ResolveJavascriptCallback(
        args[0], SleepResultValue(SleepTab(
                     profile(), SessionID::FromSerializedValue(args[1].GetInt()))));
  }

  void HandleSleepInactiveTabs(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    ResolveJavascriptCallback(args[0],
                              SleepResultValue(SleepInactiveTabs(profile())));
  }

  void HandleCloseDuplicateTabs(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    const CloseDuplicatesResult result =
        CloseDuplicateTabs(profile(), WindowOf(web_ui()));
    closed_entries_ = result.entries;
    ResolveJavascriptCallback(
        args[0], base::DictValue()
                     .Set("closed", result.closed)
                     .Set("inUse", result.in_use)
                     .Set("waiting", result.waiting)
                     .Set("canUndo", !closed_entries_.empty()));
  }

  void HandleUndoCloseDuplicateTabs(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    const int reopened =
        ReopenClosedTabs(profile(), WindowOf(web_ui()), closed_entries_);
    closed_entries_.clear();
    ResolveJavascriptCallback(args[0],
                              base::DictValue().Set("reopened", reopened));
  }

  void HandleGetCachedFiles(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    CountCachedFiles(profile(),
                     base::BindOnce(&HealthActionsHandler::OnCachedFilesCounted,
                                    weak_factory_.GetWeakPtr(),
                                    args[0].Clone(), base::DictValue()));
  }

  void HandleClearCachedFiles(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    ClearCachedFiles(profile(),
                     base::BindOnce(&HealthActionsHandler::OnCachedFilesCleared,
                                    weak_factory_.GetWeakPtr(),
                                    args[0].Clone()));
  }

  void OnCachedFilesCleared(base::Value callback_id, bool cleared) {
    // The answer carries the size after clearing.
    CountCachedFiles(
        profile(),
        base::BindOnce(&HealthActionsHandler::OnCachedFilesCounted,
                       weak_factory_.GetWeakPtr(), std::move(callback_id),
                       base::DictValue().Set("cleared", cleared)));
  }

  void OnCachedFilesCounted(base::Value callback_id,
                            base::DictValue answer,
                            CacheSize size) {
    if (!IsJavascriptAllowed()) {
      return;
    }
    answer.Merge(CacheSizeValue(size));
    ResolveJavascriptCallback(callback_id, answer);
  }

  void HandleOpenDeleteBrowsingData(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    BrowserWindowInterface* window = WindowOf(web_ui());
    if (window) {
      chrome::ShowClearBrowsingDataDialog(window);
    }
    ResolveJavascriptCallback(args[0],
                              base::DictValue().Set("opened", !!window));
  }

  void HandleOpenTaskManager(const base::ListValue& args) {
    if (BrowserWindowInterface* window = WindowOf(web_ui())) {
      chrome::OpenTaskManager(window);
    }
  }

  void HandleOpenPerformanceSettings(const base::ListValue& args) {
    if (BrowserWindowInterface* window = WindowOf(web_ui())) {
      chrome::ShowSettingsSubPage(window, chrome::kPerformanceSubPage);
    }
  }

  void HandleGetSavers(const base::ListValue& args) {
    if (args.size() != 1) {
      return;
    }
    AllowJavascript();
    ResolveJavascriptCallback(args[0], SaversValue());
  }

  // Answers with the switches as they are after the change, or unchanged
  // when a policy sets the switch.
  void HandleSetSaver(bool (*set)(bool), const base::ListValue& args) {
    if (args.size() != 2 || !args[1].is_bool()) {
      return;
    }
    AllowJavascript();
    set(args[1].GetBool());
    ResolveJavascriptCallback(args[0], SaversValue());
  }

  void OnSaversChanged() {
    if (IsJavascriptAllowed()) {
      FireWebUIListener("savers-changed", SaversValue());
    }
  }

  // The tab-restore entries of the tabs "closeDuplicateTabs" last closed.
  std::vector<SessionID> closed_entries_;
  std::unique_ptr<SaversObserver> savers_observer_;
  base::WeakPtrFactory<HealthActionsHandler> weak_factory_{this};
};

// The measured values, for the panel and for the page (design D4). The page
// asks with "observeMetrics"; it is then a viewer of the metrics hub while it
// is visible, and receives "metrics-changed" every 2 seconds. A closed
// panel, which the bubble may keep for a while, and a page in a background
// tab are hidden, so nothing is measured for them. The panel receives the
// heaviest tabs and extensions, the page all of them, of its own profile
// only (design D5, D12).
class HealthMetricsHandler : public content::WebUIMessageHandler,
                             public content::WebContentsObserver {
 public:
  explicit HealthMetricsHandler(Viewer viewer) : viewer_(viewer) {}
  HealthMetricsHandler(const HealthMetricsHandler&) = delete;
  HealthMetricsHandler& operator=(const HealthMetricsHandler&) = delete;
  ~HealthMetricsHandler() override = default;

  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    Observe(web_ui()->GetWebContents());
    web_ui()->RegisterMessageCallback(
        "observeMetrics",
        base::BindRepeating(&HealthMetricsHandler::HandleObserveMetrics,
                            base::Unretained(this)));
  }
  void OnJavascriptAllowed() override { UpdateViewing(); }
  void OnJavascriptDisallowed() override {
    // The page is gone or reloading; a new one asks again.
    wants_metrics_ = false;
    UpdateViewing();
  }

  // content::WebContentsObserver:
  void OnVisibilityChanged(content::Visibility visibility) override {
    UpdateViewing();
  }

 private:
  void HandleObserveMetrics(const base::ListValue& args) {
    AllowJavascript();
    wants_metrics_ = true;
    UpdateViewing();
  }

  void UpdateViewing() {
    const bool viewing =
        wants_metrics_ && IsJavascriptAllowed() && web_contents() &&
        web_contents()->GetVisibility() == content::Visibility::VISIBLE;
    if (viewing && !subscription_) {
      subscription_ = GetMetricsHub().Subscribe(base::BindRepeating(
          &HealthMetricsHandler::OnSnapshot, base::Unretained(this)));
    } else if (!viewing) {
      // Destroying the subscription stops the measuring if no other panel
      // or page is visible.
      subscription_ = {};
    }
  }

  void OnSnapshot(const HealthSnapshot& snapshot) {
    // The profile's folder, as the adapter names the tabs' profiles. An
    // incognito window's panel is its original profile's viewer.
    const std::string profile_id = Profile::FromWebUI(web_ui())
                                       ->GetOriginalProfile()
                                       ->GetBaseName()
                                       .AsUTF8Unsafe();
    base::DictValue value = SnapshotToValue(snapshot, profile_id, viewer_);
    // What "Close duplicate tabs" would do now (design D8).
    const std::vector<DuplicateGroup> duplicates = DuplicateTabsOf(
        Profile::FromWebUI(web_ui())->GetOriginalProfile(), WindowOf(web_ui()));
    value.Set("duplicates", base::DictValue()
                                .Set("tabs", TabsToClose(duplicates))
                                .Set("inUse", TabsInUse(duplicates)));
    FireWebUIListener("metrics-changed", std::move(value));
  }

  const Viewer viewer_;
  bool wants_metrics_ = false;
  base::CallbackListSubscription subscription_;
};

}  // namespace

HealthPanelUIConfig::HealthPanelUIConfig()
    : DefaultTopChromeWebUIConfig(content::kChromeUIScheme, kHealthPanelHost) {
}

bool HealthPanelUIConfig::IsWebUIEnabled(
    content::BrowserContext* browser_context) {
  return IsHealthCenterEnabled();
}

bool HealthPanelUIConfig::ShouldAutoResizeHost() {
  // The bubble takes the page's height, which changes with its content.
  return true;
}

HealthPanelUI::HealthPanelUI(content::WebUI* web_ui)
    : TopChromeWebUIController(web_ui, /*enable_chrome_send=*/true) {
  CreateDataSource(web_ui, kHealthPanelHost,
                   IDR_VIETBROWSER_HEALTH_HEALTH_RESOURCES_PANEL_HTML);
  web_ui->AddMessageHandler(std::make_unique<HealthPanelHandler>());
  web_ui->AddMessageHandler(std::make_unique<HealthStatusHandler>());
  web_ui->AddMessageHandler(
      std::make_unique<HealthMetricsHandler>(Viewer::kPanel));
  web_ui->AddMessageHandler(std::make_unique<HealthActionsHandler>());
  web_ui->AddMessageHandler(PluralStrings());
}

HealthPanelUI::~HealthPanelUI() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(HealthPanelUI)

HealthPageUIConfig::HealthPageUIConfig()
    : DefaultWebUIConfig(content::kChromeUIScheme, kHealthPageHost) {}

bool HealthPageUIConfig::IsWebUIEnabled(
    content::BrowserContext* browser_context) {
  return IsHealthCenterEnabled();
}

HealthPageUI::HealthPageUI(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  CreateDataSource(web_ui, kHealthPageHost,
                   IDR_VIETBROWSER_HEALTH_HEALTH_RESOURCES_PAGE_HTML);
  web_ui->AddMessageHandler(std::make_unique<HealthStatusHandler>());
  web_ui->AddMessageHandler(
      std::make_unique<HealthMetricsHandler>(Viewer::kPage));
  web_ui->AddMessageHandler(std::make_unique<HealthActionsHandler>());
  web_ui->AddMessageHandler(PluralStrings());
}

HealthPageUI::~HealthPageUI() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(HealthPageUI)

}  // namespace vietbrowser::health
