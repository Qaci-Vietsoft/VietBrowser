// The Tiện ích AI panel's content (add-ai-side-panel, design D2). See
// ai_panel_view.h.

#include "vietbrowser/browser/ai_panel/ai_panel_view.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "content/public/browser/web_contents.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/simple_combobox_model.h"
#include "ui/base/ui_base_types.h"
#include "ui/color/color_id.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/range/range.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/checkbox.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/combobox/combobox.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/style/typography.h"
#include "ui/views/view_class_properties.h"
#include "url/gurl.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_agent/agent_service.h"
#include "vietbrowser/browser/ai_panel/provider_list.h"

namespace vietbrowser::ai_panel {

namespace {

constexpr int kPadding = 12;
constexpr int kSpacing = 8;

std::unique_ptr<views::View> Column(int padding, int spacing) {
  auto column = std::make_unique<views::View>();
  auto* layout = column->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(padding), spacing));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);
  return column;
}

std::unique_ptr<views::View> Row() {
  auto row = std::make_unique<views::View>();
  auto* layout = row->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), kSpacing));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);
  return row;
}

std::unique_ptr<views::Label> TextLabel(
    int style = views::style::STYLE_PRIMARY) {
  auto label = std::make_unique<views::Label>(
      std::u16string(), views::style::CONTEXT_LABEL, style);
  label->SetMultiLine(true);
  label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  return label;
}

std::u16string NameOf(const std::string& provider_id) {
  const Provider* provider = FindProvider(provider_id);
  return provider ? base::UTF8ToUTF16(provider->name) : std::u16string();
}

std::u16string ReasonText(AiPanelController::QuickActions state) {
  switch (state) {
    case AiPanelController::QuickActions::kAvailable:
      return std::u16string();
    case AiPanelController::QuickActions::kNotWebPage:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_PANEL_UNAVAILABLE_NOT_WEB_PAGE);
    case AiPanelController::QuickActions::kErrorOrWarningPage:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_PANEL_UNAVAILABLE_ERROR_PAGE);
    case AiPanelController::QuickActions::kPasswordField:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_PANEL_UNAVAILABLE_PASSWORD);
  }
}

std::u16string NoticeText(AiPanelController::Notice notice,
                          const Provider* provider) {
  const std::u16string name =
      provider ? base::UTF8ToUTF16(provider->name) : std::u16string();
  switch (notice) {
    case AiPanelController::Notice::kNone:
      return std::u16string();
    case AiPanelController::Notice::kTextCut:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_NOTICE_CUT);
    case AiPanelController::Notice::kCopied:
      return l10n_util::GetStringFUTF16(IDS_VIETBROWSER_AI_PANEL_NOTICE_COPIED,
                                        name);
    case AiPanelController::Notice::kDeviceRefused:
      return l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_NOTICE_DEVICE);
    case AiPanelController::Notice::kChooseProviderFirst:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_PANEL_NOTICE_CHOOSE_FIRST);
    case AiPanelController::Notice::kPageUnreadable:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_PANEL_NOTICE_UNREADABLE);
    case AiPanelController::Notice::kPasswordField:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_PANEL_UNAVAILABLE_PASSWORD);
  }
}

}  // namespace

AiPanelView::AiPanelView(AiPanelController* controller)
    : controller_(controller->GetWeakPtr()) {
  auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);

  BuildChooser();
  BuildHeader();
  BuildAgent();

  notice_ = AddChildView(TextLabel());
  notice_->SetProperty(views::kMarginsKey, gfx::Insets::VH(0, kPadding));

  BuildConsent();

  auto web_view =
      std::make_unique<views::WebView>(controller->browser()->GetProfile());
  web_view->set_allow_accelerators(true);
  web_view_ = AddChildView(std::move(web_view));
  layout->SetFlexForView(web_view_, 1);

  controller->AddObserver(this);
  Update();
}

AiPanelView::~AiPanelView() {
  if (controller_) {
    controller_->RemoveObserver(this);
  }
}

void AiPanelView::BuildChooser() {
  chooser_ = AddChildView(Column(kPadding * 2, kSpacing));

  auto heading = TextLabel(views::style::STYLE_EMPHASIZED);
  heading->SetText(
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_CHOOSE_HEADING));
  heading->GetViewAccessibility().SetRole(ax::mojom::Role::kHeading);
  chooser_->AddChildView(std::move(heading));

  auto note = TextLabel(views::style::STYLE_SECONDARY);
  note->SetText(
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_CHOOSE_NOTE));
  chooser_->AddChildView(std::move(note));

  const std::string& locale = g_browser_process->GetApplicationLocale();
  auto add_choice = [this](const std::string& id, const std::u16string& name,
                           const std::u16string& line) {
    auto choice = Column(0, 2);
    auto button = std::make_unique<views::MdTextButton>(
        base::BindRepeating(
            [](base::WeakPtr<AiPanelController> controller,
               const std::string& id) {
              if (controller) {
                controller->ChooseProvider(id);
              }
            },
            controller_, id),
        name);
    button->SetStyle(ui::ButtonStyle::kTonal);
    button->GetViewAccessibility().SetName(name + u", " + line);
    chooser_buttons_.push_back(choice->AddChildView(std::move(button)));
    auto description = TextLabel(views::style::STYLE_SECONDARY);
    description->SetText(line);
    choice->AddChildView(std::move(description));
    chooser_->AddChildView(std::move(choice));
  };
  for (const Provider& provider : Providers()) {
    add_choice(provider.id, base::UTF8ToUTF16(provider.name),
               base::UTF8ToUTF16(provider.LineFor(locale)));
  }
  if (AiPanelController::OffersDevelopmentSummary()) {
    add_choice(
        kDevelopmentSummaryId,
        l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_DEV_SUMMARY),
        l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_DEV_SUMMARY_LINE));
  }
}

void AiPanelView::BuildHeader() {
  header_ = AddChildView(Column(kPadding, kSpacing));

  auto first = Row();
  std::vector<ui::SimpleComboboxModel::Item> items;
  for (const Provider& provider : Providers()) {
    items.emplace_back(base::UTF8ToUTF16(provider.name));
    menu_ids_.push_back(provider.id);
  }
  if (AiPanelController::OffersDevelopmentSummary()) {
    items.emplace_back(
        l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_DEV_SUMMARY));
    menu_ids_.push_back(kDevelopmentSummaryId);
  }
  auto menu = std::make_unique<views::Combobox>(
      std::make_unique<ui::SimpleComboboxModel>(std::move(items)));
  menu->GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_PROVIDER_MENU));
  menu->SetCallback(base::BindRepeating(&AiPanelView::OnProviderMenuChanged,
                                        base::Unretained(this)));
  provider_menu_ = first->AddChildView(std::move(menu));

  auto host = std::make_unique<views::Label>(std::u16string(),
                                             views::style::CONTEXT_LABEL,
                                             views::style::STYLE_SECONDARY);
  host->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  host->SetElideBehavior(gfx::ELIDE_HEAD);
  host_ = first->AddChildView(std::move(host));
  static_cast<views::BoxLayout*>(first->GetLayoutManager())
      ->SetFlexForView(host_, 1);

  open_in_tab_ = first->AddChildView(std::make_unique<views::MdTextButton>(
      base::BindRepeating(
          [](base::WeakPtr<AiPanelController> controller) {
            if (controller) {
              controller->OpenInTab();
            }
          },
          controller_),
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_OPEN_IN_TAB)));
  header_->AddChildView(std::move(first));

  auto second = Row();
  summarize_ = second->AddChildView(std::make_unique<views::MdTextButton>(
      base::BindRepeating(
          [](base::WeakPtr<AiPanelController> controller) {
            if (controller) {
              controller->SummarizeCurrentTab();
            }
          },
          controller_),
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_SUMMARIZE)));
  summarize_->SetStyle(ui::ButtonStyle::kTonal);
  auto reason = TextLabel(views::style::STYLE_SECONDARY);
  unavailable_reason_ = second->AddChildView(std::move(reason));
  static_cast<views::BoxLayout*>(second->GetLayoutManager())
      ->SetFlexForView(unavailable_reason_, 1);
  header_->AddChildView(std::move(second));
}

void AiPanelView::BuildConsent() {
  consent_ = AddChildView(Column(kPadding, kSpacing));
  consent_->SetVisible(false);
  consent_title_ =
      consent_->AddChildView(TextLabel(views::style::STYLE_EMPHASIZED));
  consent_body_ = consent_->AddChildView(TextLabel());
  consent_remember_ =
      consent_->AddChildView(std::make_unique<views::Checkbox>());

  auto buttons = Row();
  consent_agree_ = buttons->AddChildView(std::make_unique<views::MdTextButton>(
      base::BindRepeating(
          [](AiPanelView* view) {
            if (view->controller_) {
              view->controller_->Agree(view->consent_remember_->GetChecked());
            }
          },
          base::Unretained(this)),
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_CONSENT_AGREE)));
  consent_agree_->SetStyle(ui::ButtonStyle::kProminent);
  consent_decline_ =
      buttons->AddChildView(std::make_unique<views::MdTextButton>(
          base::BindRepeating(
              [](base::WeakPtr<AiPanelController> controller) {
                if (controller) {
                  controller->Decline();
                }
              },
              controller_),
          l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_PANEL_CONSENT_DECLINE)));
  consent_->AddChildView(std::move(buttons));
}

void AiPanelView::BuildAgent() {
  agent_ = AddChildView(Column(kPadding, kSpacing));
  agent_->SetVisible(false);

  auto heading = TextLabel(views::style::STYLE_EMPHASIZED);
  heading->SetText(l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_SETTING));
  heading->GetViewAccessibility().SetRole(ax::mojom::Role::kHeading);
  agent_->AddChildView(std::move(heading));

  agent_status_ = agent_->AddChildView(TextLabel());

  // Off: "Bật" turns the setting on.
  agent_turn_on_ = agent_->AddChildView(std::make_unique<views::MdTextButton>(
      base::BindRepeating(
          [](base::WeakPtr<AiPanelController> controller) {
            if (controller && controller->agent_service()) {
              controller->agent_service()->SetEnabled(true);
            }
          },
          controller_),
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_PANEL_TURN_ON)));
  agent_turn_on_->SetStyle(ui::ButtonStyle::kTonal);

  // Waiting: the command, which the keyboard can reach and select, and
  // "Sao chép".
  auto command_row = Row();
  auto command = std::make_unique<views::Textfield>();
  command->SetReadOnly(true);
  // A read-only field draws its text in the disabled style, too faint to
  // read; this text is to be read and copied.
  command->SetTextColorId(ui::kColorTextfieldForeground);
  command->GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_PANEL_COMMAND_NAME));
  agent_command_ = command_row->AddChildView(std::move(command));
  static_cast<views::BoxLayout*>(command_row->GetLayoutManager())
      ->SetFlexForView(agent_command_, 1);
  agent_copy_ = command_row->AddChildView(std::make_unique<views::MdTextButton>(
      base::BindRepeating(
          [](base::WeakPtr<AiPanelController> controller) {
            if (controller) {
              controller->CopyAgentCommand();
            }
          },
          controller_),
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_PANEL_COPY)));
  agent_command_row_ = agent_->AddChildView(std::move(command_row));

  // Active: the allowed sites and "Dừng".
  agent_sites_ = agent_->AddChildView(TextLabel(views::style::STYLE_SECONDARY));
  agent_stop_ = agent_->AddChildView(std::make_unique<views::MdTextButton>(
      base::BindRepeating(
          [](base::WeakPtr<AiPanelController> controller) {
            if (controller && controller->agent_service()) {
              controller->agent_service()->Stop();
            }
          },
          controller_),
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_STOP)));
  agent_stop_->SetStyle(ui::ButtonStyle::kProminent);
  agent_stop_->GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_PANEL_STOP_NAME));
}

void AiPanelView::UpdateAgent() {
  const bool shown = controller_->ShowsAgentSection();
  agent_->SetVisible(shown);
  if (!shown) {
    return;
  }
  ai_agent::AgentService& service = *controller_->agent_service();
  using State = ai_agent::AgentService::State;
  const State state = service.state();
  int status = IDS_VIETBROWSER_AI_AGENT_PANEL_OFF;
  switch (state) {
    case State::kOff:
      status = IDS_VIETBROWSER_AI_AGENT_PANEL_OFF;
      break;
    case State::kWaiting:
      status = IDS_VIETBROWSER_AI_AGENT_PANEL_WAITING;
      break;
    case State::kAsking:
      status = IDS_VIETBROWSER_AI_AGENT_PANEL_ASKING;
      break;
    case State::kActive:
      status = IDS_VIETBROWSER_AI_AGENT_ACTIVE;
      break;
  }
  agent_status_->SetText(l10n_util::GetStringUTF16(status));

  agent_turn_on_->SetVisible(state == State::kOff);

  agent_command_row_->SetVisible(state == State::kWaiting);
  if (state == State::kWaiting) {
    const std::u16string command =
        base::UTF8ToUTF16(service.ConnectorCommand());
    if (agent_command_->GetText() != command) {
      agent_command_->SetText(command);
      // Show the start ("claude mcp add ..."), not the end, of a long
      // command.
      agent_command_->SetSelectedRange(gfx::Range(0));
    }
    const bool copied = controller_->agent_command_copied();
    agent_copy_->SetText(l10n_util::GetStringUTF16(
        copied ? IDS_VIETBROWSER_AI_AGENT_PANEL_COPIED
               : IDS_VIETBROWSER_AI_AGENT_PANEL_COPY));
    agent_copy_->GetViewAccessibility().SetName(l10n_util::GetStringUTF16(
        copied ? IDS_VIETBROWSER_AI_AGENT_PANEL_COPIED
               : IDS_VIETBROWSER_AI_AGENT_PANEL_COPY_NAME));
  }

  agent_sites_->SetVisible(state == State::kActive);
  agent_stop_->SetVisible(state == State::kActive);
  if (state == State::kActive) {
    const std::vector<std::u16string> sites = service.AllowedSites();
    agent_sites_->SetText(
        sites.empty()
            ? l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_PANEL_NO_SITES)
            : l10n_util::GetStringFUTF16(IDS_VIETBROWSER_AI_AGENT_PANEL_SITES,
                                         base::JoinString(sites, u", ")));
  }
}

void AiPanelView::OnAiPanelChanged() {
  Update();
}

void AiPanelView::OnProviderMenuChanged() {
  if (!controller_ || !provider_menu_->GetSelectedIndex()) {
    return;
  }
  const std::string id = menu_ids_[*provider_menu_->GetSelectedIndex()];
  controller_->ChooseProvider(id);
  // The development summary is not a provider: the menu goes back to the
  // chosen one.
  Update();
}

void AiPanelView::Update() {
  if (!controller_) {
    return;
  }
  const Provider* const provider = controller_->GetProvider();
  chooser_->SetVisible(provider == nullptr);
  header_->SetVisible(provider != nullptr);
  web_view_->SetVisible(provider != nullptr);

  const AiPanelController::Notice notice = controller_->notice();
  notice_->SetText(NoticeText(notice, provider));
  notice_->SetVisible(notice != AiPanelController::Notice::kNone);

  const auto& pending = controller_->pending_send();
  const bool asking = provider && pending.has_value();
  const bool was_asking = consent_->GetVisible();
  consent_->SetVisible(asking);
  if (pending) {
    const Provider* const to = FindProvider(pending->provider_id);
    const std::u16string name = NameOf(pending->provider_id);
    const std::u16string company =
        to ? base::UTF8ToUTF16(to->company) : std::u16string();
    consent_title_->SetText(l10n_util::GetStringFUTF16(
        IDS_VIETBROWSER_AI_PANEL_CONSENT_TITLE, name));
    consent_body_->SetText(l10n_util::GetStringFUTF16(
        pending->selection ? IDS_VIETBROWSER_AI_PANEL_CONSENT_BODY_SELECTION
                           : IDS_VIETBROWSER_AI_PANEL_CONSENT_BODY_PAGE,
        name, company));
    consent_remember_->SetText(l10n_util::GetStringFUTF16(
        IDS_VIETBROWSER_AI_PANEL_CONSENT_REMEMBER, name));
  }
  // A new request takes the focus, so that the keyboard reaches it at once.
  if (asking && !was_asking) {
    consent_remember_->SetChecked(false);
    consent_agree_->RequestFocus();
  }

  UpdateAgent();

  if (!provider) {
    return;
  }
  for (size_t i = 0; i < menu_ids_.size(); ++i) {
    if (menu_ids_[i] == provider->id) {
      provider_menu_->SetSelectedIndex(i);
    }
  }

  content::WebContents* const contents =
      controller_->GetOrCreateProviderContents();
  if (web_view_->web_contents() != contents) {
    web_view_->SetWebContents(contents);
  }
  GURL shown = contents ? contents->GetLastCommittedURL() : GURL();
  if (!shown.SchemeIsHTTPOrHTTPS()) {
    shown = provider->home;
  }
  host_->SetText(base::UTF8ToUTF16(shown.host()));
  host_->SetTooltipText(base::UTF8ToUTF16(shown.GetWithEmptyPath().spec()));

  const AiPanelController::QuickActions state = controller_->GetQuickActions();
  summarize_->SetEnabled(state == AiPanelController::QuickActions::kAvailable);
  unavailable_reason_->SetText(ReasonText(state));
  unavailable_reason_->SetVisible(state !=
                                  AiPanelController::QuickActions::kAvailable);
}

BEGIN_METADATA(AiPanelView)
END_METADATA

}  // namespace vietbrowser::ai_panel
