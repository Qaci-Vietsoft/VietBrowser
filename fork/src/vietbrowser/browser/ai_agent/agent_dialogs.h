// The agent's questions to the user (add-ai-agent, design D5, D8 and D9):
// - the connection: "Claude Code trên máy này muốn điều khiển VietBrowser",
//   modal to the window;
// - a site: "Cho phép Claude đọc và thao tác trên <site> trong phiên này?",
//   modal to its tab;
// - a form: "Claude muốn gửi biểu mẫu tới <site>. Cho phép?", modal to its
//   tab;
// - a download, modal to its tab.
// Each has "Cho phép" (Allow) and "Từ chối" (Deny); closing it denies. Deny
// is the default button, so that Enter pressed for something else allows
// nothing. Tests answer through SetQuestionHandlerForTesting().

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_DIALOGS_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_DIALOGS_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"

class BrowserWindowInterface;
class GURL;

namespace content {
class WebContents;
}  // namespace content

namespace vietbrowser::ai_agent {

struct Question {
  enum class Kind { kConnection, kSite, kForm, kDownload };
  Kind kind = Kind::kConnection;
  // The site as the dialog names it (SiteLabel()); empty for kConnection.
  std::u16string site;
};

// The dialog's title for `question`, in the browser's language.
std::u16string QuestionTitle(const Question& question);

// How the dialogs, the bar and the panel name the site of `url`: its
// registrable domain, decoded from punycode only where that is safe, with
// "http://" before it for a page without encryption.
std::u16string SiteLabel(const GURL& url);

using AnswerCallback = base::OnceCallback<void(bool allowed)>;

// A question on screen. Destroying it closes the dialog without an answer.
class OpenQuestion {
 public:
  virtual ~OpenQuestion() = default;
};

// Asks the connection question in `window`. `answer` runs once, unless the
// OpenQuestion is destroyed first.
std::unique_ptr<OpenQuestion> AskInWindow(BrowserWindowInterface& window,
                                          AnswerCallback answer);

// Asks a site, form or download question in `tab`.
std::unique_ptr<OpenQuestion> AskInTab(content::WebContents& tab,
                                       const Question& question,
                                       AnswerCallback answer);

// Tests: while set, questions go to `handler` and no dialog is shown. The
// handler answers through the callback, now or later. Reset with a null
// callback.
using QuestionHandler =
    base::RepeatingCallback<void(const Question&, AnswerCallback)>;
void SetQuestionHandlerForTesting(QuestionHandler handler);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_DIALOGS_H_
