// The rules the browser enforces on every agent call (add-ai-agent, design
// D7), whatever the model asks. No user interface: the session gathers the
// facts of a call (CallFacts) and acts on the decision.
//
// Every tool call passes these steps, in this order. The first refusal ends
// the call:
//   1. a session is active, and the user does not have control (hand-over);
//   2. the tab is in the agent's group;
//   3. the address: browser pages, local files, error and warning pages, and
//      blocked sites are refused;
//   4. the site's permission: allowed, denied (refused) or not asked yet (the
//      user is asked, and the call waits);
//   5. for click, type, key, scroll and set_value, the target: a password
//      field, a payment-card field, or a frame of a known challenge provider
//      is refused;
//   6. read results never contain the values of password and payment-card
//      fields (MayReadFieldValue()).

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_POLICY_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_POLICY_H_

#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "url/gurl.h"

namespace vietbrowser::ai_agent {

// The text of blocked_sites.json, built into the browser by embed_json.py.
extern const char kBuiltInBlockedSitesJson[];

enum class BlockedCategory { kBank, kEWallet, kPayment, kCrypto };

// How the agent is told about a category, in English: "bank",
// "e-wallet", "payment service", "crypto exchange".
std::string_view BlockedCategoryName(BlockedCategory category);

// The sites the agent may never open, read or act on. The only list is the
// one built into the browser: nothing downloads, loads or changes it.
class BlockedSiteList {
 public:
  BlockedSiteList();
  BlockedSiteList(const BlockedSiteList&);
  BlockedSiteList& operator=(const BlockedSiteList&);
  ~BlockedSiteList();

  // The built-in list, parsed once.
  static const BlockedSiteList& BuiltIn();

  // Parses a list in the format of blocked_sites.json. Exposed for tests.
  static std::optional<BlockedSiteList> Parse(std::string_view json);

  // The category of `host` when it is a listed domain or a subdomain of one.
  // "www.vietcombank.com.vn" matches "vietcombank.com.vn";
  // "vietcombank.com.vn.example.com" does not.
  std::optional<BlockedCategory> Find(std::string_view host) const;

  size_t size() const { return domains_.size(); }

 private:
  std::map<std::string, BlockedCategory, std::less<>> domains_;
};

// What an address is, for the agent.
enum class AddressKind {
  // http and https: a site's page.
  kWeb,
  // about:blank: an empty page, with nothing to read.
  kBlank,
  // Anything else: chrome:, chrome-untrusted:, devtools:, file:, data:,
  // javascript:, view-source:, blob: and the rest. Never for the agent.
  kBrowserPage,
};
AddressKind KindOfAddress(const GURL& url);

// A site: the scheme and the registrable domain of a web address, or its
// host when it has none (an IP address, localhost).
struct Site {
  std::string scheme;
  std::string domain;

  // "https://vnexpress.net", the key of the session's allowed sites.
  std::string key() const;
  bool operator==(const Site&) const = default;
};
std::optional<Site> SiteOf(const GURL& url);

// Whether `url`, the address of a frame, is one of a known challenge
// provider: reCAPTCHA (www.google.com/recaptcha, www.recaptcha.net),
// hCaptcha (*.hcaptcha.com) or Cloudflare Turnstile
// (challenges.cloudflare.com).
bool IsChallengeFrameUrl(const GURL& url);

// Whether an autocomplete attribute marks a payment-card field: one of its
// tokens starts with "cc-" ("cc-number", "billing cc-exp").
bool IsPaymentCardAutocomplete(std::string_view autocomplete);

// Step 6: whether a read result may show a field's value.
bool MayReadFieldValue(bool is_password, std::string_view autocomplete);

// The target of an input action, found by hit-test or by focus (step 5).
struct InputTarget {
  bool is_password = false;
  bool is_payment_card = false;
  // The address of the frame that holds the target.
  GURL frame_url;
};

enum class SitePermission { kNotAsked, kAllowed, kDenied };

// The facts of one call, gathered by the session.
struct CallFacts {
  CallFacts();
  CallFacts(const CallFacts&);
  CallFacts& operator=(const CallFacts&);
  ~CallFacts();

  // Step 1.
  bool session_active = true;
  bool user_has_control = false;
  // Step 2, for tools that take a tab: whether the tab is in the group.
  std::optional<bool> tab_in_group;
  int tab_number = 0;
  // Step 3: the address the call reads or acts on (the tab's, or the
  // destination of navigate and tab_open). None for calls on no page.
  std::optional<GURL> url;
  bool is_error_page = false;
  // Step 4, for a web address.
  SitePermission site_permission = SitePermission::kNotAsked;
  // Step 5, for input tools.
  std::optional<InputTarget> target;
};

enum class Refusal {
  kStopped,
  kUserHasControl,
  kTabNotShared,
  kBrowserPage,
  kBlockedSite,
  kSiteDenied,
  kPasswordField,
  kPaymentCardField,
  kChallenge,
};

struct Decision {
  enum class Outcome { kAllow, kAskSite, kRefuse };
  Outcome outcome = Outcome::kAllow;
  // For kRefuse.
  std::optional<Refusal> refusal;
  // For kRefuse: the sentence the agent is told, in English.
  std::string message;
  // The step of D7 that decided: 1 to 5, or 0 when every step allowed.
  int step = 0;
};

// Runs steps 1 to 5 on `facts`.
Decision CheckCall(const CallFacts& facts);

// The sentence for a refusal, as CheckCall() gives it.
std::string RefusalMessage(Refusal refusal,
                           const CallFacts& facts,
                           std::optional<BlockedCategory> category);

// The rules of the browser's internal DevTools client (design D6): it never
// attaches to browser pages or WebUI, never reads or writes local files, and
// allows no unsafe operation.
bool AgentDevToolsMayAttachTo(const GURL& url, bool is_webui);
inline constexpr bool kAgentDevToolsMayReadLocalFiles = false;
inline constexpr bool kAgentDevToolsMayWriteLocalFiles = false;
inline constexpr bool kAgentDevToolsAllowsUnsafeOperations = false;

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_POLICY_H_
