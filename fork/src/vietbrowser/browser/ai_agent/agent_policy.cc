// The rules the browser enforces on every agent call (add-ai-agent, design
// D7). See agent_policy.h.

#include "vietbrowser/browser/ai_agent/agent_policy.h"

#include <utility>

#include "base/json/json_reader.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/url_constants.h"

namespace vietbrowser::ai_agent {

namespace {

std::optional<BlockedCategory> CategoryFromId(std::string_view id) {
  if (id == "bank") {
    return BlockedCategory::kBank;
  }
  if (id == "e-wallet") {
    return BlockedCategory::kEWallet;
  }
  if (id == "payment") {
    return BlockedCategory::kPayment;
  }
  if (id == "crypto") {
    return BlockedCategory::kCrypto;
  }
  return std::nullopt;
}

bool HostIsOrIsUnder(std::string_view host, std::string_view domain) {
  return host == domain ||
         (host.size() > domain.size() && host.ends_with(domain) &&
          host[host.size() - domain.size() - 1] == '.');
}

std::string SiteLabelFor(const CallFacts& facts) {
  if (!facts.url) {
    return std::string();
  }
  const std::optional<Site> site = SiteOf(*facts.url);
  return site ? site->domain : std::string(facts.url->host());
}

}  // namespace

std::string_view BlockedCategoryName(BlockedCategory category) {
  switch (category) {
    case BlockedCategory::kBank:
      return "bank";
    case BlockedCategory::kEWallet:
      return "e-wallet";
    case BlockedCategory::kPayment:
      return "payment service";
    case BlockedCategory::kCrypto:
      return "crypto exchange";
  }
}

BlockedSiteList::BlockedSiteList() = default;
BlockedSiteList::BlockedSiteList(const BlockedSiteList&) = default;
BlockedSiteList& BlockedSiteList::operator=(const BlockedSiteList&) = default;
BlockedSiteList::~BlockedSiteList() = default;

// static
const BlockedSiteList& BlockedSiteList::BuiltIn() {
  static const base::NoDestructor<BlockedSiteList> list([] {
    std::optional<BlockedSiteList> parsed = Parse(kBuiltInBlockedSitesJson);
    // embed_json.py checked the JSON; a list that does not parse is a build
    // mistake, and an empty list would block nothing.
    CHECK(parsed && parsed->size() > 0);
    return *std::move(parsed);
  }());
  return *list;
}

// static
std::optional<BlockedSiteList> BlockedSiteList::Parse(std::string_view json) {
  std::optional<base::DictValue> root =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!root) {
    return std::nullopt;
  }
  const base::ListValue* const categories = root->FindList("categories");
  if (!categories) {
    return std::nullopt;
  }
  BlockedSiteList list;
  for (const base::Value& entry : *categories) {
    const base::DictValue* const dict = entry.GetIfDict();
    if (!dict) {
      return std::nullopt;
    }
    const std::string* const id = dict->FindString("id");
    const base::ListValue* const domains = dict->FindList("domains");
    const std::optional<BlockedCategory> category =
        id ? CategoryFromId(*id) : std::nullopt;
    if (!category || !domains) {
      return std::nullopt;
    }
    for (const base::Value& domain : *domains) {
      if (!domain.is_string() || domain.GetString().empty() ||
          base::ToLowerASCII(domain.GetString()) != domain.GetString()) {
        return std::nullopt;
      }
      list.domains_.emplace(domain.GetString(), *category);
    }
  }
  return list;
}

std::optional<BlockedCategory> BlockedSiteList::Find(
    std::string_view host) const {
  const std::string lower = base::ToLowerASCII(host);
  std::string_view rest = lower;
  // The host, then each parent domain: "a.b.example.com", "b.example.com",
  // "example.com", "com".
  while (!rest.empty()) {
    const auto it = domains_.find(rest);
    if (it != domains_.end() && HostIsOrIsUnder(lower, it->first)) {
      return it->second;
    }
    const size_t dot = rest.find('.');
    if (dot == std::string_view::npos) {
      break;
    }
    rest.remove_prefix(dot + 1);
  }
  return std::nullopt;
}

AddressKind KindOfAddress(const GURL& url) {
  if (url.SchemeIsHTTPOrHTTPS() && url.has_host()) {
    return AddressKind::kWeb;
  }
  if (url.IsAboutBlank()) {
    return AddressKind::kBlank;
  }
  return AddressKind::kBrowserPage;
}

std::string Site::key() const {
  return base::StrCat({scheme, "://", domain});
}

std::optional<Site> SiteOf(const GURL& url) {
  if (KindOfAddress(url) != AddressKind::kWeb) {
    return std::nullopt;
  }
  std::string domain = net::registry_controlled_domains::GetDomainAndRegistry(
      url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  if (domain.empty()) {
    domain = std::string(url.host());
  }
  return Site{std::string(url.scheme()), std::move(domain)};
}

bool IsChallengeFrameUrl(const GURL& url) {
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  const std::string host = base::ToLowerASCII(url.host());
  if (host == "www.google.com" || host == "google.com") {
    return url.path().starts_with("/recaptcha");
  }
  return host == "www.recaptcha.net" || host == "recaptcha.net" ||
         HostIsOrIsUnder(host, "hcaptcha.com") ||
         host == "challenges.cloudflare.com";
}

bool IsPaymentCardAutocomplete(std::string_view autocomplete) {
  for (std::string_view token : base::SplitStringPiece(
           autocomplete, base::kWhitespaceASCII, base::TRIM_WHITESPACE,
           base::SPLIT_WANT_NONEMPTY)) {
    if (base::StartsWith(token, "cc-", base::CompareCase::INSENSITIVE_ASCII)) {
      return true;
    }
  }
  return false;
}

bool MayReadFieldValue(bool is_password, std::string_view autocomplete) {
  return !is_password && !IsPaymentCardAutocomplete(autocomplete);
}

CallFacts::CallFacts() = default;
CallFacts::CallFacts(const CallFacts&) = default;
CallFacts& CallFacts::operator=(const CallFacts&) = default;
CallFacts::~CallFacts() = default;

std::string RefusalMessage(Refusal refusal,
                           const CallFacts& facts,
                           std::optional<BlockedCategory> category) {
  switch (refusal) {
    case Refusal::kStopped:
      return "stopped by the user: the session has ended.";
    case Refusal::kUserHasControl:
      return "the user has control: wait until hand_over returns before "
             "acting again.";
    case Refusal::kTabNotShared:
      return base::StrCat(
          {"tab ", base::NumberToString(facts.tab_number),
           " is no longer shared with the agent: the user closed it or moved "
           "it out of the Claude tab group. Use tabs_list."});
    case Refusal::kBrowserPage:
      return "not available to the agent: browser pages, local files, and "
             "error and warning pages cannot be opened or read.";
    case Refusal::kBlockedSite:
      return base::StrCat(
          {"blocked for the agent: ", SiteLabelFor(facts), " is a ",
           category ? BlockedCategoryName(*category) : "blocked",
           " site. VietBrowser never lets an agent open, read or act on it. "
           "Tell the user to do this step themselves."});
    case Refusal::kSiteDenied:
      return base::StrCat({"the user did not allow this site (",
                           SiteLabelFor(facts),
                           ") for this session. Do not try it again."});
    case Refusal::kPasswordField:
      return "refused: this is a password field. Hand the sign-in to the "
             "user with hand_over.";
    case Refusal::kPaymentCardField:
      return "refused: this is a payment-card field. Hand this step to the "
             "user with hand_over.";
    case Refusal::kChallenge:
      return "refused: this is a CAPTCHA or security challenge, which is for "
             "the user. Hand this step to the user with hand_over.";
  }
}

Decision CheckCall(const CallFacts& facts) {
  auto refuse = [&facts](int step, Refusal refusal,
                         std::optional<BlockedCategory> category =
                             std::nullopt) {
    Decision decision;
    decision.outcome = Decision::Outcome::kRefuse;
    decision.refusal = refusal;
    decision.message = RefusalMessage(refusal, facts, category);
    decision.step = step;
    return decision;
  };

  // Step 1: a session, and the agent has control.
  if (!facts.session_active) {
    return refuse(1, Refusal::kStopped);
  }
  if (facts.user_has_control) {
    return refuse(1, Refusal::kUserHasControl);
  }

  // Step 2: the tab is one of the agent's.
  if (facts.tab_in_group.has_value() && !*facts.tab_in_group) {
    return refuse(2, Refusal::kTabNotShared);
  }

  if (facts.url) {
    // Step 3: the address.
    switch (KindOfAddress(*facts.url)) {
      case AddressKind::kBrowserPage:
        return refuse(3, Refusal::kBrowserPage);
      case AddressKind::kBlank:
        if (facts.is_error_page) {
          return refuse(3, Refusal::kBrowserPage);
        }
        break;
      case AddressKind::kWeb:
        if (facts.is_error_page) {
          return refuse(3, Refusal::kBrowserPage);
        }
        if (const std::optional<BlockedCategory> category =
                BlockedSiteList::BuiltIn().Find(facts.url->host())) {
          return refuse(3, Refusal::kBlockedSite, category);
        }
        // Step 4: the site's permission.
        switch (facts.site_permission) {
          case SitePermission::kDenied:
            return refuse(4, Refusal::kSiteDenied);
          case SitePermission::kNotAsked: {
            Decision ask;
            ask.outcome = Decision::Outcome::kAskSite;
            ask.step = 4;
            return ask;
          }
          case SitePermission::kAllowed:
            break;
        }
        break;
    }
  }

  // Step 5: the target of an input action.
  if (facts.target) {
    if (IsChallengeFrameUrl(facts.target->frame_url)) {
      return refuse(5, Refusal::kChallenge);
    }
    if (facts.target->is_password) {
      return refuse(5, Refusal::kPasswordField);
    }
    if (facts.target->is_payment_card) {
      return refuse(5, Refusal::kPaymentCardField);
    }
  }
  return Decision();
}

bool AgentDevToolsMayAttachTo(const GURL& url, bool is_webui) {
  if (is_webui) {
    return false;
  }
  // An empty address is a frame that has not committed a document yet.
  return url.is_empty() || KindOfAddress(url) != AddressKind::kBrowserPage;
}

}  // namespace vietbrowser::ai_agent
