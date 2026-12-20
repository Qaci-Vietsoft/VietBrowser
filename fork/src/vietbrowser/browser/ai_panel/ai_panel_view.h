// The Tiện ích AI panel's content (add-ai-side-panel, design D2): native
// views that the provider's page cannot draw over or cover, above the
// provider's page.
//
//   +--------------------------------------------+
//   | [Claude v]  claude.ai        [Mở trong tab] |  header
//   | notice / consent request                     |
//   | the agent, with Claude chosen (add-ai-agent):|
//   |   "Claude in Chrome: ..." and                |
//   |   [Cài Claude in Chrome], or only            |
//   |   [Mở Claude in Chrome] (design D13)         |
//   |   > Dành cho nhà phát triển: Claude Code     |
//   |     (open: off [Bật] / the command           |
//   |     [Sao chép] / asking / the allowed sites  |
//   |     [Dừng]; open by itself while on)         |
//   |--------------------------------------------|
//   | the provider's page (views::WebView)         |
//   +--------------------------------------------+
//
// The panel has no "Tóm tắt trang này" button since the owner's review of
// 2026-12-21 (add-ai-side-panel task 3.6, add-ai-agent task 5.4).
//
// Before a provider is chosen, the provider list takes the place of all of
// it. Chromium's side panel header above it gives the title, the pin button
// and the close button.

#ifndef VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_VIEW_H_
#define VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_VIEW_H_

#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"
#include "vietbrowser/browser/ai_panel/ai_panel_controller.h"

namespace views {
class Checkbox;
class Combobox;
class Label;
class LabelButton;
class MdTextButton;
class Textfield;
class WebView;
}  // namespace views

namespace vietbrowser::ai_panel {

class AiPanelView : public views::View, public AiPanelController::Observer {
  METADATA_HEADER(AiPanelView, views::View)

 public:
  explicit AiPanelView(AiPanelController* controller);
  AiPanelView(const AiPanelView&) = delete;
  AiPanelView& operator=(const AiPanelView&) = delete;
  ~AiPanelView() override;

  // AiPanelController::Observer:
  void OnAiPanelChanged() override;

  // The views, for tests.
  views::View* chooser() { return chooser_; }
  // The provider list's buttons, in the list's order; the development
  // summary's last, when it is offered.
  const std::vector<raw_ptr<views::MdTextButton>>& chooser_buttons() {
    return chooser_buttons_;
  }
  views::View* header() { return header_; }
  views::Combobox* provider_menu() { return provider_menu_; }
  views::Label* host() { return host_; }
  views::MdTextButton* open_in_tab() { return open_in_tab_; }
  views::Label* notice() { return notice_; }
  views::View* consent() { return consent_; }
  views::Label* consent_title() { return consent_title_; }
  views::Label* consent_body() { return consent_body_; }
  views::Checkbox* consent_remember() { return consent_remember_; }
  views::MdTextButton* consent_agree() { return consent_agree_; }
  views::MdTextButton* consent_decline() { return consent_decline_; }
  views::WebView* web_view() { return web_view_; }
  views::View* agent() { return agent_; }
  views::View* claude_in_chrome() { return claude_in_chrome_; }
  views::Label* claude_in_chrome_note() { return claude_in_chrome_note_; }
  views::MdTextButton* claude_in_chrome_install() {
    return claude_in_chrome_install_;
  }
  views::MdTextButton* claude_in_chrome_open() {
    return claude_in_chrome_open_;
  }
  views::Label* claude_in_chrome_without_panel() {
    return claude_in_chrome_without_panel_;
  }
  // The developers' line, which opens what is under it.
  views::LabelButton* agent_developers() { return agent_developers_; }
  views::View* agent_developers_body() { return agent_developers_body_; }
  views::Label* agent_status() { return agent_status_; }
  views::MdTextButton* agent_turn_on() { return agent_turn_on_; }
  views::Textfield* agent_command() { return agent_command_; }
  views::MdTextButton* agent_copy() { return agent_copy_; }
  views::Label* agent_sites() { return agent_sites_; }
  views::MdTextButton* agent_stop() { return agent_stop_; }

 private:
  void BuildChooser();
  void BuildHeader();
  void BuildConsent();
  void BuildAgent();
  void BuildClaudeInChrome();
  void UpdateAgent();
  bool DevelopersOpen() const {
    return developers_open_.value_or(agent_was_on_);
  }
  void Update();
  void OnProviderMenuChanged();

  base::WeakPtr<AiPanelController> controller_;
  // The ids of the provider menu's items, in its order.
  std::vector<std::string> menu_ids_;

  raw_ptr<views::View> chooser_ = nullptr;
  std::vector<raw_ptr<views::MdTextButton>> chooser_buttons_;
  raw_ptr<views::View> header_ = nullptr;
  raw_ptr<views::Combobox> provider_menu_ = nullptr;
  raw_ptr<views::Label> host_ = nullptr;
  raw_ptr<views::MdTextButton> open_in_tab_ = nullptr;
  raw_ptr<views::Label> notice_ = nullptr;
  raw_ptr<views::View> consent_ = nullptr;
  raw_ptr<views::Label> consent_title_ = nullptr;
  raw_ptr<views::Label> consent_body_ = nullptr;
  raw_ptr<views::Checkbox> consent_remember_ = nullptr;
  raw_ptr<views::MdTextButton> consent_agree_ = nullptr;
  raw_ptr<views::MdTextButton> consent_decline_ = nullptr;
  raw_ptr<views::WebView> web_view_ = nullptr;
  raw_ptr<views::View> agent_ = nullptr;
  raw_ptr<views::View> claude_in_chrome_ = nullptr;
  raw_ptr<views::Label> claude_in_chrome_note_ = nullptr;
  raw_ptr<views::MdTextButton> claude_in_chrome_install_ = nullptr;
  raw_ptr<views::MdTextButton> claude_in_chrome_open_ = nullptr;
  raw_ptr<views::Label> claude_in_chrome_without_panel_ = nullptr;
  raw_ptr<views::LabelButton> agent_developers_ = nullptr;
  raw_ptr<views::View> agent_developers_body_ = nullptr;
  // The user's choice for the developers' line since the setting last went
  // on or off; without one, the line is open while the setting is on.
  std::optional<bool> developers_open_;
  bool agent_was_on_ = false;
  raw_ptr<views::Label> agent_status_ = nullptr;
  raw_ptr<views::MdTextButton> agent_turn_on_ = nullptr;
  raw_ptr<views::View> agent_command_row_ = nullptr;
  raw_ptr<views::Textfield> agent_command_ = nullptr;
  raw_ptr<views::MdTextButton> agent_copy_ = nullptr;
  raw_ptr<views::Label> agent_sites_ = nullptr;
  raw_ptr<views::MdTextButton> agent_stop_ = nullptr;
};

}  // namespace vietbrowser::ai_panel

#endif  // VIETBROWSER_BROWSER_AI_PANEL_AI_PANEL_VIEW_H_
