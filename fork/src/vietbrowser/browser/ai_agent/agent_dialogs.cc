// The agent's questions to the user (add-ai-agent, design D5, D8 and D9).
// See agent_dialogs.h.

#include "vietbrowser/browser/ai_agent/agent_dialogs.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/constrained_window/constrained_window_views.h"
#include "components/url_formatter/url_formatter.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"
#include "vietbrowser/app/grit/vietbrowser_ui_strings.h"
#include "vietbrowser/browser/ai_agent/agent_policy.h"

namespace vietbrowser::ai_agent {

namespace {

QuestionHandler& TestHandler() {
  static base::NoDestructor<QuestionHandler> handler;
  return *handler;
}

// A question answered by a test: nothing on screen.
class TestQuestion : public OpenQuestion {
 public:
  TestQuestion() = default;
  ~TestQuestion() override = default;

  AnswerCallback Wrap(AnswerCallback answer) {
    return base::BindOnce(
        [](base::WeakPtr<TestQuestion> question, AnswerCallback answer,
           bool allowed) {
          if (question) {
            std::move(answer).Run(allowed);
          }
        },
        weak_factory_.GetWeakPtr(), std::move(answer));
  }

 private:
  base::WeakPtrFactory<TestQuestion> weak_factory_{this};
};

std::unique_ptr<OpenQuestion> AskTestHandler(const Question& question,
                                             AnswerCallback answer) {
  auto open = std::make_unique<TestQuestion>();
  TestHandler().Run(question, open->Wrap(std::move(answer)));
  return open;
}

// A question in a dialog.
class DialogQuestion : public OpenQuestion {
 public:
  explicit DialogQuestion(AnswerCallback answer) : answer_(std::move(answer)) {}

  ~DialogQuestion() override {
    answer_.Reset();
    if (widget_) {
      widget_->CloseWithReason(views::Widget::ClosedReason::kUnspecified);
    }
  }

  std::unique_ptr<ui::DialogModel> BuildModel(const Question& question) {
    ui::DialogModel::Builder builder;
    builder.SetTitle(QuestionTitle(question))
        .AddOkButton(
            base::BindOnce(&DialogQuestion::Answer, weak_factory_.GetWeakPtr(),
                           true),
            ui::DialogModel::Button::Params().SetLabel(
                l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_ALLOW)))
        .AddCancelButton(
            base::BindOnce(&DialogQuestion::Answer, weak_factory_.GetWeakPtr(),
                           false),
            ui::DialogModel::Button::Params().SetLabel(
                l10n_util::GetStringUTF16(IDS_VIETBROWSER_AI_AGENT_DENY)))
        .SetCloseActionCallback(base::BindOnce(
            &DialogQuestion::Answer, weak_factory_.GetWeakPtr(), false))
        .OverrideDefaultButton(ui::mojom::DialogButton::kCancel);
    if (question.kind == Question::Kind::kConnection) {
      builder.AddParagraph(ui::DialogModelLabel(l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_AGENT_CONNECTION_BODY)));
    }
    return builder.Build();
  }

  void SetWidget(views::Widget* widget) {
    if (widget) {
      widget_ = widget->GetWeakPtr();
    }
  }

 private:
  void Answer(bool allowed) {
    if (answer_) {
      // The callback may destroy this question.
      std::move(answer_).Run(allowed);
    }
  }

  AnswerCallback answer_;
  base::WeakPtr<views::Widget> widget_;
  base::WeakPtrFactory<DialogQuestion> weak_factory_{this};
};

}  // namespace

std::u16string QuestionTitle(const Question& question) {
  switch (question.kind) {
    case Question::Kind::kConnection:
      return l10n_util::GetStringUTF16(
          IDS_VIETBROWSER_AI_AGENT_CONNECTION_TITLE);
    case Question::Kind::kSite:
      return l10n_util::GetStringFUTF16(IDS_VIETBROWSER_AI_AGENT_SITE_QUESTION,
                                        question.site);
    case Question::Kind::kForm:
      return l10n_util::GetStringFUTF16(IDS_VIETBROWSER_AI_AGENT_FORM_QUESTION,
                                        question.site);
    case Question::Kind::kDownload:
      return l10n_util::GetStringFUTF16(
          IDS_VIETBROWSER_AI_AGENT_DOWNLOAD_QUESTION, question.site);
  }
}

std::u16string SiteLabel(const GURL& url) {
  const std::optional<Site> site = SiteOf(url);
  if (!site) {
    return base::UTF8ToUTF16(url.possibly_invalid_spec());
  }
  const std::u16string domain = url_formatter::IDNToUnicode(site->domain);
  return site->scheme == "https" ? domain
                                 : base::StrCat({u"http://", domain});
}

std::unique_ptr<OpenQuestion> AskInWindow(BrowserWindowInterface& window,
                                          AnswerCallback answer) {
  const Question question{Question::Kind::kConnection, std::u16string()};
  if (TestHandler()) {
    return AskTestHandler(question, std::move(answer));
  }
  auto open = std::make_unique<DialogQuestion>(std::move(answer));
  std::unique_ptr<ui::DialogModel> model = open->BuildModel(question);
  open->SetWidget(constrained_window::ShowBrowserModal(
      std::move(model), window.GetWindow()->GetNativeWindow()));
  return open;
}

std::unique_ptr<OpenQuestion> AskInTab(content::WebContents& tab,
                                       const Question& question,
                                       AnswerCallback answer) {
  if (TestHandler()) {
    return AskTestHandler(question, std::move(answer));
  }
  auto open = std::make_unique<DialogQuestion>(std::move(answer));
  std::unique_ptr<ui::DialogModel> model = open->BuildModel(question);
  open->SetWidget(constrained_window::ShowWebModal(std::move(model), &tab));
  return open;
}

void SetQuestionHandlerForTesting(QuestionHandler handler) {
  TestHandler() = std::move(handler);
}

}  // namespace vietbrowser::ai_agent
