// One tab of the agent's group, and the tools that act in it (add-ai-agent,
// design D6 and D7 steps 5 and 6). See agent_tools.h.
//
// Each tool is a chain of fixed CDP commands. Every step runs only while
// the call is the tab's call in flight: Finish() and CancelCall()
// invalidate the call's weak pointers, so that a late answer does nothing.

#include "vietbrowser/browser/ai_agent/agent_tools.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/barrier_callback.h"
#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "net/base/net_errors.h"
#include "skia/ext/image_operations.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/ime/text_input_client.h"
#include "ui/base/ime/text_input_type.h"
#include "ui/base/page_transition_types.h"
#include "ui/gfx/codec/jpeg_codec.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_agent/agent_bar.h"
#include "vietbrowser/browser/ai_agent/agent_session.h"
#include "vietbrowser/browser/ai_agent/ax_text.h"
#include "vietbrowser/browser/ai_agent/page_content.h"
#include "vietbrowser/browser/ai_summary/page_text.h"

namespace vietbrowser::ai_agent {

namespace {

// How long an action waits for a navigation it may have started.
constexpr base::TimeDelta kSettleDelay = base::Milliseconds(500);
// How long an action then waits for that page to load.
constexpr base::TimeDelta kActionLoadTimeout = base::Seconds(10);
// How long navigate and wait wait for a load (design D6).
constexpr base::TimeDelta kLoadTimeout = base::Seconds(30);
constexpr base::TimeDelta kMaxWait = base::Seconds(10);
// The most private fields looked at in one read.
constexpr size_t kMaxPrivateFields = 200;
constexpr int kScreenshotQuality = 80;

// Password fields and fields that may be payment-card fields. The matches
// are checked again with the policy's own rules (agent_policy.h).
constexpr char kPrivateFieldsSelector[] =
    "input[type=\"password\" i], [autocomplete*=\"cc-\" i]";

std::string Attribute(const base::DictValue& node, std::string_view name) {
  const base::ListValue* attributes = node.FindList("attributes");
  if (!attributes) {
    return std::string();
  }
  for (size_t i = 0; i + 1 < attributes->size(); i += 2) {
    const base::Value& key = (*attributes)[i];
    const base::Value& value = (*attributes)[i + 1];
    if (key.is_string() && value.is_string() &&
        base::EqualsCaseInsensitiveASCII(key.GetString(), name)) {
      return value.GetString();
    }
  }
  return std::string();
}

bool IsPasswordNode(const base::DictValue& node) {
  const std::string* name = node.FindString("nodeName");
  return name && base::EqualsCaseInsensitiveASCII(*name, "input") &&
         base::EqualsCaseInsensitiveASCII(Attribute(node, "type"), "password");
}

bool IsPaymentCardNode(const base::DictValue& node) {
  return IsPaymentCardAutocomplete(Attribute(node, "autocomplete"));
}

// The text of an element's text children, on one line.
std::string ChildText(const base::DictValue& node) {
  std::string text;
  if (const base::ListValue* children = node.FindList("children")) {
    for (const base::Value& child : *children) {
      const base::DictValue* dict = child.GetIfDict();
      const std::string* value = dict ? dict->FindString("nodeValue") : nullptr;
      if (value && dict->FindInt("nodeType") == 3) {
        text += *value;
      }
    }
  }
  return base::CollapseWhitespaceASCII(text, true);
}

// The options of a <select>, in order, with their groups' options.
void CollectOptions(const base::DictValue& node,
                    std::vector<const base::DictValue*>& options) {
  const base::ListValue* children = node.FindList("children");
  if (!children) {
    return;
  }
  for (const base::Value& child : *children) {
    const base::DictValue* dict = child.GetIfDict();
    const std::string* name = dict ? dict->FindString("nodeName") : nullptr;
    if (!name) {
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(*name, "option")) {
      options.push_back(dict);
    } else if (base::EqualsCaseInsensitiveASCII(*name, "optgroup")) {
      CollectOptions(*dict, options);
    }
  }
}

std::optional<bool> ParseBool(std::string_view value) {
  const std::string lower = base::ToLowerASCII(value);
  if (lower == "true" || lower == "checked" || lower == "on" || lower == "1") {
    return true;
  }
  if (lower == "false" || lower == "unchecked" || lower == "off" ||
      lower == "0") {
    return false;
  }
  return std::nullopt;
}

int ModifierBit(std::string_view key) {
  if (key == "Control") {
    return kModifierControl;
  }
  if (key == "Shift") {
    return kModifierShift;
  }
  if (key == "Alt") {
    return kModifierAlt;
  }
  if (key == "Meta") {
    return kModifierMeta;
  }
  return 0;
}

base::DictValue KeyEvent(std::string_view type,
                         const KeyDefinition& key,
                         int modifiers,
                         bool with_text) {
  base::DictValue event;
  event.Set("type", type);
  event.Set("key", key.key);
  event.Set("code", key.code);
  event.Set("windowsVirtualKeyCode", key.key_code);
  event.Set("nativeVirtualKeyCode", key.key_code);
  event.Set("modifiers", modifiers);
  if (with_text && !key.text.empty()) {
    event.Set("text", key.text);
    event.Set("unmodifiedText", key.text);
  }
  return event;
}

std::string SiteName(const GURL& url) {
  const std::optional<Site> site = SiteOf(url);
  return site ? site->domain : std::string(url.host());
}

}  // namespace

AgentTab::AgentTab(AgentSession& session, tabs::TabInterface& tab, int number)
    : session_(session), tab_(&tab), number_(number) {
  Observe(tab.GetContents());
  discard_subscription_ = tab.RegisterWillDiscardContents(base::BindRepeating(
      &AgentTab::OnWillDiscardContents, weak_factory_.GetWeakPtr()));
}

AgentTab::~AgentTab() {
  call_weak_factory_.InvalidateWeakPtrs();
  cdp_.reset();
  if (content::WebContents* web_contents = contents()) {
    RemoveAgentBar(*web_contents);
  }
}

content::WebContents* AgentTab::contents() {
  return web_contents();
}

void AgentTab::OnWillDiscardContents(tabs::TabInterface* tab,
                                     content::WebContents* old_contents,
                                     content::WebContents* new_contents) {
  // The tab's page is replaced (memory saving): a new CDP session and new
  // references, the bar in the new contents.
  RemoveAgentBar(*old_contents);
  cdp_.reset();
  file_chooser_intercepted_ = false;
  first_valid_ref_ = next_ref_;
  ref_nodes_.clear();
  Observe(new_contents);
  ShowBar(std::u16string());
  if (busy()) {
    Fail("the tab's page was reloaded by the browser to save memory: try "
         "again.");
  }
}

// Calls.

bool AgentTab::Begin(int call_id, Done& done) {
  if (busy()) {
    std::move(done).Run(mcp::ToolResult::Error(base::StrCat(
        {"tab ", base::NumberToString(number_),
         " is busy with another call: wait for it to finish."})));
    return false;
  }
  if (!contents()) {
    std::move(done).Run(mcp::ToolResult::Error("the tab has no page."));
    return false;
  }
  call_id_ = call_id;
  done_ = std::move(done);
  return true;
}

void AgentTab::Finish(mcp::ToolResult result) {
  if (!busy()) {
    return;
  }
  if (!notes_.empty()) {
    mcp::ContentItem item;
    item.text = base::StrCat(
        {"Also in tab ", base::NumberToString(number_), ": ",
         base::JoinString(notes_, " ")});
    result.content.push_back(std::move(item));
    notes_.clear();
  }
  Done done = std::move(done_);
  CancelCall();
  std::move(done).Run(std::move(result));
}

void AgentTab::Fail(std::string message) {
  Finish(mcp::ToolResult::Error(std::move(message)));
}

void AgentTab::CancelCall() {
  call_id_.reset();
  done_.Reset();
  call_weak_factory_.InvalidateWeakPtrs();
  timer_.Stop();
  capture_.RunAndReset();
  awaited_navigation_.reset();
  awaiting_any_navigation_ = false;
  on_navigation_finished_.Reset();
  on_load_stopped_.Reset();
}

void AgentTab::AddNote(std::string note) {
  if (notes_.size() < 20) {
    notes_.push_back(std::move(note));
  }
}

// CDP.

CdpClient* AgentTab::Cdp() {
  if (cdp_ && cdp_->attached()) {
    return cdp_.get();
  }
  cdp_ = std::make_unique<CdpClient>(
      base::BindRepeating(&AgentTab::OnCdpEvent, weak_factory_.GetWeakPtr()),
      base::BindOnce(&AgentTab::OnCdpClosed, weak_factory_.GetWeakPtr()));
  if (!contents() || !cdp_->Attach(*contents())) {
    cdp_.reset();
    return nullptr;
  }
  // File choosers opened in the page are not shown while the agent has
  // control (design D8); Page.fileChooserOpened tells the agent.
  cdp_->Send("Page.enable", base::DictValue(), base::DoNothing());
  SetUserHasControl(user_has_control_);
  return cdp_.get();
}

void AgentTab::OnCdpEvent(std::string_view method,
                          const base::DictValue& params) {
  if (method == "Page.fileChooserOpened" && file_chooser_intercepted_) {
    AddNote(
        "A file chooser opened and was cancelled: choosing files is for the "
        "user. Hand this step to the user with hand_over.");
  }
}

void AgentTab::OnCdpClosed() {
  // Attached again on the next call, when the page allows it.
  cdp_.reset();
  file_chooser_intercepted_ = false;
}

void AgentTab::SetUserHasControl(bool user_has_control) {
  user_has_control_ = user_has_control;
  if (!cdp_ || !cdp_->attached()) {
    return;
  }
  file_chooser_intercepted_ = !user_has_control;
  cdp_->Send("Page.setInterceptFileChooserDialog",
             base::DictValue()
                 .Set("enabled", !user_has_control)
                 .Set("cancel", true),
             base::DoNothing());
}

void AgentTab::Command(std::string_view method,
                       base::DictValue params,
                       base::OnceCallback<void(base::DictValue)> next) {
  CdpClient* const cdp = Cdp();
  if (!cdp) {
    Fail("the agent cannot use this tab's page.");
    return;
  }
  cdp->Send(method, std::move(params),
            base::BindOnce(
                [](base::WeakPtr<AgentTab> self, std::string method,
                   base::OnceCallback<void(base::DictValue)> next,
                   CdpClient::Result result) {
                  if (!self) {
                    return;
                  }
                  if (!result.has_value()) {
                    // A node id the page no longer has: a stale reference.
                    if (result.error().find("No node") != std::string::npos ||
                        result.error().find("not found") !=
                            std::string::npos) {
                      self->Fail(
                          "the element is no longer in the page: read the "
                          "page again with read_page or find.");
                      return;
                    }
                    self->Fail(base::StrCat(
                        {"the browser could not do this (", method, ": ",
                         result.error(), ")."}));
                    return;
                  }
                  std::move(next).Run(std::move(*result));
                },
                CallWeakPtr(), std::string(method), std::move(next)));
}

// Navigation and loading.

void AgentTab::DidFinishNavigation(content::NavigationHandle* navigation) {
  if (!navigation->IsInPrimaryMainFrame()) {
    return;
  }
  if (navigation->HasCommitted() && !navigation->IsSameDocument()) {
    // References belong to the page they were read in (design D6).
    first_valid_ref_ = next_ref_;
    ref_nodes_.clear();
  }
  const bool awaited =
      awaiting_any_navigation_ ||
      (awaited_navigation_ &&
       *awaited_navigation_ == navigation->GetNavigationId());
  if (awaited && on_navigation_finished_) {
    awaited_navigation_.reset();
    awaiting_any_navigation_ = false;
    std::move(on_navigation_finished_).Run(*navigation);
  }
}

void AgentTab::DidStopLoading() {
  if (on_load_stopped_) {
    timer_.Stop();
    std::move(on_load_stopped_).Run();
  }
}

void AgentTab::WaitForLoad(base::TimeDelta timeout, base::OnceClosure next) {
  if (!contents() || !contents()->IsLoading()) {
    std::move(next).Run();
    return;
  }
  auto [first, second] = base::SplitOnceCallback(std::move(next));
  on_load_stopped_ = std::move(first);
  timer_.Start(FROM_HERE, timeout,
               base::BindOnce(
                   [](base::WeakPtr<AgentTab> self, base::OnceClosure next) {
                     if (self) {
                       self->on_load_stopped_.Reset();
                       std::move(next).Run();
                     }
                   },
                   CallWeakPtr(), std::move(second)));
}

void AgentTab::FinishWithPageState(std::string text) {
  content::WebContents* const web_contents = contents();
  const GURL url = web_contents ? web_contents->GetLastCommittedURL() : GURL();
  std::string state;
  const bool error_page =
      web_contents && web_contents->GetPrimaryMainFrame()->IsErrorDocument();
  switch (KindOfAddress(url)) {
    case AddressKind::kBlank:
      state = "The tab shows an empty page (about:blank).";
      break;
    case AddressKind::kBrowserPage:
      state = "The tab shows a page that is not available to the agent.";
      break;
    case AddressKind::kWeb:
      if (error_page) {
        state = base::StrCat({"The tab shows an error page for ",
                              SiteName(url), "."});
      } else if (session_->PermissionFor(url) != SitePermission::kAllowed) {
        // Not even the title before the user allows the site (spec:
        // permission per site).
        state = base::StrCat(
            {"The tab is now on ", SiteName(url),
             ", which the user has not allowed yet: reading it will ask the "
             "user."});
      } else {
        state = base::StrCat(
            {"Title: ",
             WrapPageContent(SiteName(url),
                             base::UTF16ToUTF8(web_contents->GetTitle())),
             "\nAddress: ", url.spec()});
        if (web_contents->IsLoading()) {
          state += "\nThe page is still loading.";
        }
      }
      break;
  }
  Finish(mcp::ToolResult::Text(base::StrCat({text, "\n", state})));
}

void AgentTab::SettleThenFinish(std::string text) {
  const GURL before = contents() ? contents()->GetLastCommittedURL() : GURL();
  timer_.Start(
      FROM_HERE, kSettleDelay,
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self, GURL before, std::string text) {
            if (!self || !self->contents()) {
              return;
            }
            if (self->contents()->IsLoading()) {
              self->WaitForLoad(
                  kActionLoadTimeout,
                  base::BindOnce(&AgentTab::FinishWithPageState,
                                 self->CallWeakPtr(), std::move(text)));
              return;
            }
            if (self->contents()->GetLastCommittedURL() != before) {
              self->FinishWithPageState(std::move(text));
              return;
            }
            self->Finish(mcp::ToolResult::Text(std::move(text)));
          },
          CallWeakPtr(), before, std::move(text)));
}

void AgentTab::Navigate(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  content::NavigationController& controller = contents()->GetController();
  const std::string* url = args.FindString("url");
  const std::string* action = args.FindString("action");
  if (url) {
    content::NavigationController::LoadURLParams params{GURL(*url)};
    params.transition_type = ui::PAGE_TRANSITION_AUTO_TOPLEVEL;
    base::WeakPtr<content::NavigationHandle> handle =
        controller.LoadURLWithParams(params);
    if (!handle) {
      // Stopped at once, by the navigation throttle for example: its note
      // says why.
      FinishWithPageState("The navigation did not start.");
      return;
    }
    awaited_navigation_ = handle->GetNavigationId();
  } else if (action && *action == "back") {
    if (!controller.CanGoBack()) {
      Fail("there is no page to go back to in this tab.");
      return;
    }
    awaiting_any_navigation_ = true;
    controller.GoBack();
  } else if (action && *action == "forward") {
    if (!controller.CanGoForward()) {
      Fail("there is no page to go forward to in this tab.");
      return;
    }
    awaiting_any_navigation_ = true;
    controller.GoForward();
  } else if (action && *action == "reload") {
    awaiting_any_navigation_ = true;
    controller.Reload(content::ReloadType::NORMAL, /*check_for_repost=*/true);
  } else {
    Fail("give url, or action back, forward or reload.");
    return;
  }
  on_navigation_finished_ = base::BindOnce(
      [](base::WeakPtr<AgentTab> self,
         content::NavigationHandle& navigation) {
        if (!self) {
          return;
        }
        if (!navigation.HasCommitted()) {
          self->FinishWithPageState(base::StrCat(
              {"The navigation did not complete (",
               net::ErrorToShortString(navigation.GetNetErrorCode()), ")."}));
          return;
        }
        if (navigation.IsErrorPage()) {
          self->FinishWithPageState(base::StrCat(
              {"The page could not be loaded (",
               net::ErrorToShortString(navigation.GetNetErrorCode()), ")."}));
          return;
        }
        self->WaitForLoad(kLoadTimeout,
                          base::BindOnce(&AgentTab::FinishWithPageState,
                                         self->CallWeakPtr(), "Loaded."));
      },
      CallWeakPtr());
}

void AgentTab::Wait(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  if (args.FindBool("load").value_or(false)) {
    WaitForLoad(kLoadTimeout, base::BindOnce(
                                  [](base::WeakPtr<AgentTab> self) {
                                    if (!self) {
                                      return;
                                    }
                                    self->Finish(mcp::ToolResult::Text(
                                        self->contents()->IsLoading()
                                            ? "The page is still loading "
                                              "after 30 seconds."
                                            : "The page has loaded."));
                                  },
                                  CallWeakPtr()));
    return;
  }
  const std::optional<double> seconds = args.FindDouble("seconds");
  if (!seconds || *seconds < 0) {
    Fail("give seconds (at most 10) or load.");
    return;
  }
  const base::TimeDelta delay =
      std::min(base::Seconds(*seconds), kMaxWait);
  timer_.Start(FROM_HERE, delay,
               base::BindOnce(
                   [](base::WeakPtr<AgentTab> self, base::TimeDelta delay) {
                     if (self) {
                       self->Finish(mcp::ToolResult::Text(base::StrCat(
                           {"Waited ",
                            base::NumberToString(delay.InSecondsF()),
                            " seconds."})));
                     }
                   },
                   CallWeakPtr(), delay));
}

// Reading.

void AgentTab::Screenshot(int call_id, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  Command(
      "Page.getLayoutMetrics", base::DictValue(),
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self, base::DictValue metrics) {
            const base::DictValue* viewport =
                metrics.FindDict("cssVisualViewport");
            const double css_width =
                viewport ? viewport->FindDouble("clientWidth").value_or(0) : 0;
            self->Command(
                "Page.captureScreenshot",
                base::DictValue()
                    .Set("format", "jpeg")
                    .Set("quality", 90)
                    .Set("captureBeyondViewport", false),
                base::BindOnce(
                    [](base::WeakPtr<AgentTab> self, double css_width,
                       base::DictValue result) {
                      const std::string* data = result.FindString("data");
                      std::optional<std::vector<uint8_t>> jpeg =
                          data ? base::Base64Decode(*data) : std::nullopt;
                      SkBitmap bitmap =
                          jpeg ? gfx::JPEGCodec::Decode(*jpeg) : SkBitmap();
                      if (bitmap.isNull() || bitmap.width() <= 0) {
                        self->Fail("the screenshot could not be taken.");
                        return;
                      }
                      if (bitmap.width() > kMaxScreenshotWidth) {
                        const int height = static_cast<int>(std::round(
                            static_cast<double>(bitmap.height()) *
                            kMaxScreenshotWidth / bitmap.width()));
                        bitmap = skia::ImageOperations::Resize(
                            bitmap, skia::ImageOperations::RESIZE_GOOD,
                            kMaxScreenshotWidth, std::max(height, 1));
                      }
                      std::optional<std::vector<uint8_t>> encoded =
                          gfx::JPEGCodec::Encode(bitmap, kScreenshotQuality);
                      if (!encoded) {
                        self->Fail("the screenshot could not be encoded.");
                        return;
                      }
                      self->screenshot_scale_ =
                          css_width > 0 ? bitmap.width() / css_width : 1.0;
                      // Nothing of a site the user has not allowed.
                      const Decision decision =
                          self->session_->CheckNow(*self, std::nullopt);
                      if (decision.outcome != Decision::Outcome::kAllow) {
                        self->Fail(decision.message.empty()
                                       ? "the page changed: call again."
                                       : decision.message);
                        return;
                      }
                      mcp::ToolResult tool_result;
                      mcp::ContentItem image;
                      image.type = mcp::ContentItem::Type::kImage;
                      image.data = base::Base64Encode(*encoded);
                      image.mime_type = "image/jpeg";
                      tool_result.content.push_back(std::move(image));
                      mcp::ContentItem text;
                      text.text = base::StrCat(
                          {"Screenshot of tab ",
                           base::NumberToString(self->number_), " (",
                           SiteName(self->contents()->GetLastCommittedURL()),
                           "), ", base::NumberToString(bitmap.width()), "x",
                           base::NumberToString(bitmap.height()),
                           " pixels. The image is the site's content. click "
                           "and scroll take x and y in this image's pixels."});
                      tool_result.content.push_back(std::move(text));
                      self->Finish(std::move(tool_result));
                    },
                    self, css_width));
          },
          CallWeakPtr()));
}

void AgentTab::ReadTree(base::OnceCallback<void(base::ListValue nodes,
                                                std::set<int> private_nodes)>
                            next) {
  Command(
      "DOM.getDocument", base::DictValue().Set("depth", 0),
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self,
             base::OnceCallback<void(base::ListValue, std::set<int>)> next,
             base::DictValue document) {
            const base::DictValue* root = document.FindDict("root");
            const std::optional<int> root_id =
                root ? root->FindInt("nodeId") : std::nullopt;
            if (!root_id) {
              self->Fail("the page could not be read.");
              return;
            }
            self->Command(
                "DOM.querySelectorAll",
                base::DictValue()
                    .Set("nodeId", *root_id)
                    .Set("selector", kPrivateFieldsSelector),
                base::BindOnce(
                    [](base::WeakPtr<AgentTab> self,
                       base::OnceCallback<void(base::ListValue,
                                               std::set<int>)> next,
                       base::DictValue found) {
                      std::vector<int> node_ids;
                      if (const base::ListValue* ids =
                              found.FindList("nodeIds")) {
                        for (const base::Value& id : *ids) {
                          if (id.is_int() &&
                              node_ids.size() < kMaxPrivateFields) {
                            node_ids.push_back(id.GetInt());
                          }
                        }
                      }
                      // Then the tree, with the private fields known.
                      auto read_tree = base::BindOnce(
                          [](base::WeakPtr<AgentTab> self,
                             base::OnceCallback<void(base::ListValue,
                                                     std::set<int>)> next,
                             std::vector<std::optional<int>> private_ids) {
                            if (!self) {
                              return;
                            }
                            std::set<int> private_nodes;
                            for (const std::optional<int>& id : private_ids) {
                              if (id) {
                                private_nodes.insert(*id);
                              }
                            }
                            self->Command(
                                "Accessibility.getFullAXTree",
                                base::DictValue(),
                                base::BindOnce(
                                    [](base::OnceCallback<void(
                                           base::ListValue, std::set<int>)>
                                           next,
                                       std::set<int> private_nodes,
                                       base::DictValue tree) {
                                      base::ListValue* nodes =
                                          tree.FindList("nodes");
                                      std::move(next).Run(
                                          nodes ? std::move(*nodes)
                                                : base::ListValue(),
                                          std::move(private_nodes));
                                    },
                                    std::move(next),
                                    std::move(private_nodes)));
                          },
                          self, std::move(next));
                      const auto barrier =
                          base::BarrierCallback<std::optional<int>>(
                              node_ids.size(), std::move(read_tree));
                      for (int node_id : node_ids) {
                        CdpClient* cdp = self->Cdp();
                        if (!cdp) {
                          barrier.Run(std::nullopt);
                          continue;
                        }
                        cdp->Send(
                            "DOM.describeNode",
                            base::DictValue().Set("nodeId", node_id),
                            base::BindOnce(
                                [](base::RepeatingCallback<void(
                                       std::optional<int>)> barrier,
                                   CdpClient::Result result) {
                                  const base::DictValue* node =
                                      result.has_value()
                                          ? result->FindDict("node")
                                          : nullptr;
                                  if (node && (IsPasswordNode(*node) ||
                                               IsPaymentCardNode(*node))) {
                                    barrier.Run(
                                        node->FindInt("backendNodeId"));
                                    return;
                                  }
                                  barrier.Run(std::nullopt);
                                },
                                barrier));
                      }
                    },
                    self, std::move(next)));
          },
          CallWeakPtr(), std::move(next)));
}

void AgentTab::ReadPage(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  const bool interactive_only =
      args.FindBool("interactive_only").value_or(false);
  ReadTree(base::BindOnce(
      [](base::WeakPtr<AgentTab> self, bool interactive_only,
         base::ListValue nodes, std::set<int> private_nodes) {
        AxTextOptions options;
        options.interactive_only = interactive_only;
        options.private_nodes = std::move(private_nodes);
        options.first_ref = self->next_ref_;
        AxText text = FormatAxTree(ParseAxNodes(nodes), options);
        const Decision decision = self->session_->CheckNow(*self, std::nullopt);
        if (decision.outcome != Decision::Outcome::kAllow) {
          self->Fail(decision.message.empty() ? "the page changed: call again."
                                              : decision.message);
          return;
        }
        self->first_valid_ref_ = self->next_ref_;
        self->ref_nodes_ = std::move(text.ref_nodes);
        self->next_ref_ += static_cast<int>(self->ref_nodes_.size());
        const GURL url = self->contents()->GetLastCommittedURL();
        std::string result = base::StrCat(
            {"Tab ", base::NumberToString(self->number_), ", ",
             url.possibly_invalid_spec(),
             ". References are valid until the next read_page or find of this "
             "tab, or until it navigates.\n",
             WrapPageContent(SiteName(url), text.text)});
        if (text.cut) {
          result +=
              "\nThe page has more: use find, or read_page with "
              "interactive_only.";
        }
        self->Finish(mcp::ToolResult::Text(std::move(result)));
      },
      CallWeakPtr(), interactive_only));
}

void AgentTab::Find(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  const std::string* query = args.FindString("query");
  if (!query || base::TrimWhitespaceASCII(*query, base::TRIM_ALL).empty()) {
    Fail("give query, the words to look for.");
    return;
  }
  ReadTree(base::BindOnce(
      [](base::WeakPtr<AgentTab> self, std::string query,
         base::ListValue nodes, std::set<int> private_nodes) {
        AxTextOptions options;
        options.private_nodes = std::move(private_nodes);
        options.first_ref = self->next_ref_;
        AxText text = FindInAxTree(ParseAxNodes(nodes), query, options);
        const Decision decision = self->session_->CheckNow(*self, std::nullopt);
        if (decision.outcome != Decision::Outcome::kAllow) {
          self->Fail(decision.message.empty() ? "the page changed: call again."
                                              : decision.message);
          return;
        }
        self->first_valid_ref_ = self->next_ref_;
        self->ref_nodes_ = std::move(text.ref_nodes);
        self->next_ref_ += static_cast<int>(self->ref_nodes_.size());
        const GURL url = self->contents()->GetLastCommittedURL();
        if (self->ref_nodes_.empty()) {
          self->Finish(mcp::ToolResult::Text(
              "No element matches. Try other words, or read_page."));
          return;
        }
        std::string result = base::StrCat(
            {base::NumberToString(self->ref_nodes_.size()),
             " elements match in tab ", base::NumberToString(self->number_),
             ":\n", WrapPageContent(SiteName(url), text.text)});
        if (text.cut) {
          result += "\nMore elements match: use more precise words.";
        }
        self->Finish(mcp::ToolResult::Text(std::move(result)));
      },
      CallWeakPtr(), *query));
}

void AgentTab::PageText(int call_id, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  ai_summary::ExtractPageText(
      *contents(),
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self,
             std::optional<ai_summary::PageText> page) {
            if (!self) {
              return;
            }
            if (!page) {
              self->Fail(
                  "the page's text could not be read: wait for it to load "
                  "and try again.");
              return;
            }
            const Decision decision =
                self->session_->CheckNow(*self, std::nullopt);
            if (decision.outcome != Decision::Outcome::kAllow) {
              self->Fail(decision.message.empty()
                             ? "the page changed: call again."
                             : decision.message);
              return;
            }
            const ai_summary::CutTextResult cut =
                ai_summary::CutText(page->text, kMaxPageTextChars);
            const GURL url = self->contents()->GetLastCommittedURL();
            std::string text = page->title.empty()
                                   ? cut.text
                                   : base::StrCat({page->title, "\n\n",
                                                   cut.text});
            std::string result = base::StrCat(
                {"The main text of tab ", base::NumberToString(self->number_),
                 ", ", url.possibly_invalid_spec(), ":\n",
                 WrapPageContent(SiteName(url), text)});
            if (cut.truncated) {
              result += "\nThe text was cut at 50,000 characters.";
            }
            self->Finish(mcp::ToolResult::Text(std::move(result)));
          },
          CallWeakPtr()));
}

// Targets (design D7, step 5).

std::optional<int> AgentTab::NodeOfRef(const base::DictValue& args) {
  const std::optional<int> ref = args.FindInt("ref");
  if (!ref) {
    return std::nullopt;
  }
  if (*ref < first_valid_ref_ || *ref >= next_ref_ ||
      static_cast<size_t>(*ref - first_valid_ref_) >= ref_nodes_.size()) {
    return std::nullopt;
  }
  return ref_nodes_[static_cast<size_t>(*ref - first_valid_ref_)];
}

std::optional<gfx::PointF> AgentTab::PointOfArgs(const base::DictValue& args) {
  const std::optional<double> x = args.FindDouble("x");
  const std::optional<double> y = args.FindDouble("y");
  if (!x || !y || *x < 0 || *y < 0) {
    return std::nullopt;
  }
  const double scale = screenshot_scale_ > 0 ? screenshot_scale_ : 1.0;
  return gfx::PointF(static_cast<float>(*x / scale),
                     static_cast<float>(*y / scale));
}

void AgentTab::PointOfNode(int node,
                           base::OnceCallback<void(gfx::PointF)> next) {
  Command(
      "DOM.scrollIntoViewIfNeeded", base::DictValue().Set("backendNodeId", node),
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self, int node,
             base::OnceCallback<void(gfx::PointF)> next, base::DictValue) {
            self->Command(
                "DOM.getBoxModel", base::DictValue().Set("backendNodeId", node),
                base::BindOnce(
                    [](base::WeakPtr<AgentTab> self,
                       base::OnceCallback<void(gfx::PointF)> next,
                       base::DictValue result) {
                      const base::DictValue* model = result.FindDict("model");
                      const base::ListValue* quad =
                          model ? model->FindList("border") : nullptr;
                      if (!quad || quad->size() != 8) {
                        self->Fail("the element has no box on screen.");
                        return;
                      }
                      double x = 0;
                      double y = 0;
                      for (size_t i = 0; i < 8; i += 2) {
                        x += (*quad)[i].GetIfDouble().value_or(0);
                        y += (*quad)[i + 1].GetIfDouble().value_or(0);
                      }
                      std::move(next).Run(gfx::PointF(
                          static_cast<float>(x / 4), static_cast<float>(y / 4)));
                    },
                    self, std::move(next)));
          },
          CallWeakPtr(), node, std::move(next)));
}

content::RenderFrameHost* AgentTab::FrameOf(std::string_view frame_id) {
  content::RenderFrameHost* found = nullptr;
  if (!contents() || frame_id.empty()) {
    return nullptr;
  }
  contents()->GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [&found, frame_id](content::RenderFrameHost* frame) {
        if (!found && base::EqualsCaseInsensitiveASCII(
                          frame->GetDevToolsFrameToken().ToString(),
                          frame_id)) {
          found = frame;
        }
      });
  return found;
}

void AgentTab::AddNodeToTarget(const base::DictValue& node,
                               std::optional<std::string> frame_id,
                               InputTarget& target) {
  target.is_password = target.is_password || IsPasswordNode(node);
  target.is_payment_card = target.is_payment_card || IsPaymentCardNode(node);
  auto note_frame = [&target](content::RenderFrameHost* frame) {
    if (!frame) {
      return;
    }
    const GURL& url = frame->GetLastCommittedURL();
    if (IsChallengeFrameUrl(url)) {
      target.frame_url = url;
    } else if (target.frame_url.is_empty()) {
      target.frame_url = url;
    }
  };
  // The frame that holds the node, and the frames around it.
  if (frame_id) {
    for (content::RenderFrameHost* frame = FrameOf(*frame_id); frame;
         frame = frame->GetParent()) {
      note_frame(frame);
    }
  }
  // A frame's element: the frames inside it, which the input would reach.
  if (const std::string* child_id = node.FindString("frameId")) {
    if (content::RenderFrameHost* child = FrameOf(*child_id)) {
      child->ForEachRenderFrameHost(
          [&note_frame](content::RenderFrameHost* frame) {
            if (IsChallengeFrameUrl(frame->GetLastCommittedURL())) {
              note_frame(frame);
            }
          });
    }
  }
}

void AgentTab::TargetAt(gfx::PointF point,
                        std::optional<int> ref_node,
                        base::OnceCallback<void(InputTarget)> next) {
  Command(
      "DOM.getNodeForLocation",
      base::DictValue()
          .Set("x", static_cast<int>(point.x()))
          .Set("y", static_cast<int>(point.y()))
          .Set("includeUserAgentShadowDOM", false),
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self, std::optional<int> ref_node,
             base::OnceCallback<void(InputTarget)> next,
             base::DictValue hit) {
            const std::optional<int> node = hit.FindInt("backendNodeId");
            const std::string* frame_id = hit.FindString("frameId");
            if (!node) {
              self->Fail("there is nothing at that point of the page.");
              return;
            }
            std::optional<std::string> frame =
                frame_id ? std::optional<std::string>(*frame_id)
                         : std::nullopt;
            self->Command(
                "DOM.describeNode", base::DictValue().Set("backendNodeId", *node),
                base::BindOnce(
                    [](base::WeakPtr<AgentTab> self,
                       std::optional<int> ref_node,
                       std::optional<std::string> frame,
                       base::OnceCallback<void(InputTarget)> next,
                       base::DictValue described) {
                      InputTarget target;
                      if (const base::DictValue* hit_node =
                              described.FindDict("node")) {
                        self->AddNodeToTarget(*hit_node, frame, target);
                      }
                      if (!ref_node) {
                        std::move(next).Run(std::move(target));
                        return;
                      }
                      self->Command(
                          "DOM.describeNode",
                          base::DictValue().Set("backendNodeId", *ref_node),
                          base::BindOnce(
                              [](base::WeakPtr<AgentTab> self,
                                 InputTarget target,
                                 base::OnceCallback<void(InputTarget)> next,
                                 base::DictValue described) {
                                if (const base::DictValue* ref =
                                        described.FindDict("node")) {
                                  self->AddNodeToTarget(*ref, std::nullopt,
                                                        target);
                                }
                                std::move(next).Run(std::move(target));
                              },
                              self, std::move(target), std::move(next)));
                    },
                    self, ref_node, std::move(frame), std::move(next)));
          },
          CallWeakPtr(), ref_node, std::move(next)));
}

void AgentTab::FocusedTarget(base::OnceCallback<void(InputTarget)> next) {
  InputTarget target;
  content::RenderFrameHost* const focused = contents()->GetFocusedFrame();
  for (content::RenderFrameHost* frame = focused; frame;
       frame = frame->GetParent()) {
    if (IsChallengeFrameUrl(frame->GetLastCommittedURL())) {
      target.frame_url = frame->GetLastCommittedURL();
    }
  }
  if (target.frame_url.is_empty() && focused) {
    target.frame_url = focused->GetLastCommittedURL();
  }
  // A focused password field, in any frame of the page, as the input
  // method sees it.
  if (content::RenderWidgetHostView* view =
          contents()->GetRenderWidgetHostView()) {
    if (ui::TextInputClient* client = view->GetTextInputClient()) {
      if (client->GetTextInputType() == ui::TEXT_INPUT_TYPE_PASSWORD) {
        target.is_password = true;
      }
    }
  }
  // The main frame's focused element, for its autocomplete attribute.
  Command(
      "DOM.getDocument", base::DictValue().Set("depth", 0),
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self, InputTarget target,
             base::OnceCallback<void(InputTarget)> next,
             base::DictValue document) {
            const base::DictValue* root = document.FindDict("root");
            const std::optional<int> root_id =
                root ? root->FindInt("nodeId") : std::nullopt;
            if (!root_id) {
              std::move(next).Run(std::move(target));
              return;
            }
            self->Command(
                "DOM.querySelector",
                base::DictValue().Set("nodeId", *root_id).Set("selector",
                                                              ":focus"),
                base::BindOnce(
                    [](base::WeakPtr<AgentTab> self, InputTarget target,
                       base::OnceCallback<void(InputTarget)> next,
                       base::DictValue found) {
                      const int node_id = found.FindInt("nodeId").value_or(0);
                      if (!node_id) {
                        std::move(next).Run(std::move(target));
                        return;
                      }
                      self->Command(
                          "DOM.describeNode",
                          base::DictValue().Set("nodeId", node_id),
                          base::BindOnce(
                              [](base::WeakPtr<AgentTab> self,
                                 InputTarget target,
                                 base::OnceCallback<void(InputTarget)> next,
                                 base::DictValue described) {
                                if (const base::DictValue* node =
                                        described.FindDict("node")) {
                                  self->AddNodeToTarget(*node, std::nullopt,
                                                        target);
                                }
                                std::move(next).Run(std::move(target));
                              },
                              self, std::move(target), std::move(next)));
                    },
                    self, std::move(target), std::move(next)));
          },
          CallWeakPtr(), std::move(target), std::move(next)));
}

bool AgentTab::CheckTarget(const InputTarget& target) {
  const Decision decision = session_->CheckNow(*this, target);
  if (decision.outcome == Decision::Outcome::kAllow) {
    return true;
  }
  Fail(decision.message.empty() ? "the page changed: read it again."
                                : decision.message);
  return false;
}

// Acting.

void AgentTab::ClickAt(gfx::PointF point,
                       std::string button,
                       int count,
                       base::OnceClosure next) {
  std::vector<base::DictValue> events;
  events.push_back(base::DictValue()
                       .Set("type", "mouseMoved")
                       .Set("x", static_cast<double>(point.x()))
                       .Set("y", static_cast<double>(point.y())));
  for (int i = 1; i <= count; ++i) {
    for (const char* type : {"mousePressed", "mouseReleased"}) {
      events.push_back(base::DictValue()
                           .Set("type", type)
                           .Set("x", static_cast<double>(point.x()))
                           .Set("y", static_cast<double>(point.y()))
                           .Set("button", button)
                           .Set("clickCount", i));
    }
  }
  // One after the other, each after the page took the one before.
  base::OnceClosure chain = std::move(next);
  for (auto it = events.rbegin(); it != events.rend(); ++it) {
    chain = base::BindOnce(
        [](base::WeakPtr<AgentTab> self, base::DictValue event,
           base::OnceClosure next) {
          if (!self) {
            return;
          }
          self->Command("Input.dispatchMouseEvent", std::move(event),
                        base::IgnoreArgs<base::DictValue>(std::move(next)));
        },
        CallWeakPtr(), std::move(*it), std::move(chain));
  }
  std::move(chain).Run();
}

void AgentTab::SendKeys(std::vector<KeyPress> presses,
                        base::OnceClosure next) {
  std::vector<base::DictValue> events;
  for (const KeyPress& press : presses) {
    int held = 0;
    for (const KeyDefinition& modifier : press.modifier_keys) {
      held |= ModifierBit(modifier.key);
      events.push_back(KeyEvent("rawKeyDown", modifier, held, false));
    }
    events.push_back(KeyEvent(press.key.text.empty() ? "rawKeyDown" : "keyDown",
                              press.key, press.modifiers, true));
    events.push_back(KeyEvent("keyUp", press.key, press.modifiers, false));
    for (auto it = press.modifier_keys.rbegin();
         it != press.modifier_keys.rend(); ++it) {
      held &= ~ModifierBit(it->key);
      events.push_back(KeyEvent("keyUp", *it, held, false));
    }
  }
  base::OnceClosure chain = std::move(next);
  for (auto it = events.rbegin(); it != events.rend(); ++it) {
    chain = base::BindOnce(
        [](base::WeakPtr<AgentTab> self, base::DictValue event,
           base::OnceClosure next) {
          if (!self) {
            return;
          }
          self->Command("Input.dispatchKeyEvent", std::move(event),
                        base::IgnoreArgs<base::DictValue>(std::move(next)));
        },
        CallWeakPtr(), std::move(*it), std::move(chain));
  }
  std::move(chain).Run();
}

void AgentTab::Click(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  const std::string* button_arg = args.FindString("button");
  const std::string button = button_arg ? *button_arg : "left";
  if (button != "left" && button != "right" && button != "middle") {
    Fail("button is left, right or middle.");
    return;
  }
  const int count = std::clamp(args.FindInt("count").value_or(1), 1, 3);
  auto act = [](base::WeakPtr<AgentTab> self, std::optional<int> ref_node,
                std::string button, int count, gfx::PointF point) {
    self->TargetAt(
        point, ref_node,
        base::BindOnce(
            [](base::WeakPtr<AgentTab> self, gfx::PointF point,
               std::string button, int count, InputTarget target) {
              if (!self->CheckTarget(target)) {
                return;
              }
              self->ClickAt(point, button, count,
                            base::BindOnce(&AgentTab::SettleThenFinish,
                                           self->CallWeakPtr(), "Clicked."));
            },
            self, point, std::move(button), count));
  };
  if (args.contains("ref")) {
    const std::optional<int> node = NodeOfRef(args);
    if (!node) {
      Fail("the reference is not valid any more: read the page again with "
           "read_page or find.");
      return;
    }
    PointOfNode(*node, base::BindOnce(act, CallWeakPtr(), node, button, count));
    return;
  }
  const std::optional<gfx::PointF> point = PointOfArgs(args);
  if (!point) {
    Fail("give ref, or x and y from the last screenshot.");
    return;
  }
  act(CallWeakPtr(), std::nullopt, button, count, *point);
}

void AgentTab::Type(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  const std::string* text_arg = args.FindString("text");
  if (!text_arg || text_arg->empty()) {
    Fail("give text, the text to type.");
    return;
  }
  const std::u16string wide = base::UTF8ToUTF16(*text_arg);
  if (wide.size() > kMaxTypedChars) {
    Fail("the text is too long: type at most 10,000 characters at once.");
    return;
  }
  // Input.insertText types the text as it is, with its diacritics, without
  // an input method (design D6).
  auto type = [](base::WeakPtr<AgentTab> self, std::string text,
                 std::optional<InputTarget> ref_target) {
    self->FocusedTarget(base::BindOnce(
        [](base::WeakPtr<AgentTab> self, std::string text,
           std::optional<InputTarget> ref_target, InputTarget target) {
          if (ref_target) {
            target.is_password |= ref_target->is_password;
            target.is_payment_card |= ref_target->is_payment_card;
            if (IsChallengeFrameUrl(ref_target->frame_url)) {
              target.frame_url = ref_target->frame_url;
            }
          }
          if (!self->CheckTarget(target)) {
            return;
          }
          const size_t length = base::UTF8ToUTF16(text).size();
          self->Command(
              "Input.insertText", base::DictValue().Set("text", text),
              base::BindOnce(
                  [](base::WeakPtr<AgentTab> self, size_t length,
                     base::DictValue) {
                    self->SettleThenFinish(base::StrCat(
                        {"Typed ", base::NumberToString(length),
                         " characters."}));
                  },
                  self, length));
        },
        self, std::move(text), std::move(ref_target)));
  };
  if (!args.contains("ref")) {
    type(CallWeakPtr(), *text_arg, std::nullopt);
    return;
  }
  const std::optional<int> node = NodeOfRef(args);
  if (!node) {
    Fail("the reference is not valid any more: read the page again with "
         "read_page or find.");
    return;
  }
  // The field first: what it is, then focus on it.
  Command(
      "DOM.describeNode", base::DictValue().Set("backendNodeId", *node),
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self, int node, std::string text,
             decltype(type) type, base::DictValue described) {
            InputTarget ref_target;
            if (const base::DictValue* field = described.FindDict("node")) {
              self->AddNodeToTarget(*field, std::nullopt, ref_target);
            }
            // Refused before focus moves to a private field.
            if (!self->CheckTarget(ref_target)) {
              return;
            }
            self->Command(
                "DOM.scrollIntoViewIfNeeded",
                base::DictValue().Set("backendNodeId", node),
                base::BindOnce(
                    [](base::WeakPtr<AgentTab> self, int node,
                       std::string text, decltype(type) type,
                       InputTarget ref_target, base::DictValue) {
                      self->Command(
                          "DOM.focus",
                          base::DictValue().Set("backendNodeId", node),
                          base::BindOnce(
                              [](base::WeakPtr<AgentTab> self,
                                 std::string text, decltype(type) type,
                                 InputTarget ref_target, base::DictValue) {
                                type(self, std::move(text),
                                     std::move(ref_target));
                              },
                              self, std::move(text), type,
                              std::move(ref_target)));
                    },
                    self, node, std::move(text), type,
                    std::move(ref_target)));
          },
          CallWeakPtr(), *node, *text_arg, type));
}

void AgentTab::Key(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  const std::string* keys = args.FindString("keys");
  auto presses = ParseKeyPresses(keys ? *keys : std::string());
  if (!presses.has_value()) {
    Fail(presses.error());
    return;
  }
  FocusedTarget(base::BindOnce(
      [](base::WeakPtr<AgentTab> self, std::vector<KeyPress> presses,
         std::string keys, InputTarget target) {
        if (!self->CheckTarget(target)) {
          return;
        }
        self->SendKeys(std::move(presses),
                       base::BindOnce(&AgentTab::SettleThenFinish,
                                      self->CallWeakPtr(),
                                      base::StrCat({"Pressed ", keys, "."})));
      },
      CallWeakPtr(), *std::move(presses), *keys));
}

void AgentTab::Scroll(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  const std::optional<double> dx_arg = args.FindDouble("dx");
  const std::optional<double> dy_arg = args.FindDouble("dy");
  const bool has_distance = dx_arg.has_value() || dy_arg.has_value();
  const double dx = dx_arg.value_or(0);
  const double dy = dy_arg.value_or(has_distance ? 0 : 500);
  auto wheel = [](base::WeakPtr<AgentTab> self, double dx, double dy,
                  std::optional<int> ref_node, gfx::PointF point) {
    self->TargetAt(
        point, ref_node,
        base::BindOnce(
            [](base::WeakPtr<AgentTab> self, gfx::PointF point, double dx,
               double dy, InputTarget target) {
              if (!self->CheckTarget(target)) {
                return;
              }
              self->Command(
                  "Input.dispatchMouseEvent",
                  base::DictValue()
                      .Set("type", "mouseWheel")
                      .Set("x", static_cast<double>(point.x()))
                      .Set("y", static_cast<double>(point.y()))
                      .Set("deltaX", dx)
                      .Set("deltaY", dy),
                  base::BindOnce(
                      [](base::WeakPtr<AgentTab> self, base::DictValue) {
                        self->SettleThenFinish("Scrolled.");
                      },
                      self));
            },
            self, point, dx, dy));
  };
  if (args.contains("ref")) {
    const std::optional<int> node = NodeOfRef(args);
    if (!node) {
      Fail("the reference is not valid any more: read the page again with "
           "read_page or find.");
      return;
    }
    if (!has_distance) {
      PointOfNode(*node, base::BindOnce(
                             [](base::WeakPtr<AgentTab> self, gfx::PointF) {
                               self->Finish(mcp::ToolResult::Text(
                                   "Scrolled the element into view."));
                             },
                             CallWeakPtr()));
      return;
    }
    PointOfNode(*node, base::BindOnce(wheel, CallWeakPtr(), dx, dy, node));
    return;
  }
  if (args.contains("x") || args.contains("y")) {
    const std::optional<gfx::PointF> point = PointOfArgs(args);
    if (!point) {
      Fail("give both x and y from the last screenshot.");
      return;
    }
    wheel(CallWeakPtr(), dx, dy, std::nullopt, *point);
    return;
  }
  // The middle of the view.
  Command("Page.getLayoutMetrics", base::DictValue(),
          base::BindOnce(
              [](base::WeakPtr<AgentTab> self, decltype(wheel) wheel,
                 double dx, double dy, base::DictValue metrics) {
                const base::DictValue* viewport =
                    metrics.FindDict("cssVisualViewport");
                const double width =
                    viewport ? viewport->FindDouble("clientWidth").value_or(0)
                             : 0;
                const double height =
                    viewport ? viewport->FindDouble("clientHeight").value_or(0)
                             : 0;
                wheel(self, dx, dy, std::nullopt,
                      gfx::PointF(static_cast<float>(width / 2),
                                  static_cast<float>(height / 2)));
              },
              CallWeakPtr(), wheel, dx, dy));
}

void AgentTab::SetValue(int call_id, const base::DictValue& args, Done done) {
  if (!Begin(call_id, done)) {
    return;
  }
  const std::string* value_arg = args.FindString("value");
  if (!value_arg) {
    Fail("give value: an option's text or value, or true or false.");
    return;
  }
  const std::optional<int> node = NodeOfRef(args);
  if (!node) {
    Fail(args.contains("ref")
             ? "the reference is not valid any more: read the page again with "
               "read_page or find."
             : "give ref, the element's reference from read_page or find.");
    return;
  }
  Command(
      "DOM.describeNode",
      base::DictValue().Set("backendNodeId", *node).Set("depth", 3),
      base::BindOnce(
          [](base::WeakPtr<AgentTab> self, int node, std::string value,
             base::DictValue described) {
            const base::DictValue* element = described.FindDict("node");
            const std::string* name =
                element ? element->FindString("nodeName") : nullptr;
            if (!name) {
              self->Fail("the element could not be read.");
              return;
            }
            InputTarget target;
            self->AddNodeToTarget(*element, std::nullopt, target);
            const std::string type =
                base::ToLowerASCII(Attribute(*element, "type"));
            if (base::EqualsCaseInsensitiveASCII(*name, "input") &&
                (type == "checkbox" || type == "radio")) {
              const std::optional<bool> want = ParseBool(value);
              if (!want) {
                self->Fail("for a checkbox or a radio button, value is true or "
                           "false.");
                return;
              }
              if (type == "radio" && !*want) {
                self->Fail("a radio button cannot be cleared: set another "
                           "button of its group.");
                return;
              }
              self->Command(
                  "Accessibility.getPartialAXTree",
                  base::DictValue()
                      .Set("backendNodeId", node)
                      .Set("fetchRelatives", false),
                  base::BindOnce(
                      [](base::WeakPtr<AgentTab> self, int node, bool want,
                         base::DictValue tree) {
                        std::optional<bool> checked;
                        const base::ListValue* nodes = tree.FindList("nodes");
                        if (nodes && !nodes->empty()) {
                          for (const AxNode& ax : ParseAxNodes(*nodes)) {
                            if (ax.backend_node_id == node) {
                              auto it = ax.properties.find("checked");
                              checked = it != ax.properties.end() &&
                                        it->second == "true";
                            }
                          }
                        }
                        if (checked && *checked == want) {
                          self->Finish(mcp::ToolResult::Text(
                              want ? "It was already checked."
                                   : "It was already unchecked."));
                          return;
                        }
                        self->PointOfNode(
                            node,
                            base::BindOnce(
                                [](base::WeakPtr<AgentTab> self, int node,
                                   bool want, gfx::PointF point) {
                                  self->TargetAt(
                                      point, node,
                                      base::BindOnce(
                                          [](base::WeakPtr<AgentTab> self,
                                             gfx::PointF point, bool want,
                                             InputTarget target) {
                                            if (!self->CheckTarget(target)) {
                                              return;
                                            }
                                            self->ClickAt(
                                                point, "left", 1,
                                                base::BindOnce(
                                                    &AgentTab::SettleThenFinish,
                                                    self->CallWeakPtr(),
                                                    want ? "Checked."
                                                         : "Unchecked."));
                                          },
                                          self, point, want));
                                },
                                self, node, want));
                      },
                      self, node, *want));
              return;
            }
            if (!base::EqualsCaseInsensitiveASCII(*name, "select")) {
              self->Fail("set_value works on selects, checkboxes and radio "
                         "buttons. Use type for text fields.");
              return;
            }
            std::vector<const base::DictValue*> options;
            CollectOptions(*element, options);
            // The option's place among those the keys can reach.
            std::optional<int> index;
            std::optional<std::string> chosen;
            for (bool exact : {true, false}) {
              int enabled = 0;
              for (const base::DictValue* option : options) {
                const bool disabled = [&] {
                  const base::ListValue* attributes =
                      option->FindList("attributes");
                  if (!attributes) {
                    return false;
                  }
                  for (size_t i = 0; i + 1 < attributes->size(); i += 2) {
                    if ((*attributes)[i].is_string() &&
                        base::EqualsCaseInsensitiveASCII(
                            (*attributes)[i].GetString(), "disabled")) {
                      return true;
                    }
                  }
                  return false;
                }();
                if (disabled) {
                  continue;
                }
                const std::string label = Attribute(*option, "label");
                const std::string text =
                    label.empty() ? ChildText(*option) : label;
                const std::string option_value = Attribute(*option, "value");
                const bool match =
                    exact ? (text == value || option_value == value)
                          : base::EqualsCaseInsensitiveASCII(
                                base::CollapseWhitespaceASCII(value, true),
                                text);
                if (match && !index) {
                  index = enabled;
                  chosen = text;
                }
                ++enabled;
              }
              if (index) {
                break;
              }
            }
            if (!index) {
              std::vector<std::string> texts;
              for (const base::DictValue* option : options) {
                texts.push_back(ChildText(*option));
              }
              const GURL url = self->contents()->GetLastCommittedURL();
              self->Fail(base::StrCat(
                  {"no option matches. The options are: ",
                   WrapPageContent(SiteName(url),
                                   base::JoinString(texts, " | "))}));
              return;
            }
            if (!self->CheckTarget(target)) {
              return;
            }
            // Home, then down to the option: the keys a user would press,
            // which fire the page's events (Linux and Windows; macOS opens
            // the list instead, decision 0.4(a)).
            std::vector<KeyPress> presses;
            KeyPress home;
            home.key = KeyDefinition{"Home", "Home", 36, std::string()};
            presses.push_back(home);
            KeyPress down;
            down.key = KeyDefinition{"ArrowDown", "ArrowDown", 40, std::string()};
            for (int i = 0; i < *index; ++i) {
              presses.push_back(down);
            }
            self->Command(
                "DOM.focus", base::DictValue().Set("backendNodeId", node),
                base::BindOnce(
                    [](base::WeakPtr<AgentTab> self,
                       std::vector<KeyPress> presses, std::string chosen,
                       base::DictValue) {
                      self->SendKeys(
                          std::move(presses),
                          base::BindOnce(&AgentTab::SettleThenFinish,
                                         self->CallWeakPtr(),
                                         base::StrCat({"Selected \"", chosen,
                                                       "\"."})));
                    },
                    self, std::move(presses), *chosen));
          },
          CallWeakPtr(), *node, *value_arg));
}

// The bar.

void AgentTab::ShowBar(const std::u16string& hand_over_message) {
  content::WebContents* const web_contents = contents();
  if (!web_contents) {
    return;
  }
  AgentBarCallbacks callbacks;
  callbacks.stop = base::BindRepeating(&AgentSession::RequestStop,
                                       session_->GetWeakPtr());
  callbacks.resume = base::BindRepeating(&AgentSession::ResumeAfterHandOver,
                                         session_->GetWeakPtr());
  ShowAgentBar(*web_contents, hand_over_message, callbacks);
}

}  // namespace vietbrowser::ai_agent
