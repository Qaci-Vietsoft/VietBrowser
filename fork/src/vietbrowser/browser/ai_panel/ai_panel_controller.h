// The Tiện ích AI panel of one browser window (add-ai-side-panel, design D2
// to D8).

#ifndef VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_CONTROLLER_H_
#define VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_CONTROLLER_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/scoped_observation.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/browser/web_contents_observer.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "ui/views/controls/webview/unhandled_keyboard_event_handler.h"
#include "vietbrowser/browser/ai_agent/agent_service.h"
#include "vietbrowser/browser/ai_panel/prompt.h"

class BrowserWindowInterface;
class PrefService;

namespace actions {
class ActionItem;
}  // namespace actions

namespace vietbrowser::ai_panel {

struct Provider;

// The id of the development summary in the provider list (design D9). It
// is not a provider: choosing it opens the page summary of the current tab.
inline constexpr char kDevelopmentSummaryId[] = "vietbrowser";

// The id of Claude in the provider list: with it chosen, the panel shows the
// agent's section (add-ai-agent, design D9).
inline constexpr char kClaudeProviderId[] = "claude";

// The panel's state, owned by the window's Tiện ích AI action:
// - the chosen provider (a profile preference) and the one provider page of
//   the window, kept while the window is open so that closing and reopening
//   the panel shows the same conversation (design D8);
// - the delegate of that page: where it may go (design D3), what it may use
//   (design D5);
// - the quick actions, with the consent they need (design D6, D7).
// - the agent's state (add-ai-agent, design D9): the button's tooltip and
//   icon while Claude controls the browser, and the panel's agent section;
// - Claude in Chrome, Anthropic's extension, at the start of that section
//   (add-ai-agent, design D13): whether it is installed and on, and the
//   buttons that install it from the store or open its side panel.
// The panel's view (ai_panel_view.h) shows it and follows its changes.
class AiPanelController : public content::WebContentsDelegate,
                          public content::WebContentsObserver,
                          public ai_agent::AgentService::Observer,
                          public extensions::ExtensionRegistryObserver {
 public:
  // Why "Hỏi Tiện ích AI" is unavailable for the current tab, or
  // kAvailable. The context menu then does not offer it.
  enum class QuickActions {
    kAvailable,
    kNotWebPage,
    kErrorOrWarningPage,
    kPasswordField,
  };

  // A one-line message under the panel's controls, after "Hỏi Tiện ích AI"
  // or a request the panel refused.
  enum class Notice {
    kNone,
    // The page was too long: only its beginning was sent.
    kTextCut,
    // The provider has no prompt address: the prompt is on the clipboard.
    kCopied,
    // The page asked for the camera, the microphone or another device.
    kDeviceRefused,
    // "Hỏi Tiện ích AI" before any provider was chosen.
    kChooseProviderFirst,
  };

  // A send that waits for the user's consent (design D7).
  struct PendingSend {
    PendingSend();
    PendingSend(PendingSend&&);
    PendingSend& operator=(PendingSend&&);
    ~PendingSend();

    std::string provider_id;
    BuiltPrompt prompt;
  };

  class Observer : public base::CheckedObserver {
   public:
    // The provider, its page, the notice, the pending consent or the
    // quick actions' availability changed.
    virtual void OnAiPanelChanged() = 0;
  };

  AiPanelController(BrowserWindowInterface* browser,
                    actions::ActionItem* action);
  AiPanelController(const AiPanelController&) = delete;
  AiPanelController& operator=(const AiPanelController&) = delete;
  ~AiPanelController() override;

  // The controller of `browser`'s window; null in windows without the
  // action (incognito, guest, pop-up and app windows, or the feature off).
  static AiPanelController* From(BrowserWindowInterface* browser);
  // The controller whose provider page is `contents`, or null.
  static AiPanelController* FromProviderContents(
      content::WebContents* contents);

  BrowserWindowInterface* browser() { return browser_; }
  base::WeakPtr<AiPanelController> GetWeakPtr() {
    return weak_ptr_factory_.GetWeakPtr();
  }

  // The side panel. Toggle() is the button's and the app menu's command.
  void Toggle();
  void Show();
  bool IsShowing();

  // The chosen provider, or null before the user chose one.
  const Provider* GetProvider();
  // The user chose a provider in the panel. kDevelopmentSummaryId opens the
  // current tab's page summary and changes nothing else.
  void ChooseProvider(std::string_view id);
  // Whether the provider list offers the development summary: a build with
  // a gateway address (add-ai-page-summary).
  static bool OffersDevelopmentSummary();

  // The provider page, made and loaded on its first use. Null before a
  // provider is chosen. Only the panel's view calls it, when it is shown, so
  // that nothing connects before the user opens the panel (design D8).
  content::WebContents* GetOrCreateProviderContents();
  content::WebContents* provider_contents() { return provider_contents_.get(); }

  // "Mở trong tab": the provider page's address in a new tab.
  void OpenInTab();

  // "Hỏi Tiện ích AI" (design D6). The panel is shown first. Since task
  // 3.6 the panel has no button that sends the whole page.
  QuickActions GetQuickActions();
  void AskAboutSelection(content::WebContents& tab,
                         const std::u16string& selection);

  // The consent request (design D7).
  const std::optional<PendingSend>& pending_send() const {
    return pending_send_;
  }
  void Agree(bool remember);
  void Decline();

  Notice notice() const { return notice_; }

  // The agent of the window's profile (add-ai-agent), or null where it is
  // not offered. The panel shows its section with Claude chosen.
  ai_agent::AgentService* agent_service();
  bool ShowsAgentSection();
  // "Sao chép": the command that adds the connector to Claude Code, on the
  // clipboard. agent_command_copied() is true until the agent's state
  // changes.
  void CopyAgentCommand();
  bool agent_command_copied() const { return agent_command_copied_; }

  // Claude in Chrome (design D13), in the agent's section.
  // Whether it is installed and turned on in the window's profile.
  bool ClaudeInChromeEnabled();
  // "Cài Claude in Chrome": its page of the Chrome Web Store in a new
  // foreground tab. The store and the browser's own install dialog do the
  // rest.
  void InstallClaudeInChrome();
  // "Mở Claude in Chrome": its entry in the side panel, in place of this
  // panel. Without an entry, what a click on its toolbar button does: Claude
  // in Chrome sets its panel for the tab then, and opens it. If no panel of
  // it is shown a moment later, or it has a popup instead,
  // claude_in_chrome_without_panel() becomes true and the panel says to open
  // it from the toolbar, until the extension is installed, turned on, off or
  // removed again.
  void OpenClaudeInChrome();
  bool claude_in_chrome_without_panel() const {
    return claude_in_chrome_without_panel_;
  }

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  // Opens `url` in a new foreground tab of the window: the panel page's
  // navigation throttle calls it for addresses outside the provider's.
  void OpenInNewTab(const GURL& url);

  // content::WebContentsDelegate:
  content::WebContents* OpenURLFromTab(
      content::WebContents* source,
      const content::OpenURLParams& params,
      base::OnceCallback<void(content::NavigationHandle&)>
          navigation_handle_callback) override;
  content::WebContents* AddNewContents(
      content::WebContents* source,
      std::unique_ptr<content::WebContents> new_contents,
      const GURL& target_url,
      WindowOpenDisposition disposition,
      const blink::mojom::WindowFeatures& window_features,
      bool user_gesture,
      bool* was_blocked) override;
  bool HandleKeyboardEvent(content::WebContents* source,
                           const input::NativeWebKeyboardEvent& event) override;
  content::JavaScriptDialogManager* GetJavaScriptDialogManager(
      content::WebContents* source) override;
  void RunFileChooser(content::RenderFrameHost* render_frame_host,
                      scoped_refptr<content::FileSelectListener> listener,
                      const blink::mojom::FileChooserParams& params) override;
  void RequestMediaAccessPermission(
      content::WebContents* web_contents,
      const content::MediaStreamRequest& request,
      content::MediaResponseCallback callback) override;
  bool CheckMediaAccessPermission(content::RenderFrameHost* render_frame_host,
                                  const url::Origin& security_origin,
                                  blink::mojom::MediaStreamType type) override;
  void CloseContents(content::WebContents* source) override;

  // content::WebContentsObserver (the provider page):
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;

  // ai_agent::AgentService::Observer:
  void OnAgentStateChanged() override;

  // extensions::ExtensionRegistryObserver: Claude in Chrome installed or
  // turned on (loaded), turned off, blocked or removed (unloaded).
  void OnExtensionLoaded(content::BrowserContext* browser_context,
                         const extensions::Extension* extension) override;
  void OnExtensionUnloaded(content::BrowserContext* browser_context,
                           const extensions::Extension* extension,
                           extensions::UnloadedExtensionReason reason) override;
  void OnShutdown(extensions::ExtensionRegistry* registry) override;

 private:
  class ActiveTabObserver;

  PrefService& prefs();
  void NotifyChanged();
  void SetNotice(Notice notice);
  void ResetProviderContents();
  void OnBrowserDidClose(BrowserWindowInterface* browser);
  void OnActiveTabChanged(BrowserWindowInterface* browser);
  // Claude in Chrome was loaded or unloaded.
  void OnClaudeInChromeChanged(const extensions::Extension& extension);
  // Shows the extension's side panel entry, the active tab's or the
  // window's; false when it has none.
  bool ShowClaudeInChromeEntry();
  // Runs the extension's action as its toolbar button does; false when that
  // cannot open a side panel (no action, or a popup).
  bool RunClaudeInChromeAction();
  // A moment after its action ran: the text, if its panel is not shown.
  void CheckClaudeInChromeShown();
  void ShowClaudeInChromeWithoutPanel();
  // The button's tooltip and icon: "Claude đang điều khiển trình duyệt" and
  // the accent colour while a session is active (design D9).
  void UpdateActionForAgent();

  // Asks for consent, or sends when the provider has it.
  void SendOrAsk(PendingSend send);
  void Send(const PendingSend& send);
  PromptWords SelectionWords();

  const raw_ptr<BrowserWindowInterface> browser_;
  // The action that owns this controller.
  const raw_ptr<actions::ActionItem> action_;

  std::unique_ptr<content::WebContents> provider_contents_;
  // The provider `provider_contents_` shows.
  std::string provider_contents_id_;
  // Moves focus into the provider page when its next navigation commits:
  // after the user chose a provider or sent a prompt.
  bool focus_after_navigation_ = false;

  std::optional<PendingSend> pending_send_;
  Notice notice_ = Notice::kNone;
  bool agent_command_copied_ = false;
  bool claude_in_chrome_without_panel_ = false;
  std::optional<ai_agent::AgentService::State> agent_state_;

  std::unique_ptr<ActiveTabObserver> active_tab_observer_;
  views::UnhandledKeyboardEventHandler unhandled_keyboard_event_handler_;
  base::CallbackListSubscription browser_did_close_subscription_;
  base::CallbackListSubscription active_tab_subscription_;
  base::ObserverList<Observer> observers_;
  base::ScopedObservation<ai_agent::AgentService,
                          ai_agent::AgentService::Observer>
      agent_observation_{this};
  base::ScopedObservation<extensions::ExtensionRegistry,
                          extensions::ExtensionRegistryObserver>
      extension_registry_observation_{this};
  base::WeakPtrFactory<AiPanelController> weak_ptr_factory_{this};
};

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_CONTROLLER_H_
