// An agent session (add-ai-agent, design D5, D7 and D8). See
// agent_session.h.

#include "vietbrowser/browser/ai_agent/agent_session.h"

#include <set>
#include <utility>

#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/tab_groups/tab_group_color.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"
#include "url/url_constants.h"
#include "vietbrowser/browser/ai_agent/agent_tools.h"
#include "vietbrowser/browser/ai_agent/page_content.h"

namespace vietbrowser::ai_agent {

namespace {

std::set<AgentSession*>& Sessions() {
  static base::NoDestructor<std::set<AgentSession*>> sessions;
  return *sessions;
}

std::string EndMessage(AgentSession::EndReason reason) {
  switch (reason) {
    case AgentSession::EndReason::kStopped:
    case AgentSession::EndReason::kSettingOff:
      return RefusalMessage(Refusal::kStopped, CallFacts(), std::nullopt);
    case AgentSession::EndReason::kDisconnected:
      return "the session ended.";
    case AgentSession::EndReason::kWindowClosed:
      return "the session ended: the user closed the window of the Claude "
             "tab group.";
    case AgentSession::EndReason::kShutdown:
      return "the session ended: VietBrowser is closing.";
  }
}

std::string SiteName(const GURL& url) {
  const std::optional<Site> site = SiteOf(url);
  return site ? site->domain : std::string(url.host());
}

mcp::ToolResult Refused(const Decision& decision) {
  return mcp::ToolResult::Error(decision.message);
}

}  // namespace

struct AgentSession::SiteQuestion {
  std::u16string label;
  std::unique_ptr<OpenQuestion> open;
  std::vector<base::OnceCallback<void(bool)>> waiters;
};

AgentSession::AgentSession(BrowserWindowInterface& window, Delegate& delegate)
    : window_(&window), delegate_(delegate) {
  Sessions().insert(this);
  window.GetTabStripModel()->AddObserver(this);
  browser_did_close_subscription_ = window.RegisterBrowserDidClose(
      base::BindRepeating(&AgentSession::OnBrowserDidClose,
                          weak_factory_.GetWeakPtr()));
}

AgentSession::~AgentSession() {
  Sessions().erase(this);
  ended_ = true;
  // Questions close without an answer; the tabs remove their bars and
  // detach. The tabs stay open, in their group (design D5).
  site_questions_.clear();
  questions_.clear();
  tabs_.clear();
  if (TabStripModel* model = tab_strip_model()) {
    model->RemoveObserver(this);
  }
}

// static
AgentSession* AgentSession::ForTab(content::WebContents* contents) {
  if (!contents) {
    return nullptr;
  }
  for (AgentSession* session : Sessions()) {
    if (!session->ended_ && session->FindTab(contents)) {
      return session;
    }
  }
  return nullptr;
}

std::vector<std::u16string> AgentSession::AllowedSiteLabels() const {
  return allowed_labels_;
}

int AgentSession::TabNumberOf(content::WebContents* contents) const {
  for (const auto& [number, tab] : tabs_) {
    if (tab->contents() == contents) {
      return number;
    }
  }
  return 0;
}

TabStripModel* AgentSession::tab_strip_model() {
  return window_ ? window_->GetTabStripModel() : nullptr;
}

AgentTab* AgentSession::FindTab(int number) {
  auto it = tabs_.find(number);
  if (it == tabs_.end() || !IsInGroup(it->second->tab())) {
    return nullptr;
  }
  return it->second.get();
}

AgentTab* AgentSession::FindTab(content::WebContents* contents) {
  for (const auto& [number, tab] : tabs_) {
    if (tab->contents() == contents) {
      return IsInGroup(tab->tab()) ? tab.get() : nullptr;
    }
  }
  return nullptr;
}

bool AgentSession::IsInGroup(tabs::TabInterface& tab) {
  return group_ && tab.GetGroup() == group_ &&
         tab.GetBrowserWindowInterface() == window_;
}

// Tabs.

void AgentSession::AddTab(tabs::TabInterface& tab) {
  if (ended_ || !tab.GetContents()) {
    return;
  }
  for (const auto& [number, agent_tab] : tabs_) {
    if (&agent_tab->tab() == &tab) {
      return;
    }
  }
  int number = 0;
  auto it = numbers_.find(tab.GetHandle());
  if (it != numbers_.end()) {
    number = it->second;
  } else {
    number = next_number_++;
    numbers_.emplace(tab.GetHandle(), number);
  }
  auto agent_tab = std::make_unique<AgentTab>(*this, tab, number);
  agent_tab->SetUserHasControl(user_has_control());
  agent_tab->ShowBar(hand_over_ ? hand_over_->message : std::u16string());
  tabs_[number] = std::move(agent_tab);
  NotifyChanged();
}

void AgentSession::RemoveTab(tabs::TabInterface* tab) {
  for (auto it = tabs_.begin(); it != tabs_.end(); ++it) {
    if (&it->second->tab() != tab) {
      continue;
    }
    std::unique_ptr<AgentTab> removed = std::move(it->second);
    tabs_.erase(it);
    // A call in flight in that tab learns why it stopped.
    if (const std::optional<int> call_id = removed->call_id()) {
      removed->CancelCall();
      auto call = calls_.find(*call_id);
      if (call != calls_.end()) {
        Done done = std::move(call->second);
        calls_.erase(call);
        CallFacts facts;
        facts.tab_number = removed->number();
        std::move(done).Run(mcp::ToolResult::Error(
            RefusalMessage(Refusal::kTabNotShared, facts, std::nullopt)));
      }
    }
    removed.reset();
    NotifyChanged();
    return;
  }
}

void AgentSession::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (change.type() != TabStripModelChange::kRemoved) {
    return;
  }
  for (const auto& removed : change.GetRemove()->contents) {
    RemoveTab(removed.tab);
  }
}

void AgentSession::TabGroupedStateChanged(
    TabStripModel* tab_strip_model,
    std::optional<tab_groups::TabGroupId> old_group,
    std::optional<tab_groups::TabGroupId> new_group,
    tabs::TabInterface* tab,
    int index) {
  if (!group_ || !tab) {
    return;
  }
  if (new_group == group_) {
    // Moved into the group by the user: the agent's from now on (spec:
    // agent tabs only).
    AddTab(*tab);
  } else if (old_group == group_) {
    RemoveTab(tab);
  }
}

void AgentSession::ActivateTab(content::WebContents& contents) {
  TabStripModel* const model = tab_strip_model();
  if (!model) {
    return;
  }
  const int index = model->GetIndexOfWebContents(&contents);
  if (index != TabStripModel::kNoTab && index != model->active_index()) {
    model->ActivateTabAt(index);
  }
}

// Calls.

AgentSession::Done AgentSession::Track(int call_id, Done done) {
  calls_[call_id] = std::move(done);
  return base::BindOnce(
      [](base::WeakPtr<AgentSession> self, int call_id,
         mcp::ToolResult result) {
        if (!self) {
          return;
        }
        auto it = self->calls_.find(call_id);
        if (it == self->calls_.end()) {
          return;
        }
        Done done = std::move(it->second);
        self->calls_.erase(it);
        std::move(done).Run(std::move(result));
      },
      weak_factory_.GetWeakPtr(), call_id);
}

void AgentSession::Untrack(int call_id) {
  calls_.erase(call_id);
}

void AgentSession::HandleToolCall(int call_id,
                                  std::string_view tool,
                                  const base::DictValue& arguments,
                                  Done done) {
  RunTool(call_id, std::string(tool), arguments.Clone(),
          Track(call_id, std::move(done)));
}

void AgentSession::CancelCall(int call_id) {
  Untrack(call_id);
  if (hand_over_ && hand_over_->call_id == call_id) {
    // The agent no longer waits: the user's control ends with the call.
    EndHandOver(std::string());
  }
  for (const auto& [number, tab] : tabs_) {
    if (tab->call_id() == call_id) {
      tab->CancelCall();
    }
  }
}

CallFacts AgentSession::FactsFor(AgentTab* tab, int number) {
  CallFacts facts;
  facts.session_active = !ended_ && window_;
  facts.user_has_control = user_has_control();
  facts.tab_in_group = tab != nullptr && IsInGroup(tab->tab());
  facts.tab_number = number;
  return facts;
}

void AgentSession::RunTool(int call_id,
                           std::string tool,
                           base::DictValue arguments,
                           Done done) {
  CallFacts facts;
  facts.session_active = !ended_ && window_;
  facts.user_has_control = user_has_control();
  if (tool == "tabs_list" || tool == "tab_open") {
    const Decision decision = CheckCall(facts);
    if (decision.outcome != Decision::Outcome::kAllow) {
      std::move(done).Run(Refused(decision));
      return;
    }
    if (tool == "tabs_list") {
      TabsList(std::move(done));
    } else {
      TabOpen(call_id, arguments, std::move(done));
    }
    return;
  }

  const std::optional<int> number = arguments.FindInt("tab");
  if (!number) {
    std::move(done).Run(mcp::ToolResult::Error(
        "give tab, the tab's number from tabs_list or tab_open."));
    return;
  }
  AgentTab* const tab = FindTab(*number);
  // Steps 1 and 2.
  const Decision decision = CheckCall(FactsFor(tab, *number));
  if (decision.outcome != Decision::Outcome::kAllow) {
    std::move(done).Run(Refused(decision));
    return;
  }
  if (tool == "tab_close") {
    TabClose(*number, std::move(done));
    return;
  }
  if (tool == "wait") {
    tab->Wait(call_id, arguments, std::move(done));
    return;
  }
  if (tool == "hand_over") {
    HandOverToUser(call_id, *tab, arguments, std::move(done));
    return;
  }
  if (tool == "navigate") {
    const std::string* url = arguments.FindString("url");
    if (!url) {
      // Back, forward and reload: the navigation throttle checks where
      // they lead.
      tab->Navigate(call_id, arguments, std::move(done));
      return;
    }
    const GURL destination(*url);
    if (!destination.is_valid()) {
      std::move(done).Run(
          mcp::ToolResult::Error("url is not a valid web address."));
      return;
    }
    // Steps 3 and 4 at the destination, before anything is loaded (spec:
    // permission per site, blocked sites).
    CheckAddress(call_id, *number, destination, /*current_page=*/false,
                 std::move(done),
                 base::BindOnce(
                     [](base::WeakPtr<AgentSession> self, int call_id,
                        int number, base::DictValue arguments, Done done) {
                       AgentTab* tab = self ? self->FindTab(number) : nullptr;
                       if (tab) {
                         tab->Navigate(call_id, arguments, std::move(done));
                       }
                     },
                     weak_factory_.GetWeakPtr(), call_id, *number,
                     std::move(arguments)));
    return;
  }

  // The tools that read or act on the tab's page: steps 3 and 4 at its
  // address.
  const GURL url = tab->contents()->GetLastCommittedURL();
  CheckAddress(
      call_id, *number, url, /*current_page=*/true, std::move(done),
      base::BindOnce(
          [](base::WeakPtr<AgentSession> self, int call_id, int number,
             std::string tool, base::DictValue arguments, Done done) {
            AgentTab* tab = self ? self->FindTab(number) : nullptr;
            if (!tab) {
              return;
            }
            if (tool == "screenshot") {
              tab->Screenshot(call_id, std::move(done));
            } else if (tool == "read_page") {
              tab->ReadPage(call_id, arguments, std::move(done));
            } else if (tool == "page_text") {
              tab->PageText(call_id, std::move(done));
            } else if (tool == "find") {
              tab->Find(call_id, arguments, std::move(done));
            } else if (tool == "click") {
              tab->Click(call_id, arguments, std::move(done));
            } else if (tool == "type") {
              tab->Type(call_id, arguments, std::move(done));
            } else if (tool == "key") {
              tab->Key(call_id, arguments, std::move(done));
            } else if (tool == "scroll") {
              tab->Scroll(call_id, arguments, std::move(done));
            } else if (tool == "set_value") {
              tab->SetValue(call_id, arguments, std::move(done));
            } else {
              std::move(done).Run(
                  mcp::ToolResult::Error(base::StrCat({"unknown tool ", tool})));
            }
          },
          weak_factory_.GetWeakPtr(), call_id, *number, std::move(tool),
          std::move(arguments)));
}

void AgentSession::CheckAddress(int call_id,
                                int number,
                                const GURL& url,
                                bool current_page,
                                Done done,
                                base::OnceCallback<void(Done)> next) {
  AgentTab* const tab = FindTab(number);
  CallFacts facts = FactsFor(tab, number);
  // The page may have changed while the user answered.
  const GURL address =
      (current_page && tab) ? tab->contents()->GetLastCommittedURL() : url;
  facts.url = address;
  facts.is_error_page =
      current_page && tab &&
      tab->contents()->GetPrimaryMainFrame()->IsErrorDocument();
  facts.site_permission = PermissionFor(address);
  const Decision decision = CheckCall(facts);
  switch (decision.outcome) {
    case Decision::Outcome::kRefuse:
      std::move(done).Run(Refused(decision));
      return;
    case Decision::Outcome::kAllow:
      std::move(next).Run(std::move(done));
      return;
    case Decision::Outcome::kAskSite:
      // Nothing of the site reaches the agent before the answer; then the
      // checks run again from the start.
      AskSite(address, *tab->contents(),
              base::BindOnce(
                  [](base::WeakPtr<AgentSession> self, int call_id, int number,
                     GURL url, bool current_page, Done done,
                     base::OnceCallback<void(Done)> next, bool allowed) {
                    if (self) {
                      self->CheckAddress(call_id, number, url, current_page,
                                         std::move(done), std::move(next));
                    }
                  },
                  weak_factory_.GetWeakPtr(), call_id, number, address,
                  current_page, std::move(done), std::move(next)));
      return;
  }
}

Decision AgentSession::CheckNow(AgentTab& tab,
                                std::optional<InputTarget> target) {
  CallFacts facts = FactsFor(&tab, tab.number());
  content::WebContents* const contents = tab.contents();
  if (contents) {
    facts.url = contents->GetLastCommittedURL();
    facts.is_error_page = contents->GetPrimaryMainFrame()->IsErrorDocument();
    facts.site_permission = PermissionFor(*facts.url);
  } else {
    facts.tab_in_group = false;
  }
  facts.target = std::move(target);
  Decision decision = CheckCall(facts);
  if (decision.outcome == Decision::Outcome::kAskSite) {
    decision.outcome = Decision::Outcome::kRefuse;
    decision.message = base::StrCat(
        {"the page moved to ", SiteName(*facts.url),
         ", which the user has not allowed yet: read the page again to ask "
         "the user."});
  }
  return decision;
}

// Sites and questions.

SitePermission AgentSession::PermissionFor(const GURL& url) const {
  const std::optional<Site> site = SiteOf(url);
  if (!site) {
    return SitePermission::kNotAsked;
  }
  auto it = site_answers_.find(site->key());
  if (it == site_answers_.end()) {
    return SitePermission::kNotAsked;
  }
  return it->second ? SitePermission::kAllowed : SitePermission::kDenied;
}

void AgentSession::AskSite(const GURL& url,
                           content::WebContents& tab,
                           base::OnceCallback<void(bool allowed)> answer) {
  const std::optional<Site> site = SiteOf(url);
  if (!site || ended_) {
    std::move(answer).Run(false);
    return;
  }
  const std::string key = site->key();
  if (auto it = site_answers_.find(key); it != site_answers_.end()) {
    std::move(answer).Run(it->second);
    return;
  }
  if (auto it = site_questions_.find(key); it != site_questions_.end()) {
    it->second->waiters.push_back(std::move(answer));
    return;
  }
  auto question = std::make_unique<SiteQuestion>();
  question->label = SiteLabel(url);
  question->waiters.push_back(std::move(answer));
  const std::u16string label = question->label;
  site_questions_[key] = std::move(question);
  ActivateTab(tab);
  std::unique_ptr<OpenQuestion> open = AskInTab(
      tab, Question{Question::Kind::kSite, label},
      base::BindOnce(&AgentSession::OnSiteAnswered, weak_factory_.GetWeakPtr(),
                     key));
  // A test may have answered already.
  if (auto it = site_questions_.find(key); it != site_questions_.end()) {
    it->second->open = std::move(open);
  }
}

void AgentSession::OnSiteAnswered(std::string key, bool allowed) {
  auto it = site_questions_.find(key);
  if (it == site_questions_.end()) {
    return;
  }
  std::unique_ptr<SiteQuestion> question = std::move(it->second);
  site_questions_.erase(it);
  // A denial stands for the rest of the session (spec).
  site_answers_[key] = allowed;
  if (allowed) {
    allowed_labels_.push_back(question->label);
  }
  NotifyChanged();
  for (auto& waiter : question->waiters) {
    std::move(waiter).Run(allowed);
  }
}

void AgentSession::Ask(Question::Kind kind,
                       const GURL& url,
                       content::WebContents& tab,
                       AnswerCallback answer) {
  if (ended_) {
    std::move(answer).Run(false);
    return;
  }
  const int id = next_question_id_++;
  questions_[id] = {nullptr, std::move(answer)};
  ActivateTab(tab);
  std::unique_ptr<OpenQuestion> open = AskInTab(
      tab, Question{kind, SiteLabel(url)},
      base::BindOnce(
          [](base::WeakPtr<AgentSession> self, int id, bool allowed) {
            if (!self) {
              return;
            }
            auto it = self->questions_.find(id);
            if (it == self->questions_.end()) {
              return;
            }
            AnswerCallback answer = std::move(it->second.second);
            self->questions_.erase(it);
            std::move(answer).Run(allowed);
          },
          weak_factory_.GetWeakPtr(), id));
  if (auto it = questions_.find(id); it != questions_.end()) {
    it->second.first = std::move(open);
  }
}

void AgentSession::AddNote(content::WebContents* contents, std::string note) {
  if (AgentTab* tab = FindTab(contents)) {
    tab->AddNote(std::move(note));
  }
}

// Tools of the session.

void AgentSession::TabsList(Done done) {
  if (tabs_.empty()) {
    std::move(done).Run(mcp::ToolResult::Text(
        "No tabs in the Claude group yet: open one with tab_open."));
    return;
  }
  std::string text = "The tabs of the Claude group:";
  TabStripModel* const model = tab_strip_model();
  for (const auto& [number, tab] : tabs_) {
    if (!IsInGroup(tab->tab())) {
      continue;
    }
    content::WebContents* const contents = tab->contents();
    const GURL url = contents->GetLastCommittedURL();
    std::string line =
        base::StrCat({"\nTab ", base::NumberToString(number), ": "});
    switch (KindOfAddress(url)) {
      case AddressKind::kBlank:
        line += "empty page (about:blank)";
        break;
      case AddressKind::kBrowserPage:
        line += "a page not available to the agent";
        break;
      case AddressKind::kWeb:
        if (contents->GetPrimaryMainFrame()->IsErrorDocument()) {
          base::StrAppend(&line, {"an error page for ", SiteName(url)});
          break;
        }
        switch (PermissionFor(url)) {
          case SitePermission::kAllowed:
            base::StrAppend(
                &line,
                {WrapPageContent(SiteName(url),
                                 base::UTF16ToUTF8(contents->GetTitle())),
                 " ", url.spec()});
            break;
          case SitePermission::kDenied:
            base::StrAppend(&line,
                            {SiteName(url), ", which the user did not allow"});
            break;
          case SitePermission::kNotAsked:
            base::StrAppend(&line, {SiteName(url),
                                    ", not allowed yet (reading it will ask "
                                    "the user)"});
            break;
        }
        break;
    }
    if (model && model->GetActiveWebContents() == contents) {
      line += " (shown)";
    }
    text += line;
  }
  std::move(done).Run(mcp::ToolResult::Text(std::move(text)));
}

void AgentSession::TabOpen(int call_id,
                           const base::DictValue& arguments,
                           Done done) {
  TabStripModel* const model = tab_strip_model();
  if (!model) {
    std::move(done).Run(mcp::ToolResult::Error(EndMessage(EndReason::kWindowClosed)));
    return;
  }
  std::optional<GURL> url;
  if (const std::string* url_arg = arguments.FindString("url")) {
    url = GURL(*url_arg);
    if (!url->is_valid()) {
      std::move(done).Run(
          mcp::ToolResult::Error("url is not a valid web address."));
      return;
    }
    // Steps 3 (browser pages, blocked sites) before any tab is opened.
    CallFacts facts;
    facts.url = *url;
    facts.site_permission = PermissionFor(*url);
    const Decision decision = CheckCall(facts);
    if (decision.outcome == Decision::Outcome::kRefuse) {
      std::move(done).Run(Refused(decision));
      return;
    }
  }

  const bool has_group =
      group_ && model->group_model() &&
      model->group_model()->ContainsTabGroup(*group_);
  NavigateParams params(window_, GURL(url::kAboutBlankURL),
                        ui::PAGE_TRANSITION_AUTO_TOPLEVEL);
  params.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
  if (has_group) {
    params.group = *group_;
  }
  Navigate(&params);
  content::WebContents* const contents = params.navigated_or_inserted_contents;
  tabs::TabInterface* const tab =
      contents ? tabs::TabInterface::MaybeGetFromContents(contents) : nullptr;
  const int index = tab ? model->GetIndexOfTab(tab) : TabStripModel::kNoTab;
  if (index == TabStripModel::kNoTab) {
    std::move(done).Run(mcp::ToolResult::Error("the tab could not be opened."));
    return;
  }
  if (!has_group || tab->GetGroup() != group_) {
    // The session's group, named "Claude", in its window (design D5).
    group_ = model->AddToNewGroup({index});
    model->ChangeTabGroupVisuals(
        *group_, tab_groups::TabGroupVisualData(
                     kAgentGroupName, tab_groups::TabGroupColorId::kOrange));
  }
  AddTab(*tab);
  const int number = TabNumberOf(contents);
  if (!url) {
    std::move(done).Run(mcp::ToolResult::Text(base::StrCat(
        {"Opened tab ", base::NumberToString(number),
         ", an empty page, in the Claude group."})));
    return;
  }
  // The address, as navigate loads it: the site question first.
  Done opened = base::BindOnce(
      [](int number, Done done, mcp::ToolResult result) {
        mcp::ContentItem item;
        item.text = base::StrCat({"Opened tab ", base::NumberToString(number),
                                  " in the Claude group."});
        result.content.insert(result.content.begin(), std::move(item));
        std::move(done).Run(std::move(result));
      },
      number, std::move(done));
  CheckAddress(
      call_id, number, *url, /*current_page=*/false, std::move(opened),
      base::BindOnce(
          [](base::WeakPtr<AgentSession> self, int call_id, int number,
             GURL url, Done done) {
            AgentTab* tab = self ? self->FindTab(number) : nullptr;
            if (tab) {
              tab->Navigate(call_id, base::DictValue().Set("url", url.spec()),
                            std::move(done));
            }
          },
          weak_factory_.GetWeakPtr(), call_id, number, *url));
}

void AgentSession::TabClose(int number, Done done) {
  AgentTab* const tab = FindTab(number);
  TabStripModel* const model = tab_strip_model();
  const int index =
      (tab && model) ? model->GetIndexOfTab(&tab->tab()) : TabStripModel::kNoTab;
  if (index == TabStripModel::kNoTab) {
    CallFacts facts;
    facts.tab_number = number;
    std::move(done).Run(mcp::ToolResult::Error(
        RefusalMessage(Refusal::kTabNotShared, facts, std::nullopt)));
    return;
  }
  model->CloseWebContentsAt(index, TabCloseTypes::CLOSE_NONE);
  std::move(done).Run(mcp::ToolResult::Text(
      base::StrCat({"Closed tab ", base::NumberToString(number), "."})));
}

void AgentSession::HandOverToUser(int call_id,
                                  AgentTab& tab,
                                  const base::DictValue& arguments,
                                  Done done) {
  const std::string* message = arguments.FindString("message");
  std::u16string text =
      message ? base::UTF8ToUTF16(base::CollapseWhitespaceASCII(*message, true))
              : std::u16string();
  if (text.empty()) {
    std::move(done).Run(mcp::ToolResult::Error(
        "give message: what the user should do, in one short sentence."));
    return;
  }
  if (text.size() > kMaxHandOverMessageChars) {
    text.resize(kMaxHandOverMessageChars);
    text += u"…";
  }
  // The call waits for "Tiếp tục" or "Dừng" (spec: handing control to the
  // user); End() answers it with "stopped".
  hand_over_ = HandOver{call_id, std::move(text)};
  hand_over_done_ = std::move(done);
  ActivateTab(*tab.contents());
  for (const auto& [number, agent_tab] : tabs_) {
    agent_tab->SetUserHasControl(true);
  }
  UpdateBars();
  NotifyChanged();
}

void AgentSession::EndHandOver(std::string answer) {
  if (!hand_over_) {
    return;
  }
  hand_over_.reset();
  Done done = std::move(hand_over_done_);
  for (const auto& [number, tab] : tabs_) {
    tab->SetUserHasControl(false);
  }
  UpdateBars();
  NotifyChanged();
  if (done && !answer.empty()) {
    std::move(done).Run(mcp::ToolResult::Text(std::move(answer)));
  }
}

void AgentSession::ResumeAfterHandOver() {
  EndHandOver("continued");
}

void AgentSession::RequestStop() {
  delegate_->OnSessionEndRequested(EndReason::kStopped);
}

void AgentSession::UpdateBars() {
  for (const auto& [number, tab] : tabs_) {
    tab->ShowBar(hand_over_ ? hand_over_->message : std::u16string());
  }
}

void AgentSession::End(EndReason reason) {
  if (ended_) {
    return;
  }
  ended_ = true;
  const std::string message = EndMessage(reason);
  // The hand-over returns "stopped" (spec: handing control to the user);
  // every other call is answered with the reason.
  if (hand_over_) {
    const int hand_over_call = hand_over_->call_id;
    hand_over_.reset();
    hand_over_done_.Reset();
    auto it = calls_.find(hand_over_call);
    if (it != calls_.end()) {
      Done done = std::move(it->second);
      calls_.erase(it);
      std::move(done).Run(mcp::ToolResult::Text("stopped"));
    }
  }
  std::map<int, Done> calls = std::move(calls_);
  calls_.clear();
  for (const auto& [number, tab] : tabs_) {
    tab->CancelCall();
  }
  for (auto& [id, done] : calls) {
    std::move(done).Run(mcp::ToolResult::Error(message));
  }
  // Questions still open are refusals: a held form is not sent, a held
  // download is cancelled.
  std::map<std::string, std::unique_ptr<SiteQuestion>> site_questions =
      std::move(site_questions_);
  site_questions_.clear();
  for (auto& [key, question] : site_questions) {
    question->open.reset();
    for (auto& waiter : question->waiters) {
      std::move(waiter).Run(false);
    }
  }
  auto questions = std::move(questions_);
  questions_.clear();
  for (auto& [id, question] : questions) {
    question.first.reset();
    std::move(question.second).Run(false);
  }
}

void AgentSession::OnBrowserDidClose(BrowserWindowInterface* window) {
  if (TabStripModel* model = tab_strip_model()) {
    model->RemoveObserver(this);
  }
  tabs_.clear();
  window_ = nullptr;
  browser_did_close_subscription_ = {};
  delegate_->OnSessionEndRequested(EndReason::kWindowClosed);
}

void AgentSession::NotifyChanged() {
  if (!ended_) {
    delegate_->OnSessionChanged();
  }
}

}  // namespace vietbrowser::ai_agent
