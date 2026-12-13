// Unit tests of the Vietnamese lookalike list (add-scam-and-login-protection,
// task 3.2, design D3): the generated top domains (patch 0026) and the
// plain-ASCII check (patch 0027), through Chromium's own matcher.
//
// LookalikeMeasure also measures what the scorecard records: lookalikes
// generated from every protected site, and the genuine sites. With
// VIETBROWSER_LOOKALIKE_MEASURE_OUT set, it writes the result there as JSON
// for fork/scripts/scorecard_measures.py.

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "components/lookalikes/core/lookalike_url_util.h"
#include "components/url_formatter/url_formatter.h"
#include "components/version_info/channel.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "vietbrowser/components/lookalikes/protected_domains.h"

namespace vietbrowser::lookalikes {
namespace {

using ::lookalikes::DomainInfo;
using ::lookalikes::LookalikeActionType;
using ::lookalikes::LookalikeUrlMatchType;

struct Match {
  std::string domain;
  LookalikeUrlMatchType type;
  LookalikeActionType action;
};

// What Chromium's matcher finds for `hostname` in a new profile: no engaged
// sites, and no Safety Tips configuration (VietBrowser downloads none), on
// the stable channel.
std::optional<Match> MatchFor(const std::string& hostname) {
  const DomainInfo navigated = ::lookalikes::GetDomainInfo(hostname);
  std::string matched_domain;
  LookalikeUrlMatchType type = LookalikeUrlMatchType::kNone;
  if (!::lookalikes::GetMatchingDomain(
          navigated, /*engaged_sites=*/{},
          base::BindRepeating([](const std::string&) { return false; }),
          /*config_proto=*/nullptr, &matched_domain, &type)) {
    return std::nullopt;
  }
  return Match{matched_domain, type,
               ::lookalikes::GetActionForMatchType(
                   nullptr, version_info::Channel::STABLE,
                   navigated.domain_and_registry, type)};
}

// The lookalike service warns about nothing on a top domain or its
// subdomains (LookalikeUrlService::CheckUrlForLookalikes).
bool IsGenuine(const std::string& hostname) {
  return url_formatter::IsTopDomain(GURL("https://" + hostname + "/"));
}

// covers: phishing-protection/lookalikes-of-vietnamese-sites-warned-about#list-coverage
// Each protected site is in the generated top domains, in the top bucket,
// under every skeleton of its name.
TEST(ProtectedDomainsTest, EverySiteIsInTheTopBucket) {
  ASSERT_GE(ProtectedVietnameseDomains().size(), 1u);
  for (std::string_view domain : ProtectedVietnameseDomains()) {
    SCOPED_TRACE(domain);
    EXPECT_TRUE(IsProtectedVietnameseDomain(domain));
    EXPECT_TRUE(url_formatter::IsDomainAndRegistryATopDomain(std::string(domain)));
    const url_formatter::Skeletons skeletons =
        url_formatter::GetSkeletons(base::UTF8ToUTF16(domain));
    ASSERT_FALSE(skeletons.empty());
    for (const std::string& skeleton : skeletons) {
      const url_formatter::TopDomainEntry entry =
          url_formatter::LookupSkeletonInTopDomains(skeleton);
      EXPECT_EQ(entry.domain, domain) << skeleton;
      EXPECT_TRUE(entry.is_top_bucket) << skeleton;
    }
  }
  EXPECT_FALSE(IsProtectedVietnameseDomain("example.com"));
  EXPECT_FALSE(IsProtectedVietnameseDomain("vietcornbank.com.vn"));
}

// covers: phishing-protection/lookalikes-of-vietnamese-sites-warned-about#imitation-of-a-banks-address
// The spec's example, through Chromium's matcher: a full-page warning that
// names the real site, from data inside the browser only.
TEST(ProtectedDomainsTest, ImitationOfABanksAddress) {
  const std::optional<Match> match = MatchFor("vietcornbank.com.vn");
  ASSERT_TRUE(match);
  EXPECT_EQ(match->domain, "vietcombank.com.vn");
  EXPECT_EQ(match->type, LookalikeUrlMatchType::kSkeletonMatchTop500);
  EXPECT_EQ(match->action, LookalikeActionType::kShowInterstitial);
  EXPECT_EQ(::lookalikes::GetSuggestedURL(match->type,
                                          GURL("https://vietcornbank.com.vn/"),
                                          match->domain),
            GURL("https://vietcombank.com.vn/"));
  // A subdomain of the imitation is matched by its eTLD+1.
  ASSERT_TRUE(MatchFor("www.vietcornbank.com.vn"));
  EXPECT_EQ(MatchFor("www.vietcornbank.com.vn")->domain, "vietcombank.com.vn");
}

// covers: phishing-protection/lookalikes-of-vietnamese-sites-warned-about#genuine-site
TEST(ProtectedDomainsTest, GenuineSite) {
  for (std::string_view domain : ProtectedVietnameseDomains()) {
    EXPECT_TRUE(IsGenuine(std::string(domain))) << domain;
    EXPECT_TRUE(IsGenuine("www." + std::string(domain))) << domain;
  }
}

// Patch 0027 changes nothing for other top domains: an ASCII name with the
// skeleton of a global top-bucket site is not given the full-page warning.
TEST(ProtectedDomainsTest, OtherTopDomainsUnchanged) {
  ASSERT_TRUE(url_formatter::IsDomainAndRegistryATopDomain("microsoft.com"));
  ASSERT_FALSE(IsProtectedVietnameseDomain("microsoft.com"));
  const std::optional<Match> match = MatchFor("rnicrosoft.com");
  if (match) {
    EXPECT_NE(match->type, LookalikeUrlMatchType::kSkeletonMatchTop500);
    EXPECT_NE(match->action, LookalikeActionType::kShowInterstitial);
  }
}

// Plain-ASCII lookalikes of `domain`: each single substitution of one of
// these confusable spellings in the name (not the registry), kept only if it
// has a skeleton in common with `domain`, so that it is a real imitation.
std::vector<std::string> GeneratedLookalikes(const std::string& domain) {
  static constexpr std::pair<std::string_view, std::string_view>
      kConfusables[] = {{"m", "rn"}, {"rn", "m"}, {"w", "vv"}, {"d", "cl"},
                        {"o", "0"},  {"l", "1"},  {"1", "l"},  {"0", "o"}};
  const std::string name =
      ::lookalikes::GetDomainInfo(domain).domain_without_registry;
  const std::string registry = domain.substr(name.size());
  const url_formatter::Skeletons original =
      url_formatter::GetSkeletons(base::UTF8ToUTF16(domain));
  std::vector<std::string> lookalikes;
  for (const auto& [from, to] : kConfusables) {
    for (size_t pos = name.find(from); pos != std::string::npos;
         pos = name.find(from, pos + 1)) {
      std::string candidate = name;
      candidate.replace(pos, from.size(), to);
      candidate += registry;
      if (candidate == domain || std::ranges::contains(lookalikes, candidate)) {
        continue;
      }
      const url_formatter::Skeletons skeletons =
          url_formatter::GetSkeletons(base::UTF8ToUTF16(candidate));
      for (const std::string& skeleton : skeletons) {
        if (original.contains(skeleton)) {
          lookalikes.push_back(candidate);
          break;
        }
      }
    }
  }
  return lookalikes;
}

// One-letter typos of `domain`'s name that are not confusable spellings:
// a digit for a letter it looks like, and two neighbouring letters swapped.
// Chromium handles these as edit-distance or character-swap matches, which
// patch 0027 leaves as they are; the measure reports what they get.
std::vector<std::string> Typos(const std::string& domain) {
  static constexpr std::pair<char, char> kDigits[] = {
      {'o', '0'}, {'l', '1'}, {'i', '1'}, {'e', '3'}, {'a', '4'}};
  const std::string name =
      ::lookalikes::GetDomainInfo(domain).domain_without_registry;
  const std::string registry = domain.substr(name.size());
  std::vector<std::string> typos;
  auto add = [&](const std::string& candidate) {
    if (candidate != name &&
        !std::ranges::contains(typos, candidate + registry)) {
      typos.push_back(candidate + registry);
    }
  };
  for (size_t i = 0; i < name.size(); ++i) {
    for (const auto& [letter, digit] : kDigits) {
      if (name[i] == letter) {
        std::string candidate = name;
        candidate[i] = digit;
        add(candidate);
      }
    }
    if (i + 1 < name.size() && name[i] != name[i + 1] && name[i] != '-' &&
        name[i + 1] != '-') {
      std::string candidate = name;
      std::swap(candidate[i], candidate[i + 1]);
      add(candidate);
    }
  }
  return typos;
}

// The scorecard's lookalike measure (design D7): every generated lookalike
// of a protected site gets the full-page warning naming that site, and no
// protected site is warned about itself.
TEST(ProtectedDomainsTest, LookalikeMeasure) {
  int generated = 0;
  int warned = 0;
  int sites_without_lookalikes = 0;
  base::ListValue missed;
  for (std::string_view domain_view : ProtectedVietnameseDomains()) {
    const std::string domain(domain_view);
    const std::vector<std::string> lookalikes = GeneratedLookalikes(domain);
    if (lookalikes.empty()) {
      ++sites_without_lookalikes;
    }
    for (const std::string& lookalike : lookalikes) {
      ++generated;
      const std::optional<Match> match = MatchFor(lookalike);
      if (match && match->domain == domain &&
          match->action == LookalikeActionType::kShowInterstitial &&
          !IsGenuine(lookalike)) {
        ++warned;
      } else {
        missed.Append(lookalike);
      }
    }
  }
  int genuine_warned = 0;
  for (std::string_view domain : ProtectedVietnameseDomains()) {
    if (!IsGenuine(std::string(domain))) {
      ++genuine_warned;
    }
  }
  EXPECT_GT(generated, 0);
  EXPECT_EQ(warned, generated) << missed.DebugString();
  EXPECT_EQ(genuine_warned, 0);

  // Reported, not asserted: what one-letter typos get.
  int typos = 0, typo_interstitials = 0, typo_safety_tips = 0,
      typo_metrics_only = 0, typo_no_match = 0;
  base::ListValue typos_warned;
  for (std::string_view domain : ProtectedVietnameseDomains()) {
    for (const std::string& typo : Typos(std::string(domain))) {
      ++typos;
      const std::optional<Match> match = MatchFor(typo);
      if (!match) {
        ++typo_no_match;
      } else if (match->action == LookalikeActionType::kShowInterstitial) {
        ++typo_interstitials;
        typos_warned.Append(typo);
      } else if (match->action == LookalikeActionType::kShowSafetyTip) {
        ++typo_safety_tips;
      } else {
        ++typo_metrics_only;
      }
    }
  }

  std::unique_ptr<base::Environment> environment = base::Environment::Create();
  const std::optional<std::string> out =
      environment->GetVar("VIETBROWSER_LOOKALIKE_MEASURE_OUT");
  if (out && !out->empty()) {
    base::DictValue result;
    result.Set("protected_sites",
               static_cast<int>(ProtectedVietnameseDomains().size()));
    result.Set("sites_without_generated_lookalikes", sites_without_lookalikes);
    result.Set("generated", generated);
    result.Set("warned", warned);
    result.Set("missed", std::move(missed));
    result.Set("genuine",
               static_cast<int>(ProtectedVietnameseDomains().size()));
    result.Set("genuine_warned", genuine_warned);
    base::DictValue typo_result;
    typo_result.Set("generated", typos);
    typo_result.Set("full_page_warning", typo_interstitials);
    typo_result.Set("full_page_warning_names", std::move(typos_warned));
    typo_result.Set("safety_tip", typo_safety_tips);
    typo_result.Set("metrics_only", typo_metrics_only);
    typo_result.Set("no_match", typo_no_match);
    typo_result.Set("method",
                    "one digit for a look-alike letter (o/0, l/1, i/1, e/3, "
                    "a/4), or two neighbouring letters swapped, in each "
                    "protected site's name; reported, not counted in the "
                    "measure");
    result.Set("typos", std::move(typo_result));
    result.Set("method",
               "vietbrowser_unittests ProtectedDomainsTest.LookalikeMeasure: "
               "single confusable substitutions (m/rn, w/vv, d/cl, o/0, l/1) "
               "in each protected site's name, kept when they share a "
               "skeleton with the site, checked with Chromium's lookalike "
               "matcher; a warning is a full-page warning naming the site");
    std::string json;
    ASSERT_TRUE(base::JSONWriter::WriteWithOptions(
        result, base::JSONWriter::OPTIONS_PRETTY_PRINT, &json));
    ASSERT_TRUE(base::WriteFile(base::FilePath::FromUTF8Unsafe(*out), json));
  }
}

}  // namespace
}  // namespace vietbrowser::lookalikes
