// The Tiện ích AI panel of one browser window (add-ai-side-panel, design D2
// to D8). See ai_panel_controller.h.

#include "vietbrowser/browser/ai_panel/ai_panel_controller.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/extensions/extension_action_runner.h"
#include "chrome/browser/file_select_helper.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/side_panel/side_panel_entry.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"
#include "chrome/browser/ui/side_panel/side_panel_enums.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/javascript_dialogs/app_modal_dialog_manager.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/file_select_listener.h"
#include "content/public/browser/media_stream_request.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "extensions/browser/extension_action.h"
#include "extensions/browser/extension_action_manager.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "third_party/blink/public/mojom/mediastream/media_stream.mojom.h"
#include "third_party/blink/public/mojom/window_features/window_features.mojom.h"
#include "ui/actions/actions.h"
#include "ui/base/class_property.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/base/page_transition_types.h"
#include "ui/color/color_id.h"
#include "ui/views/widget/widget.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_panel/ai_panel.h"
#include "vietbrowser/browser/ai_panel/ai_panel_view.h"
#include "vietbrowser/browser/ai_panel/claude_in_chrome.h"
#include "vietbrowser/browser/ai_panel/navigation_rules.h"
#include "vietbrowser/browser/ai_panel/prefs.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"
#include "vietbrowser/browser/ai_summary/availability.h"
#include "vietbrowser/browser/ai_summary/config.h"
#include "vietbrowser/browser/ai_summary/summary_panel.h"

namespace vietbrowser::ai_panel {

namespace {

// Ties the provider page to its controller, for the navigation throttle.
class ProviderContentsTag
    : public content::WebContentsUserData<ProviderContentsTag> {
 public:
  ~ProviderContentsTag() override = default;

  AiPanelController* controller() { return controller_.get(); }

 private:
  friend class content::WebContentsUserData<ProviderContentsTag>;
  ProviderContentsTag(content::WebContents* contents,
                      base::WeakPtr<AiPanelController> controller)
      : content::WebContentsUserData<ProviderContentsTag>(*contents),
        controller_(std::move(controller)) {}

  base::WeakPtr<AiPanelController> controller_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(ProviderContentsTag);

SidePanelEntry::Key PanelKey() {
  return SidePanelEntry::Key(SidePanelEntry::Id::kVietBrowserAiPanel);
}

SidePanelEntry::Key ClaudeInChromeKey() {
  return SidePanelEntry::Key(SidePanelEntry::Id::kExtension,
                             ClaudeInChromeId());
}

// How long Claude in Chrome has to open its panel after its action ran: its
// service worker may have to start first.
constexpr base::TimeDelta kClaudeInChromeOpenWait = base::Seconds(3);

SidePanelNativeView CreatePanelView(base::WeakPtr<AiPanelController> controller,
                                    SidePanelEntryScope& scope) {
  if (!controller) {
    return std::make_unique<views::View>();
  }
  return std::make_unique<AiPanelView>(controller.get());
}

}  // namespace

// Follows the window's active tab, whose page decides whether the quick
// actions are available.
class AiPanelController::ActiveTabObserver
    : public content::WebContentsObserver {
 public:
  explicit ActiveTabObserver(AiPanelController* controller)
      : controller_(controller) {}

  void SetTab(content::WebContents* contents) { Observe(contents); }

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override {
    controller_->NotifyChanged();
  }
  void DidFinishLoad(content::RenderFrameHost* render_frame_host,
                     const GURL& validated_url) override {
    controller_->NotifyChanged();
  }

 private:
  const raw_ptr<AiPanelController> controller_;
};

AiPanelController::PendingSend::PendingSend() = default;
AiPanelController::PendingSend::PendingSend(PendingSend&&) = default;
AiPanelController::PendingSend& AiPanelController::PendingSend::operator=(
    PendingSend&&) = default;
AiPanelController::PendingSend::~PendingSend() = default;

AiPanelController::AiPanelController(BrowserWindowInterface* browser,
                                     actions::ActionItem* action)
    : browser_(browser),
      action_(action),
      active_tab_observer_(std::make_unique<ActiveTabObserver>(this)) {
  browser_did_close_subscription_ =
      browser->RegisterBrowserDidClose(base::BindRepeating(
          &AiPanelController::OnBrowserDidClose, base::Unretained(this)));
  active_tab_subscription_ =
      browser->RegisterActiveTabDidChange(base::BindRepeating(
          &AiPanelController::OnActiveTabChanged, base::Unretained(this)));
  if (ai_agent::AgentService* service =
          ai_agent::AgentService::GetForProfile(browser->GetProfile())) {
    agent_observation_.Observe(service);
    agent_state_ = service->state();
  }
  extension_registry_observation_.Observe(
      extensions::ExtensionRegistry::Get(browser->GetProfile()));
  UpdateActionForAgent();
}

AiPanelController::~AiPanelController() {
  ResetProviderContents();
}

// static
AiPanelController* AiPanelController::FromProviderContents(
    content::WebContents* contents) {
  ProviderContentsTag* tag =
      contents ? ProviderContentsTag::FromWebContents(contents) : nullptr;
  return tag ? tag->controller() : nullptr;
}

PrefService& AiPanelController::prefs() {
  return *browser_->GetProfile()->GetPrefs();
}

void AiPanelController::Toggle() {
  if (IsShowing()) {
    SidePanelUI::From(browser_)->Close();
  } else {
    Show();
  }
}

void AiPanelController::Show() {
  SidePanelRegistry* const registry = SidePanelRegistry::From(browser_);
  SidePanelUI* const side_panel = SidePanelUI::From(browser_);
  if (!registry || !side_panel || browser_->IsDeleteScheduled()) {
    return;
  }
  if (!registry->GetEntryForKey(PanelKey())) {
    registry->Register(std::make_unique<SidePanelEntry>(
        PanelKey(),
        base::BindRepeating(&CreatePanelView, weak_ptr_factory_.GetWeakPtr()),
        /*default_content_width_callback=*/base::NullCallback()));
  }
  tabs::TabInterface* const tab = browser_->GetActiveTabInterface();
  active_tab_observer_->SetTab(tab ? tab->GetContents() : nullptr);
  if (!side_panel->IsSidePanelEntryShowing(PanelKey())) {
    side_panel->Show(PanelKey(), SidePanelOpenTrigger::kToolbarButton);
  }
}

bool AiPanelController::IsShowing() {
  SidePanelUI* const side_panel = SidePanelUI::From(browser_);
  return side_panel && side_panel->IsSidePanelEntryShowing(PanelKey());
}

const Provider* AiPanelController::GetProvider() {
  return FindProvider(GetChosenProvider(prefs()));
}

// static
bool AiPanelController::OffersDevelopmentSummary() {
  return ai_summary::GatewayUrl().is_valid();
}

void AiPanelController::ChooseProvider(std::string_view id) {
  if (id == kDevelopmentSummaryId) {
    if (OffersDevelopmentSummary()) {
      if (tabs::TabInterface* tab = browser_->GetActiveTabInterface()) {
        ai_summary::SummarizePage(tab->GetContents());
      }
    }
    return;
  }
  if (!FindProvider(id)) {
    return;
  }
  SetChosenProvider(prefs(), id);
  pending_send_.reset();
  notice_ = Notice::kNone;
  focus_after_navigation_ = true;
  // The view asks for the new provider's page.
  NotifyChanged();
}

content::WebContents* AiPanelController::GetOrCreateProviderContents() {
  const Provider* const provider = GetProvider();
  if (!provider) {
    ResetProviderContents();
    return nullptr;
  }
  if (provider_contents_ && provider_contents_id_ == provider->id) {
    return provider_contents_.get();
  }
  ResetProviderContents();
  provider_contents_ = content::WebContents::Create(
      content::WebContents::CreateParams(browser_->GetProfile()));
  provider_contents_id_ = provider->id;
  ProviderContentsTag::CreateForWebContents(provider_contents_.get(),
                                            weak_ptr_factory_.GetWeakPtr());
  provider_contents_->SetDelegate(this);
  Observe(provider_contents_.get());
  provider_contents_->GetController().LoadURL(
      provider->home, content::Referrer(), ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
      std::string());
  return provider_contents_.get();
}

void AiPanelController::ResetProviderContents() {
  if (!provider_contents_) {
    return;
  }
  Observe(nullptr);
  provider_contents_->SetDelegate(nullptr);
  // The view's web view drops it when it is destroyed.
  provider_contents_.reset();
  provider_contents_id_.clear();
}

void AiPanelController::OpenInTab() {
  if (!provider_contents_) {
    return;
  }
  const GURL url = provider_contents_->GetLastCommittedURL();
  if (url.SchemeIsHTTPOrHTTPS()) {
    OpenInNewTab(url);
  }
}

void AiPanelController::OpenInNewTab(const GURL& url) {
  if (browser_->IsDeleteScheduled()) {
    return;
  }
  NavigateParams params(browser_, url, ui::PAGE_TRANSITION_LINK);
  params.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
  Navigate(&params);
}

AiPanelController::QuickActions AiPanelController::GetQuickActions() {
  tabs::TabInterface* const tab = browser_->GetActiveTabInterface();
  if (!tab) {
    return QuickActions::kNotWebPage;
  }
  content::WebContents& contents = *tab->GetContents();
  switch (ai_summary::AvailabilityForPageWithoutGateway(contents)) {
    case ai_summary::Availability::kAvailable:
      break;
    case ai_summary::Availability::kErrorOrWarningPage:
      return QuickActions::kErrorOrWarningPage;
    case ai_summary::Availability::kPasswordField:
      return QuickActions::kPasswordField;
    case ai_summary::Availability::kNoGateway:
    case ai_summary::Availability::kNotRegularProfile:
    case ai_summary::Availability::kNotWebPage:
      return QuickActions::kNotWebPage;
  }
  return ai_summary::HasKnownPasswordField(contents)
             ? QuickActions::kPasswordField
             : QuickActions::kAvailable;
}

void AiPanelController::AskAboutSelection(content::WebContents& tab,
                                          const std::u16string& selection) {
  Show();
  pending_send_.reset();
  const Provider* const provider = GetProvider();
  if (!provider) {
    SetNotice(Notice::kChooseProviderFirst);
    return;
  }
  if (GetQuickActions() != QuickActions::kAvailable) {
    SetNotice(Notice::kNone);
    return;
  }
  PendingSend send;
  send.provider_id = provider->id;
  send.prompt = BuildPrompt(
      *provider,
      PromptRequest{SelectionWords(), base::UTF16ToUTF8(tab.GetTitle()),
                    tab.GetLastCommittedURL(), base::UTF16ToUTF8(selection)});
  SendOrAsk(std::move(send));
}

PromptWords AiPanelController::SelectionWords() {
  PromptWords words;
  words.instruction =
      l10n_util::GetStringUTF8(IDS_VIETBROWSER_AI_PANEL_PROMPT_SELECTION);
  words.title_line =
      l10n_util::GetStringUTF8(IDS_VIETBROWSER_AI_PANEL_PROMPT_TITLE);
  words.address_line =
      l10n_util::GetStringUTF8(IDS_VIETBROWSER_AI_PANEL_PROMPT_ADDRESS);
  words.text_label =
      l10n_util::GetStringUTF8(IDS_VIETBROWSER_AI_PANEL_PROMPT_SELECTED_TEXT);
  return words;
}

void AiPanelController::SendOrAsk(PendingSend send) {
  if (HasRememberedConsent(prefs(), send.provider_id)) {
    Send(send);
    return;
  }
  notice_ = Notice::kNone;
  pending_send_ = std::move(send);
  NotifyChanged();
}

void AiPanelController::Agree(bool remember) {
  if (!pending_send_) {
    return;
  }
  PendingSend send = std::move(*pending_send_);
  pending_send_.reset();
  if (remember) {
    RememberConsent(prefs(), send.provider_id);
  }
  Send(send);
}

void AiPanelController::Decline() {
  pending_send_.reset();
  SetNotice(Notice::kNone);
}

void AiPanelController::Send(const PendingSend& send) {
  const Provider* const provider = GetProvider();
  // The user changed provider in the meantime: send nothing.
  if (!provider || provider->id != send.provider_id) {
    SetNotice(Notice::kNone);
    return;
  }
  if (!provider->has_prompt_url()) {
    ui::ScopedClipboardWriter(ui::ClipboardBuffer::kCopyPaste)
        .WriteText(base::UTF8ToUTF16(send.prompt.prompt));
    SetNotice(Notice::kCopied);
    return;
  }
  content::WebContents* const contents = GetOrCreateProviderContents();
  if (!contents) {
    return;
  }
  focus_after_navigation_ = true;
  contents->GetController().LoadURL(send.prompt.url, content::Referrer(),
                                    ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
                                    std::string());
  SetNotice(send.prompt.truncated ? Notice::kTextCut : Notice::kNone);
}

void AiPanelController::SetNotice(Notice notice) {
  notice_ = notice;
  NotifyChanged();
}

void AiPanelController::NotifyChanged() {
  for (Observer& observer : observers_) {
    observer.OnAiPanelChanged();
  }
}

void AiPanelController::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void AiPanelController::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

ai_agent::AgentService* AiPanelController::agent_service() {
  return agent_observation_.GetSource();
}

bool AiPanelController::ShowsAgentSection() {
  const Provider* const provider = GetProvider();
  return agent_service() && provider && provider->id == kClaudeProviderId;
}

void AiPanelController::CopyAgentCommand() {
  ai_agent::AgentService* const service = agent_service();
  if (!service ||
      service->state() != ai_agent::AgentService::State::kWaiting) {
    return;
  }
  ui::ScopedClipboardWriter(ui::ClipboardBuffer::kCopyPaste)
      .WriteText(base::UTF8ToUTF16(service->ConnectorCommand()));
  agent_command_copied_ = true;
  NotifyChanged();
}

void AiPanelController::OnAgentStateChanged() {
  const ai_agent::AgentService::State state = agent_service()->state();
  if (agent_state_ != state) {
    agent_state_ = state;
    agent_command_copied_ = false;
  }
  UpdateActionForAgent();
  NotifyChanged();
}

bool AiPanelController::ClaudeInChromeEnabled() {
  return IsClaudeInChromeEnabled(browser_->GetProfile());
}

void AiPanelController::InstallClaudeInChrome() {
  OpenInNewTab(ClaudeInChromeStoreUrl());
}

void AiPanelController::OpenClaudeInChrome() {
  if (!ClaudeInChromeEnabled() || browser_->IsDeleteScheduled()) {
    return;
  }
  claude_in_chrome_without_panel_ = false;
  if (ShowClaudeInChromeEntry()) {
    return;
  }
  if (RunClaudeInChromeAction()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&AiPanelController::CheckClaudeInChromeShown,
                       weak_ptr_factory_.GetWeakPtr()),
        kClaudeInChromeOpenWait);
    return;
  }
  ShowClaudeInChromeWithoutPanel();
}

bool AiPanelController::ShowClaudeInChromeEntry() {
  // The extension's entry is the active tab's, when it set a panel for that
  // tab, or the window's, when it has one for all tabs.
  const SidePanelEntry::Key key = ClaudeInChromeKey();
  tabs::TabInterface* const tab = browser_->GetActiveTabInterface();
  SidePanelRegistry* const tab_registry =
      tab ? SidePanelRegistry::From(tab) : nullptr;
  SidePanelRegistry* const window_registry = SidePanelRegistry::From(browser_);
  SidePanelUI* const side_panel = SidePanelUI::From(browser_);
  const bool has_entry =
      (tab_registry && tab_registry->GetEntryForKey(key)) ||
      (window_registry && window_registry->GetEntryForKey(key));
  if (!side_panel || !has_entry) {
    return false;
  }
  side_panel->Show(key);
  return true;
}

bool AiPanelController::RunClaudeInChromeAction() {
  Profile* const profile = browser_->GetProfile();
  const extensions::Extension* const extension =
      extensions::ExtensionRegistry::Get(profile)->enabled_extensions().GetByID(
          ClaudeInChromeId());
  tabs::TabInterface* const tab = browser_->GetActiveTabInterface();
  extensions::ExtensionActionRunner* const runner =
      tab ? extensions::ExtensionActionRunner::GetForWebContents(
                tab->GetContents())
          : nullptr;
  if (!extension || !runner ||
      !extensions::ExtensionActionManager::Get(profile)->GetExtensionAction(
          *extension)) {
    return false;
  }
  // As the toolbar button does for the user's click, which this button
  // stands for: the extension gets the current tab, as a click on its own
  // button would give it.
  switch (runner->RunAction(extension, /*grant_tab_permissions=*/true)) {
    case extensions::ExtensionAction::ShowAction::kNone:
      // The extension handles the click itself.
      return true;
    case extensions::ExtensionAction::ShowAction::kToggleSidePanel:
      return ShowClaudeInChromeEntry();
    case extensions::ExtensionAction::ShowAction::kShowPopup:
      // A popup hangs from the toolbar button; the user opens it there.
      return false;
  }
}

void AiPanelController::CheckClaudeInChromeShown() {
  SidePanelUI* const side_panel = SidePanelUI::From(browser_);
  if (browser_->IsDeleteScheduled() || !ClaudeInChromeEnabled() ||
      (side_panel && side_panel->IsSidePanelEntryShowing(ClaudeInChromeKey()))) {
    return;
  }
  ShowClaudeInChromeWithoutPanel();
}

void AiPanelController::ShowClaudeInChromeWithoutPanel() {
  claude_in_chrome_without_panel_ = true;
  NotifyChanged();
}

void AiPanelController::OnExtensionLoaded(
    content::BrowserContext* browser_context,
    const extensions::Extension* extension) {
  OnClaudeInChromeChanged(*extension);
}

void AiPanelController::OnExtensionUnloaded(
    content::BrowserContext* browser_context,
    const extensions::Extension* extension,
    extensions::UnloadedExtensionReason reason) {
  OnClaudeInChromeChanged(*extension);
}

void AiPanelController::OnShutdown(extensions::ExtensionRegistry* registry) {
  extension_registry_observation_.Reset();
}

void AiPanelController::OnClaudeInChromeChanged(
    const extensions::Extension& extension) {
  if (extension.id() != ClaudeInChromeId()) {
    return;
  }
  claude_in_chrome_without_panel_ = false;
  NotifyChanged();
}

void AiPanelController::UpdateActionForAgent() {
  ai_agent::AgentService* const service = agent_service();
  const bool active =
      service && service->state() == ai_agent::AgentService::State::kActive;
  action_->SetTooltipText(
      active ? l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_ACTIVE)
             : AiPanelTitle());
  action_->SetImage(ui::ImageModel::FromVectorIcon(
      AiPanelIcon(), active ? ui::kColorAccent : ui::kColorIcon));
}

void AiPanelController::OnBrowserDidClose(BrowserWindowInterface* browser) {
  // The provider page goes before the window does.
  active_tab_observer_->SetTab(nullptr);
  ResetProviderContents();
}

void AiPanelController::OnActiveTabChanged(BrowserWindowInterface* browser) {
  tabs::TabInterface* const tab = browser->GetActiveTabInterface();
  active_tab_observer_->SetTab(tab ? tab->GetContents() : nullptr);
  NotifyChanged();
}

content::WebContents* AiPanelController::OpenURLFromTab(
    content::WebContents* source,
    const content::OpenURLParams& params,
    base::OnceCallback<void(content::NavigationHandle&)>
        navigation_handle_callback) {
  const Provider* const provider = GetProvider();
  if (!provider || source != provider_contents_.get()) {
    return nullptr;
  }
  if (params.disposition == WindowOpenDisposition::CURRENT_TAB) {
    switch (DecideNavigation(*provider, params.url)) {
      case PanelNavigation::kStay: {
        base::WeakPtr<content::NavigationHandle> handle =
            source->GetController().LoadURLWithParams(
                content::NavigationController::LoadURLParams(params));
        if (handle && navigation_handle_callback) {
          std::move(navigation_handle_callback).Run(*handle);
        }
        return source;
      }
      case PanelNavigation::kOpenInTab:
        OpenInNewTab(params.url);
        return nullptr;
      case PanelNavigation::kRefuse:
        return nullptr;
    }
  }
  // Links the user opens in a new tab or window, from the page or its
  // context menu, open as they would from a tab; a pop-up becomes a tab.
  NavigateParams navigate(browser_, params.url, params.transition);
  navigate.FillNavigateParamsFromOpenURLParams(params);
  navigate.source_contents = nullptr;
  if (navigate.disposition == WindowOpenDisposition::NEW_POPUP ||
      navigate.disposition == WindowOpenDisposition::CURRENT_TAB) {
    navigate.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
  }
  base::WeakPtr<content::NavigationHandle> handle = Navigate(&navigate);
  if (handle && navigation_handle_callback) {
    std::move(navigation_handle_callback).Run(*handle);
  }
  return navigate.navigated_or_inserted_contents.get();
}

content::WebContents* AiPanelController::AddNewContents(
    content::WebContents* source,
    std::unique_ptr<content::WebContents> new_contents,
    const GURL& target_url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& window_features,
    bool user_gesture,
    bool* was_blocked) {
  const Provider* const provider = GetProvider();
  if (!provider || source != provider_contents_.get() ||
      browser_->IsDeleteScheduled()) {
    return nullptr;
  }
  // As a tab's pop-up blocker does: no new window without a click.
  if (!user_gesture) {
    if (was_blocked) {
      *was_blocked = true;
    }
    return nullptr;
  }
  const WindowOpenDisposition where =
      DecideNewWindow(*provider, target_url, disposition) == NewWindow::kPopup
          ? WindowOpenDisposition::NEW_POPUP
          : WindowOpenDisposition::NEW_FOREGROUND_TAB;
  // As chrome::AddWebContents() does, which is in a target that depends on
  // this one.
  NavigateParams params(browser_.get(), std::move(new_contents));
  params.source_contents = source;
  params.url = target_url;
  params.disposition = where;
  params.window_features = window_features;
  params.window_action = NavigateParams::WindowAction::kShowWindow;
  params.user_gesture = true;
  params.original_user_gesture = true;
  Navigate(&params);
  return params.navigated_or_inserted_contents.get();
}

bool AiPanelController::HandleKeyboardEvent(
    content::WebContents* source,
    const input::NativeWebKeyboardEvent& event) {
  // The browser's shortcuts work while the panel has focus, as Lens's
  // panel does.
  views::Widget* const widget =
      views::Widget::GetWidgetForNativeView(source->GetNativeView());
  return widget && unhandled_keyboard_event_handler_.HandleKeyboardEvent(
                       event, widget->GetFocusManager());
}

content::JavaScriptDialogManager* AiPanelController::GetJavaScriptDialogManager(
    content::WebContents* source) {
  return javascript_dialogs::AppModalDialogManager::GetInstance();
}

void AiPanelController::RunFileChooser(
    content::RenderFrameHost* render_frame_host,
    scoped_refptr<content::FileSelectListener> listener,
    const blink::mojom::FileChooserParams& params) {
  FileSelectHelper::RunFileChooser(render_frame_host, std::move(listener),
                                   params);
}

void AiPanelController::RequestMediaAccessPermission(
    content::WebContents* web_contents,
    const content::MediaStreamRequest& request,
    content::MediaResponseCallback callback) {
  // Refused without a prompt, which would point at the tab's address bar
  // (design D5). The page works in a tab: "Mở trong tab".
  std::move(callback).Run(
      blink::mojom::StreamDevicesSet(),
      blink::mojom::MediaStreamRequestResult::PERMISSION_DENIED,
      /*ui=*/nullptr);
  SetNotice(Notice::kDeviceRefused);
}

bool AiPanelController::CheckMediaAccessPermission(
    content::RenderFrameHost* render_frame_host,
    const url::Origin& security_origin,
    blink::mojom::MediaStreamType type) {
  return false;
}

void AiPanelController::CloseContents(content::WebContents* source) {
  // The page cannot close the panel's page; the user closes the panel.
}

void AiPanelController::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (!navigation_handle->IsInPrimaryMainFrame() ||
      !navigation_handle->HasCommitted()) {
    return;
  }
  if (focus_after_navigation_ && IsShowing() && provider_contents_) {
    focus_after_navigation_ = false;
    provider_contents_->Focus();
  }
  // The header shows the page's host.
  NotifyChanged();
}

}  // namespace vietbrowser::ai_panel
