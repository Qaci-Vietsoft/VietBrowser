// Tests of the rules the browser enforces on agent calls (add-ai-agent,
// design D7, task 4.1).

#include "vietbrowser/browser/ai_agent/agent_policy.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace vietbrowser::ai_agent {
namespace {

CallFacts AllowedWebCall() {
  CallFacts facts;
  facts.tab_in_group = true;
  facts.tab_number = 1;
  facts.url = GURL("https://vnexpress.net/");
  facts.site_permission = SitePermission::kAllowed;
  return facts;
}

TEST(AgentPolicyTest, AllowsACallThatPassesEveryStep) {
  const Decision decision = CheckCall(AllowedWebCall());
  EXPECT_EQ(decision.outcome, Decision::Outcome::kAllow);
  EXPECT_EQ(decision.step, 0);
}

// Step 1 comes before every other: a call after Stop is refused with
// "stopped by the user", even on a blocked site in a tab out of the group.
TEST(AgentPolicyTest, Step1NoSession) {
  CallFacts facts = AllowedWebCall();
  facts.session_active = false;
  facts.tab_in_group = false;
  facts.url = GURL("https://www.vietcombank.com.vn/");
  const Decision decision = CheckCall(facts);
  EXPECT_EQ(decision.outcome, Decision::Outcome::kRefuse);
  EXPECT_EQ(decision.refusal, Refusal::kStopped);
  EXPECT_EQ(decision.step, 1);
  EXPECT_NE(decision.message.find("stopped by the user"), std::string::npos);
}

// covers: ai-agent/handing-control-to-the-user#action-during-hand-over
TEST(AgentPolicyTest, Step1UserHasControl) {
  CallFacts facts = AllowedWebCall();
  facts.user_has_control = true;
  facts.tab_in_group = false;
  const Decision decision = CheckCall(facts);
  EXPECT_EQ(decision.refusal, Refusal::kUserHasControl);
  EXPECT_EQ(decision.step, 1);
  EXPECT_NE(decision.message.find("the user has control"), std::string::npos);
}

// covers: ai-agent/agent-tabs-only#tab-moved-out
TEST(AgentPolicyTest, Step2TabNotInTheGroup) {
  CallFacts facts = AllowedWebCall();
  facts.tab_in_group = false;
  facts.tab_number = 3;
  facts.url = GURL("chrome://settings");
  const Decision decision = CheckCall(facts);
  EXPECT_EQ(decision.refusal, Refusal::kTabNotShared);
  EXPECT_EQ(decision.step, 2);
  EXPECT_NE(decision.message.find("tab 3 is no longer shared"),
            std::string::npos);
}

TEST(AgentPolicyTest, Step2DoesNotApplyToCallsWithoutATab) {
  CallFacts facts;
  facts.tab_in_group = std::nullopt;
  EXPECT_EQ(CheckCall(facts).outcome, Decision::Outcome::kAllow);
}

// covers: ai-agent/not-offered-where-pages-may-be-private#browser-page
TEST(AgentPolicyTest, Step3BrowserPagesAndLocalFiles) {
  for (const char* url :
       {"chrome://settings", "chrome-untrusted://print/", "devtools://devtools",
        "file:///", "file:///etc/passwd", "javascript:alert(1)",
        "data:text/html,hi", "view-source:https://vnexpress.net/",
        "chrome-extension://abc/page.html", "about:version"}) {
    CallFacts facts = AllowedWebCall();
    facts.url = GURL(url);
    const Decision decision = CheckCall(facts);
    EXPECT_EQ(decision.refusal, Refusal::kBrowserPage) << url;
    EXPECT_EQ(decision.step, 3) << url;
  }
}

TEST(AgentPolicyTest, Step3ErrorPages) {
  CallFacts facts = AllowedWebCall();
  facts.is_error_page = true;
  EXPECT_EQ(CheckCall(facts).refusal, Refusal::kBrowserPage);
}

TEST(AgentPolicyTest, Step3EmptyPageNeedsNoPermission) {
  CallFacts facts = AllowedWebCall();
  facts.url = GURL("about:blank");
  facts.site_permission = SitePermission::kNotAsked;
  EXPECT_EQ(CheckCall(facts).outcome, Decision::Outcome::kAllow);
}

// covers: ai-agent/blocked-sites#opening-a-bank
TEST(AgentPolicyTest, Step3BlockedSitesBeforeThePermission) {
  CallFacts facts = AllowedWebCall();
  facts.url = GURL("https://www.vietcombank.com.vn/");
  // Even a site the user allowed: the user cannot allow a blocked site.
  facts.site_permission = SitePermission::kAllowed;
  const Decision decision = CheckCall(facts);
  EXPECT_EQ(decision.refusal, Refusal::kBlockedSite);
  EXPECT_EQ(decision.step, 3);
  EXPECT_NE(decision.message.find("blocked for the agent"), std::string::npos);
  EXPECT_NE(decision.message.find("bank"), std::string::npos);
}

TEST(AgentPolicyTest, Step4AsksForASiteNotAskedYet) {
  CallFacts facts = AllowedWebCall();
  facts.site_permission = SitePermission::kNotAsked;
  const Decision decision = CheckCall(facts);
  EXPECT_EQ(decision.outcome, Decision::Outcome::kAskSite);
  EXPECT_EQ(decision.step, 4);
}

// covers: ai-agent/permission-per-site#denied
TEST(AgentPolicyTest, Step4RefusesADeniedSite) {
  CallFacts facts = AllowedWebCall();
  facts.site_permission = SitePermission::kDenied;
  const Decision decision = CheckCall(facts);
  EXPECT_EQ(decision.refusal, Refusal::kSiteDenied);
  EXPECT_EQ(decision.step, 4);
  EXPECT_NE(decision.message.find("the user did not allow this site"),
            std::string::npos);
}

// Step 4 comes before step 5: a target is only looked at on an allowed
// site.
TEST(AgentPolicyTest, Step4BeforeStep5) {
  CallFacts facts = AllowedWebCall();
  facts.site_permission = SitePermission::kNotAsked;
  facts.target = InputTarget{.is_password = true};
  EXPECT_EQ(CheckCall(facts).outcome, Decision::Outcome::kAskSite);
}

// covers: ai-agent/private-fields#password-field
TEST(AgentPolicyTest, Step5PasswordField) {
  CallFacts facts = AllowedWebCall();
  facts.target = InputTarget{.is_password = true,
                             .frame_url = GURL("https://vnexpress.net/")};
  const Decision decision = CheckCall(facts);
  EXPECT_EQ(decision.refusal, Refusal::kPasswordField);
  EXPECT_EQ(decision.step, 5);
  EXPECT_NE(decision.message.find("hand_over"), std::string::npos);
}

TEST(AgentPolicyTest, Step5PaymentCardField) {
  CallFacts facts = AllowedWebCall();
  facts.target = InputTarget{.is_payment_card = true};
  EXPECT_EQ(CheckCall(facts).refusal, Refusal::kPaymentCardField);
}

// covers: ai-agent/challenges-are-for-the-user#captcha
TEST(AgentPolicyTest, Step5ChallengeFrames) {
  for (const char* url :
       {"https://www.google.com/recaptcha/api2/anchor?k=x",
        "https://www.recaptcha.net/recaptcha/api2/anchor",
        "https://newassets.hcaptcha.com/captcha/v1/abc",
        "https://challenges.cloudflare.com/cdn-cgi/challenge-platform/x"}) {
    CallFacts facts = AllowedWebCall();
    facts.target = InputTarget{.frame_url = GURL(url)};
    const Decision decision = CheckCall(facts);
    EXPECT_EQ(decision.refusal, Refusal::kChallenge) << url;
    EXPECT_EQ(decision.step, 5) << url;
  }
  CallFacts facts = AllowedWebCall();
  facts.target =
      InputTarget{.frame_url = GURL("https://www.google.com/search?q=x")};
  EXPECT_EQ(CheckCall(facts).outcome, Decision::Outcome::kAllow);
}

// Step 6.
// covers: ai-agent/private-fields#reading-a-filled-form
TEST(AgentPolicyTest, Step6ReadResultsDropPrivateValues) {
  EXPECT_TRUE(MayReadFieldValue(false, ""));
  EXPECT_TRUE(MayReadFieldValue(false, "email"));
  EXPECT_FALSE(MayReadFieldValue(true, ""));
  EXPECT_FALSE(MayReadFieldValue(false, "cc-number"));
  EXPECT_FALSE(MayReadFieldValue(false, "billing CC-EXP"));
  EXPECT_FALSE(MayReadFieldValue(false, "section-a shipping cc-csc"));
  EXPECT_TRUE(MayReadFieldValue(false, "acc-number"));
}

TEST(AgentPolicyTest, RegistrableDomainMatching) {
  const BlockedSiteList& list = BlockedSiteList::BuiltIn();
  EXPECT_EQ(list.Find("www.vietcombank.com.vn"), BlockedCategory::kBank);
  EXPECT_EQ(list.Find("vietcombank.com.vn"), BlockedCategory::kBank);
  EXPECT_EQ(list.Find("VCBDIGIBANK.VIETCOMBANK.COM.VN"),
            BlockedCategory::kBank);
  EXPECT_EQ(list.Find("vietcombank.com.vn.example.com"), std::nullopt);
  EXPECT_EQ(list.Find("notvietcombank.com.vn"), std::nullopt);
  EXPECT_EQ(list.Find("momo.vn"), BlockedCategory::kEWallet);
  EXPECT_EQ(list.Find("www.paypal.com"), BlockedCategory::kPayment);
  EXPECT_EQ(list.Find("www.binance.com"), BlockedCategory::kCrypto);
  EXPECT_EQ(list.Find("vnexpress.net"), std::nullopt);
  EXPECT_EQ(list.Find("com.vn"), std::nullopt);
}

TEST(AgentPolicyTest, BuiltInListCoversTheDesignsExamples) {
  const BlockedSiteList& list = BlockedSiteList::BuiltIn();
  for (const char* domain :
       {"vietcombank.com.vn", "vietinbank.vn", "bidv.com.vn",
        "agribank.com.vn", "techcombank.com.vn", "mbbank.com.vn", "acb.com.vn",
        "vpbank.com.vn", "tpb.vn", "sacombank.com.vn", "momo.vn", "vnpay.vn",
        "zalopay.vn", "shopeepay.vn", "viettelmoney.vn", "paypal.com",
        "stripe.com", "wise.com", "binance.com", "coinbase.com"}) {
    EXPECT_TRUE(list.Find(domain).has_value()) << domain;
  }
}

// The list comes from the build only: the parser is the only way to make
// another, and the browser uses BuiltIn(), parsed from the embedded text.
TEST(AgentPolicyTest, ListIsTheBuiltInText) {
  const std::optional<BlockedSiteList> parsed =
      BlockedSiteList::Parse(kBuiltInBlockedSitesJson);
  ASSERT_TRUE(parsed);
  EXPECT_EQ(parsed->size(), BlockedSiteList::BuiltIn().size());
  EXPECT_FALSE(BlockedSiteList::Parse("{}"));
  EXPECT_FALSE(BlockedSiteList::Parse(
      R"({"categories": [{"id": "casino", "domains": ["x.vn"]}]})"));
  EXPECT_FALSE(BlockedSiteList::Parse(
      R"({"categories": [{"id": "bank", "domains": ["UPPER.vn"]}]})"));
}

TEST(AgentPolicyTest, Sites) {
  EXPECT_EQ(SiteOf(GURL("https://www.vnexpress.net/a/b?c")),
            (Site{"https", "vnexpress.net"}));
  EXPECT_EQ(SiteOf(GURL("http://tuoitre.vn:8080/")),
            (Site{"http", "tuoitre.vn"}));
  EXPECT_EQ(SiteOf(GURL("https://abc.github.io/")),
            (Site{"https", "abc.github.io"}));
  EXPECT_EQ(SiteOf(GURL("http://127.0.0.1:4000/")),
            (Site{"http", "127.0.0.1"}));
  EXPECT_EQ(SiteOf(GURL("chrome://settings")), std::nullopt);
  EXPECT_EQ(SiteOf(GURL("about:blank")), std::nullopt);
  EXPECT_EQ((Site{"https", "vnexpress.net"}).key(), "https://vnexpress.net");
}

TEST(AgentPolicyTest, DevToolsClientRules) {
  EXPECT_TRUE(AgentDevToolsMayAttachTo(GURL("https://vnexpress.net/"), false));
  EXPECT_TRUE(AgentDevToolsMayAttachTo(GURL("about:blank"), false));
  EXPECT_TRUE(AgentDevToolsMayAttachTo(GURL(), false));
  EXPECT_FALSE(AgentDevToolsMayAttachTo(GURL("chrome://settings"), true));
  EXPECT_FALSE(AgentDevToolsMayAttachTo(GURL("chrome://settings"), false));
  EXPECT_FALSE(AgentDevToolsMayAttachTo(GURL("file:///tmp/"), false));
  EXPECT_FALSE(AgentDevToolsMayAttachTo(GURL("https://vnexpress.net/"), true));
  EXPECT_FALSE(kAgentDevToolsMayReadLocalFiles);
  EXPECT_FALSE(kAgentDevToolsMayWriteLocalFiles);
  EXPECT_FALSE(kAgentDevToolsAllowsUnsafeOperations);
}

}  // namespace
}  // namespace vietbrowser::ai_agent
