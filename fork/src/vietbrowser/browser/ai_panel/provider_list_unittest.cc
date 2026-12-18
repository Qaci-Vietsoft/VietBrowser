// Unit tests for the provider list (add-ai-side-panel, task 2.1, design D4).

#include "vietbrowser/browser/ai_panel/provider_list.h"

#include <string>
#include <utility>
#include <vector>

#include "base/strings/string_util.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace vietbrowser::ai_panel {
namespace {

constexpr char kValidProvider[] = R"json({
  "id": "claude",
  "name": "Claude",
  "company": "Anthropic",
  "line_vi": "Trợ lý AI của Anthropic",
  "line_en": "Anthropic's AI assistant",
  "home": "https://claude.ai/new",
  "hosts": ["claude.ai", "*.claude.ai"],
  "sign_in_hosts": ["accounts.google.com"],
  "prompt_url": "https://claude.ai/new?q={prompt}",
  "max_prompt_url_bytes": 8000
})json";

std::string ListOf(const std::string& provider) {
  return R"({"providers": [)" + provider + "]}";
}

std::string Replace(std::string text,
                    const std::string& from,
                    const std::string& to) {
  base::ReplaceFirstSubstringAfterOffset(&text, 0, from, to);
  return text;
}

// The built-in list parses, and lists the four providers of the proposal in
// its order (spec: "Choosing a provider", "First opening").
// covers: ai-side-panel/providers-come-with-the-build#no-list-from-the-network
TEST(ProviderListTest, BuiltInListParses) {
  std::string error;
  std::optional<std::vector<Provider>> providers =
      ParseProviderList(kBuiltInProvidersJson, &error);
  ASSERT_TRUE(providers) << error;
  std::vector<std::string> names;
  for (const Provider& provider : *providers) {
    names.push_back(provider.name);
    EXPECT_TRUE(provider.home.SchemeIs("https")) << provider.id;
    EXPECT_GE(provider.max_prompt_url_bytes, 256u) << provider.id;
  }
  EXPECT_EQ(names, (std::vector<std::string>{"Claude", "ChatGPT", "Gemini",
                                             "Perplexity"}));
  // Gemini has no prompt address: its quick actions use the clipboard.
  EXPECT_FALSE(FindProvider("gemini")->has_prompt_url());
  EXPECT_TRUE(FindProvider("claude")->has_prompt_url());
  EXPECT_EQ(nullptr, FindProvider("vietbrowser"));
}

TEST(ProviderListTest, ParsesAValidProvider) {
  std::string error;
  auto providers = ParseProviderList(ListOf(kValidProvider), &error);
  ASSERT_TRUE(providers) << error;
  ASSERT_EQ(1u, providers->size());
  const Provider& claude = (*providers)[0];
  EXPECT_EQ("claude", claude.id);
  EXPECT_EQ("Anthropic", claude.company);
  EXPECT_EQ(GURL("https://claude.ai/new"), claude.home);
  EXPECT_EQ(8000u, claude.max_prompt_url_bytes);
  EXPECT_EQ("Trợ lý AI của Anthropic", claude.LineFor("vi"));
  EXPECT_EQ("Anthropic's AI assistant", claude.LineFor("en-US"));
}

TEST(ProviderListTest, RefusesBrokenLists) {
  const std::vector<std::string> broken = {
      "not json",
      R"({"no_providers": []})",
      ListOf(Replace(kValidProvider, R"("id": "claude",)", "")),
      ListOf(Replace(kValidProvider, R"("company": "Anthropic",)", "")),
      // The home must be https, on one of the provider's own hosts.
      ListOf(Replace(kValidProvider, "https://claude.ai/new\",",
                     "http://claude.ai/new\",")),
      ListOf(Replace(kValidProvider, "https://claude.ai/new\",",
                     "https://example.com/\",")),
      // Hosts are plain names.
      ListOf(Replace(kValidProvider, R"(["claude.ai", "*.claude.ai"])",
                     R"(["https://claude.ai"])")),
      ListOf(Replace(kValidProvider, R"(["accounts.google.com"])",
                     R"(["Accounts.Google.com"])")),
      // The prompt address holds {prompt} once, on the provider's hosts.
      ListOf(Replace(kValidProvider, "new?q={prompt}", "new")),
      ListOf(Replace(kValidProvider, "new?q={prompt}",
                     "new?q={prompt}&r={prompt}")),
      ListOf(Replace(kValidProvider,
                     "https://claude.ai/new?q=", "https://evil.test/?q=")),
      ListOf(Replace(kValidProvider, "8000", "100")),
      // Ids are unique.
      ListOf(std::string(kValidProvider) + "," + kValidProvider),
  };
  for (const std::string& json : broken) {
    std::string error;
    EXPECT_FALSE(ParseProviderList(json, &error)) << json;
    EXPECT_FALSE(error.empty()) << json;
  }
}

TEST(ProviderListTest, AProviderWithoutPromptAddress) {
  std::string error;
  auto providers = ParseProviderList(
      ListOf(Replace(kValidProvider, "https://claude.ai/new?q={prompt}", "")),
      &error);
  ASSERT_TRUE(providers) << error;
  EXPECT_FALSE((*providers)[0].has_prompt_url());
}

TEST(ProviderListTest, HostsMatchExactlyOrUnderAWildcard) {
  std::string error;
  const Provider claude =
      std::move((*ParseProviderList(ListOf(kValidProvider), &error))[0]);
  EXPECT_TRUE(IsProviderAddress(claude, GURL("https://claude.ai/chat/1")));
  EXPECT_TRUE(IsProviderAddress(claude, GURL("https://api.claude.ai/x")));
  EXPECT_TRUE(IsProviderAddress(claude, GURL("https://claude.ai:8443/")));
  // Only https.
  EXPECT_FALSE(IsProviderAddress(claude, GURL("http://claude.ai/")));
  // No look-alikes.
  EXPECT_FALSE(IsProviderAddress(claude, GURL("https://claude.ai.evil.test/")));
  EXPECT_FALSE(IsProviderAddress(claude, GURL("https://notclaude.ai/")));
  EXPECT_FALSE(IsProviderAddress(claude, GURL("https://accounts.google.com/")));
  EXPECT_TRUE(IsSignInAddress(claude, GURL("https://accounts.google.com/o")));
  EXPECT_FALSE(IsSignInAddress(claude, GURL("https://mail.google.com/")));
}

TEST(ProviderListTest, TestsCanReplaceTheList) {
  std::string error;
  {
    ScopedProvidersForTesting fake(
        std::move(*ParseProviderList(ListOf(kValidProvider), &error)));
    ASSERT_EQ(1u, Providers().size());
    EXPECT_EQ(nullptr, FindProvider("chatgpt"));
  }
  EXPECT_NE(nullptr, FindProvider("chatgpt"));
}

}  // namespace
}  // namespace vietbrowser::ai_panel
