// The bar of an agent tab (add-ai-agent, design D9). See agent_bar.h.

#include "vietbrowser/browser/ai_agent/agent_bar.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/infobars/confirm_infobar_creator.h"
#include "components/infobars/content/content_infobar_manager.h"
#include "components/infobars/core/confirm_infobar_delegate.h"
#include "components/infobars/core/infobar.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/l10n/l10n_util.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/frame/vector_icons.h"

namespace vietbrowser::ai_agent {

namespace {

class AgentBarDelegate : public ConfirmInfoBarDelegate {
 public:
  AgentBarDelegate(std::u16string hand_over_message,
                   AgentBarCallbacks callbacks)
      : hand_over_message_(std::move(hand_over_message)),
        callbacks_(std::move(callbacks)) {}
  AgentBarDelegate(const AgentBarDelegate&) = delete;
  AgentBarDelegate& operator=(const AgentBarDelegate&) = delete;
  ~AgentBarDelegate() override = default;

  bool hand_over() const { return !hand_over_message_.empty(); }

  // ConfirmInfoBarDelegate:
  InfoBarIdentifier GetIdentifier() const override {
    return VIETBROWSER_AI_AGENT_INFOBAR_DELEGATE;
  }
  const gfx::VectorIcon& GetVectorIcon() const override {
    return kVietbrowserFrameAiPanelIcon;
  }
  std::u16string GetMessageText() const override {
    return hand_over() ? l10n_util::GetStringFUTF16(
                             IDS_VIETBROWSER_AI_AGENT_HAND_OVER_BAR,
                             hand_over_message_)
                       : l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_BAR);
  }
  gfx::ElideBehavior GetMessageElideBehavior() const override {
    return gfx::ELIDE_TAIL;
  }
  int GetButtons() const override {
    return hand_over() ? (BUTTON_OK | BUTTON_CANCEL) : BUTTON_OK;
  }
  std::u16string GetButtonLabel(InfoBarButton button) const override {
    if (button == BUTTON_OK && hand_over()) {
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_CONTINUE);
    }
    return l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_STOP);
  }
  std::optional<ui::ButtonStyle> GetButtonStyle(
      InfoBarButton button) const override {
    // "Dừng" stands out in the usual bar; during a hand-over "Tiếp tục" is
    // the expected answer.
    return button == BUTTON_OK ? ui::ButtonStyle::kProminent
                               : ui::ButtonStyle::kDefault;
  }
  bool Accept() override {
    Post(hand_over() ? callbacks_.resume : callbacks_.stop);
    return false;
  }
  bool Cancel() override {
    Post(callbacks_.stop);
    return false;
  }
  bool IsCloseable() const override { return false; }
  bool ShouldExpire(const NavigationDetails& details) const override {
    return false;
  }

 private:
  // The callbacks remove bars, this one too: not from inside its button.
  static void Post(const base::RepeatingClosure& callback) {
    if (callback) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                               callback);
    }
  }

  const std::u16string hand_over_message_;
  const AgentBarCallbacks callbacks_;
};

infobars::InfoBar* FindBar(infobars::ContentInfoBarManager& manager) {
  for (infobars::InfoBar* infobar : manager.infobars()) {
    if (infobar->delegate()->GetIdentifier() ==
        infobars::InfoBarDelegate::VIETBROWSER_AI_AGENT_INFOBAR_DELEGATE) {
      return infobar;
    }
  }
  return nullptr;
}

}  // namespace

AgentBarCallbacks::AgentBarCallbacks() = default;
AgentBarCallbacks::AgentBarCallbacks(const AgentBarCallbacks&) = default;
AgentBarCallbacks& AgentBarCallbacks::operator=(const AgentBarCallbacks&) =
    default;
AgentBarCallbacks::~AgentBarCallbacks() = default;

void ShowAgentBar(content::WebContents& tab,
                  const std::u16string& hand_over_message,
                  const AgentBarCallbacks& callbacks) {
  auto* manager = infobars::ContentInfoBarManager::FromWebContents(&tab);
  if (!manager) {
    return;
  }
  std::unique_ptr<infobars::InfoBar> bar = CreateConfirmInfoBar(
      std::make_unique<AgentBarDelegate>(hand_over_message, callbacks));
  if (infobars::InfoBar* old = FindBar(*manager)) {
    manager->ReplaceInfoBar(old, std::move(bar));
  } else {
    manager->AddInfoBar(std::move(bar));
  }
}

void RemoveAgentBar(content::WebContents& tab) {
  auto* manager = infobars::ContentInfoBarManager::FromWebContents(&tab);
  if (!manager) {
    return;
  }
  if (infobars::InfoBar* bar = FindBar(*manager)) {
    manager->RemoveInfoBar(bar);
  }
}

bool HasAgentBar(content::WebContents& tab) {
  auto* manager = infobars::ContentInfoBarManager::FromWebContents(&tab);
  return manager && FindBar(*manager);
}

std::u16string AgentBarMessageForTesting(content::WebContents& tab) {
  auto* manager = infobars::ContentInfoBarManager::FromWebContents(&tab);
  infobars::InfoBar* bar = manager ? FindBar(*manager) : nullptr;
  return bar ? bar->delegate()->AsConfirmInfoBarDelegate()->GetMessageText()
             : std::u16string();
}

}  // namespace vietbrowser::ai_agent
