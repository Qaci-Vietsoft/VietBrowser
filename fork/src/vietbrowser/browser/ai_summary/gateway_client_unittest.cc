// Unit tests for the browser's side of the gateway protocol
// (add-ai-page-summary, task 2.2, design D4): the request body, what a
// request carries, reading answers, and the error codes. The network is a
// TestURLLoaderFactory; no gateway runs.

#include "vietbrowser/browser/ai_summary/gateway_client.h"

#include <optional>
#include <string>
#include <vector>

#include "base/json/json_reader.h"
#include "base/test/task_environment.h"
#include "base/test/test_future.h"
#include "base/values.h"
#include "net/base/load_flags.h"
#include "net/base/net_errors.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_status_code.h"
#include "net/url_request/referrer_policy.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/cpp/weak_wrapper_shared_url_loader_factory.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "services/network/test/test_url_loader_factory.h"
#include "services/network/test/test_utils.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_summary/config.h"

namespace vietbrowser::ai_summary {
namespace {

using ::testing::ElementsAre;
using ::testing::HasSubstr;
using ::testing::Not;

constexpr char kSentence[] = "Hà Nội có mưa lớn vào chiều nay.";
constexpr char kText[] =
    "Thời tiết\nHà Nội có mưa lớn vào chiều nay.\nHuế nắng nhẹ.";

GatewayResult<Summary> Parse(int status, const std::string& body) {
  return ParseSummaryAnswer(status, &body, kText);
}

GatewayFailure Error(GatewayError error) {
  return GatewayFailure{error, base::TimeDelta()};
}

TEST(SummaryRequestBodyTest, OnlyTheFourFields) {
  const std::string body =
      SummaryRequestBody({"Thời tiết hôm nay", kText, /*truncated=*/true});
  std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(body, base::JSON_PARSE_RFC);
  ASSERT_TRUE(dict);
  EXPECT_EQ(4u, dict->size());
  EXPECT_EQ("Thời tiết hôm nay", *dict->FindString("title"));
  EXPECT_EQ(kText, *dict->FindString("text"));
  EXPECT_EQ("vi", *dict->FindString("language"));
  EXPECT_EQ(true, dict->FindBool("truncated"));
}

TEST(SummaryRequestBodyTest, LongTitleIsCut) {
  const std::string title(3000, 'a');
  std::optional<base::DictValue> dict = base::JSONReader::ReadDict(
      SummaryRequestBody({title, kText, false}), base::JSON_PARSE_RFC);
  ASSERT_TRUE(dict);
  EXPECT_EQ(kMaxTitleChars, dict->FindString("title")->size());
}

TEST(ParseInfoAnswerTest, ProviderAndLimit) {
  const std::string body =
      R"j({"provider": "Anthropic (Claude)", "max_text_chars": 40000})j";
  GatewayResult<GatewayInfo> info = ParseInfoAnswer(200, &body);
  ASSERT_TRUE(info.has_value());
  EXPECT_EQ("Anthropic (Claude)", info->provider);
  EXPECT_EQ(40000u, info->max_text_chars);
}

TEST(ParseInfoAnswerTest, AnswersThatAreNotTheGateways) {
  const std::string kBodies[] = {
      R"j({"provider": "", "max_text_chars": 40000})j",
      R"j({"provider": "A\nB", "max_text_chars": 40000})j",
      R"j({"max_text_chars": 40000})j",
      R"j({"provider": "Anthropic (Claude)", "max_text_chars": 0})j",
      R"j({"provider": "Anthropic (Claude)", "max_text_chars": -5})j",
      R"j({"provider": "Anthropic (Claude)", "max_text_chars": 2000000})j",
      R"j({"provider": "Anthropic (Claude)", "max_text_chars": "40000"})j",
      R"j(["provider"])j",
      "<html>Not found</html>",
      "",
  };
  for (const std::string& body : kBodies) {
    GatewayResult<GatewayInfo> info = ParseInfoAnswer(200, &body);
    ASSERT_FALSE(info.has_value()) << body;
    EXPECT_EQ(Error(GatewayError::kBadAnswer), info.error()) << body;
  }
  const std::string long_name = R"j({"provider": ")j" + std::string(101, 'x') +
                                R"j(", "max_text_chars": 1})j";
  EXPECT_FALSE(ParseInfoAnswer(200, &long_name).has_value());
  const std::string not_found = "<html>Not found</html>";
  EXPECT_EQ(Error(GatewayError::kBadAnswer),
            ParseInfoAnswer(404, &not_found).error());
}

// covers: ai-page-summary/clear-messages-when-no-summary-is-made#gateway-not-running
TEST(ParseInfoAnswerTest, NoAnswerIsUnreachable) {
  EXPECT_EQ(Error(GatewayError::kUnreachable),
            ParseInfoAnswer(std::nullopt, nullptr).error());
  const std::string body = "{}";
  EXPECT_EQ(Error(GatewayError::kUnreachable),
            ParseInfoAnswer(std::nullopt, &body).error());
  EXPECT_EQ(Error(GatewayError::kUnreachable),
            ParseInfoAnswer(200, nullptr).error());
}

TEST(ParseSummaryAnswerTest, PointsWithSources) {
  GatewayResult<Summary> summary = Parse(200, R"j({
    "points": [
      {"text": "Hà Nội mưa lớn.", "sources": ["Hà Nội có mưa lớn vào chiều nay."]},
      {"text": "Huế nắng.", "sources": ["Huế nắng nhẹ.", "Huế nắng nhẹ."]}
    ],
    "model": "claude-opus-5-5",
    "usage": {"input_tokens": 120, "output_tokens": 40}})j");
  ASSERT_TRUE(summary.has_value());
  EXPECT_EQ("claude-opus-5-5", summary->model);
  EXPECT_THAT(summary->points,
              ElementsAre(SummaryPoint{"Hà Nội mưa lớn.", {kSentence}},
                          SummaryPoint{"Huế nắng.", {"Huế nắng nhẹ."}}));
}

// covers: ai-page-summary/a-source-for-every-point#point-without-a-source-in-the-page
TEST(ParseSummaryAnswerTest, PointWithoutASourceInThePageIsDropped) {
  GatewayResult<Summary> summary = Parse(200, R"j({"points": [
      {"text": "Một.", "sources": ["Hà Nội có mưa lớn vào chiều nay."]},
      {"text": "Hai.", "sources": ["Sài Gòn có bão."]},
      {"text": "Ba.", "sources": ["Huế nắng nhẹ."]}], "model": "m"})j");
  ASSERT_TRUE(summary.has_value());
  ASSERT_EQ(2u, summary->points.size());
  EXPECT_EQ("Một.", summary->points[0].text);
  EXPECT_EQ("Ba.", summary->points[1].text);
}

TEST(ParseSummaryAnswerTest, SourcesNotInThePageAreDropped) {
  GatewayResult<Summary> summary = Parse(200, R"j({"points": [
      {"text": "Một.", "sources": ["Sài Gòn có bão.", "Huế nắng nhẹ.", "",
                                    "   ", 5, null]}]})j");
  ASSERT_TRUE(summary.has_value());
  EXPECT_THAT(summary->points,
              ElementsAre(SummaryPoint{"Một.", {"Huế nắng nhẹ."}}));
}

// covers: ai-page-summary/short-summary-in-vietnamese#english-page (at most 5)
TEST(ParseSummaryAnswerTest, AtMostFivePoints) {
  std::string body = R"j({"points": [)j";
  for (int i = 0; i < 8; ++i) {
    body += std::string(i ? "," : "") +
            R"j({"text": "Ý.", "sources": ["Huế nắng nhẹ."]})j";
  }
  body += "]}";
  GatewayResult<Summary> summary = Parse(200, body);
  ASSERT_TRUE(summary.has_value());
  EXPECT_EQ(kMaxPoints, summary->points.size());
}

// covers (browser part): ai-page-summary/short-summary-in-vietnamese#markup-and-links-in-the-answer
TEST(ParseSummaryAnswerTest, MarkupIsKeptAsText) {
  // The panel shows it with textContent (design D9); the client changes
  // nothing.
  GatewayResult<Summary> summary = Parse(200, R"j({"points": [
      {"text": "<b>bold</b> <img src=x onerror=alert(1)> https://lua-dao.test",
       "sources": ["Huế nắng nhẹ."]}]})j");
  ASSERT_TRUE(summary.has_value());
  EXPECT_EQ("<b>bold</b> <img src=x onerror=alert(1)> https://lua-dao.test",
            summary->points[0].text);
}

TEST(ParseSummaryAnswerTest, NoPointLeftIsNoSummary) {
  EXPECT_EQ(Error(GatewayError::kNoSummary),
            Parse(200, R"j({"points": []})j").error());
  EXPECT_EQ(
      Error(GatewayError::kNoSummary),
      Parse(200, R"j({"points": [{"text": "Một.", "sources": []}]})j").error());
  EXPECT_EQ(
      Error(GatewayError::kNoSummary),
      Parse(200, R"j({"points": [{"text": " ", "sources": ["Huế nắng nhẹ."]},
                                      {"sources": ["Huế nắng nhẹ."]}, "x"]})j")
          .error());
}

TEST(ParseSummaryAnswerTest, ErrorCodes) {
  const struct {
    int status;
    const char* code;
    GatewayError error;
  } kCases[] = {
      {413, "too_large", GatewayError::kTooLarge},
      {422, "provider_refused", GatewayError::kProviderRefused},
      {422, "no_summary", GatewayError::kNoSummary},
      {502, "provider_auth", GatewayError::kProviderAuth},
      {502, "provider_unavailable", GatewayError::kProviderUnavailable},
      {400, "bad_request", GatewayError::kBadRequest},
      {500, "something_new", GatewayError::kBadAnswer},
  };
  for (const auto& c : kCases) {
    EXPECT_EQ(Error(c.error), Parse(c.status, std::string(R"j({"error": ")j") +
                                                  c.code + R"j("})j")
                                  .error())
        << c.code;
  }
  EXPECT_EQ(Error(GatewayError::kBadAnswer),
            Parse(500, "Internal error").error());
  EXPECT_EQ(Error(GatewayError::kBadAnswer), Parse(200, "{not json").error());
  EXPECT_EQ(Error(GatewayError::kBadAnswer),
            Parse(200, R"j({"model": "m"})j").error());
}

// covers: ai-page-summary/clear-messages-when-no-summary-is-made#request-limit-reached
TEST(ParseSummaryAnswerTest, RateLimitedSaysWhenToTryAgain) {
  EXPECT_EQ(
      (GatewayFailure{GatewayError::kRateLimited, base::Seconds(1800)}),
      Parse(429, R"j({"error": "rate_limited", "retry_after_seconds": 1800})j")
          .error());
  // Kept between 1 second and 1 hour; 60 seconds when the gateway says
  // nothing.
  EXPECT_EQ(
      base::Seconds(3600),
      Parse(429,
            R"j({"error": "rate_limited", "retry_after_seconds": 999999})j")
          .error()
          .retry_after);
  EXPECT_EQ(
      base::Seconds(1),
      Parse(429, R"j({"error": "rate_limited", "retry_after_seconds": -3})j")
          .error()
          .retry_after);
  EXPECT_EQ(base::Seconds(60),
            Parse(429, R"j({"error": "rate_limited"})j").error().retry_after);
}

class GatewayClientTest : public testing::Test {
 protected:
  GatewayClientTest() {
    factory_.SetInterceptor(base::BindRepeating(
        [](std::vector<network::ResourceRequest>* requests,
           const network::ResourceRequest& request) {
          requests->push_back(request);
        },
        &requests_));
  }

  base::test::TaskEnvironment task_environment_;
  network::TestURLLoaderFactory factory_;
  std::vector<network::ResourceRequest> requests_;
  const GURL gateway_ = GatewayUrlFrom("http://127.0.0.1:8766/", false);
};

TEST_F(GatewayClientTest, Info) {
  factory_.AddResponse(
      "http://127.0.0.1:8766/v1/info",
      R"j({"provider": "Mô hình thử nghiệm (test mode)", "max_text_chars": 40000})j");
  GatewayClient client(gateway_, factory_.GetSafeWeakWrapper());
  base::test::TestFuture<GatewayResult<GatewayInfo>> info;
  client.GetInfo(info.GetCallback());
  ASSERT_TRUE(info.Get().has_value());
  EXPECT_EQ("Mô hình thử nghiệm (test mode)", info.Get()->provider);

  ASSERT_EQ(1u, requests_.size());
  const network::ResourceRequest& request = requests_[0];
  EXPECT_EQ("GET", request.method);
  EXPECT_EQ(network::mojom::CredentialsMode::kOmit, request.credentials_mode);
  EXPECT_EQ(net::ReferrerPolicy::NO_REFERRER, request.referrer_policy);
  EXPECT_TRUE(request.referrer.is_empty());
  EXPECT_TRUE(request.load_flags & net::LOAD_DISABLE_CACHE);
  EXPECT_EQ(nullptr, request.request_body);
}

// covers (browser part): ai-page-summary/only-the-pages-text-is-sent#what-a-request-carries
TEST_F(GatewayClientTest, SummaryRequestCarriesOnlyTheBody) {
  factory_.AddResponse(
      "http://127.0.0.1:8766/v1/summary",
      R"j({"points": [{"text": "Mưa.", "sources": ["Hà Nội có mưa lớn vào chiều nay."]}],
          "model": "fake"})j");
  GatewayClient client(gateway_, factory_.GetSafeWeakWrapper());
  base::test::TestFuture<GatewayResult<Summary>> summary;
  client.Summarize({"Thời tiết", kText, false}, summary.GetCallback());
  ASSERT_TRUE(summary.Get().has_value());
  EXPECT_THAT(summary.Get()->points,
              ElementsAre(SummaryPoint{"Mưa.", {kSentence}}));

  ASSERT_EQ(1u, requests_.size());
  const network::ResourceRequest& request = requests_[0];
  EXPECT_EQ("POST", request.method);
  EXPECT_EQ(GURL("http://127.0.0.1:8766/v1/summary"), request.url);
  EXPECT_EQ(network::mojom::CredentialsMode::kOmit, request.credentials_mode);
  EXPECT_EQ(net::ReferrerPolicy::NO_REFERRER, request.referrer_policy);
  EXPECT_TRUE(request.referrer.is_empty());
  EXPECT_TRUE(request.load_flags & net::LOAD_DISABLE_CACHE);
  EXPECT_EQ(SummaryRequestBody({"Thời tiết", kText, false}),
            network::GetUploadData(request));
  EXPECT_THAT(request.headers.ToString(), Not(HasSubstr("Cookie")));
}

TEST_F(GatewayClientTest, GatewayUnderAPath) {
  const GURL gateway = GatewayUrlFrom("https://ai.example.vn/gateway/", false);
  factory_.AddResponse("https://ai.example.vn/gateway/v1/info",
                       R"j({"provider": "P", "max_text_chars": 10})j");
  GatewayClient client(gateway, factory_.GetSafeWeakWrapper());
  base::test::TestFuture<GatewayResult<GatewayInfo>> info;
  client.GetInfo(info.GetCallback());
  EXPECT_TRUE(info.Get().has_value());
}

// covers: ai-page-summary/clear-messages-when-no-summary-is-made#gateway-not-running
TEST_F(GatewayClientTest, ConnectionRefusedIsUnreachable) {
  factory_.AddResponse(
      GURL("http://127.0.0.1:8766/v1/summary"),
      network::mojom::URLResponseHead::New(), "",
      network::URLLoaderCompletionStatus(net::ERR_CONNECTION_REFUSED));
  GatewayClient client(gateway_, factory_.GetSafeWeakWrapper());
  base::test::TestFuture<GatewayResult<Summary>> summary;
  client.Summarize({"", kText, false}, summary.GetCallback());
  EXPECT_EQ(Error(GatewayError::kUnreachable), summary.Get().error());
}

// covers: ai-page-summary/clear-messages-when-no-summary-is-made#request-limit-reached
TEST_F(GatewayClientTest, RateLimitedAnswer) {
  factory_.AddResponse(
      "http://127.0.0.1:8766/v1/summary",
      R"j({"error": "rate_limited", "retry_after_seconds": 120})j",
      net::HTTP_TOO_MANY_REQUESTS);
  GatewayClient client(gateway_, factory_.GetSafeWeakWrapper());
  base::test::TestFuture<GatewayResult<Summary>> summary;
  client.Summarize({"", kText, false}, summary.GetCallback());
  EXPECT_EQ((GatewayFailure{GatewayError::kRateLimited, base::Seconds(120)}),
            summary.Get().error());
}

TEST_F(GatewayClientTest, NewRequestCancelsTheOneInProgress) {
  GatewayClient client(gateway_, factory_.GetSafeWeakWrapper());
  bool first_ran = false;
  client.GetInfo(base::BindOnce(
      [](bool* ran, GatewayResult<GatewayInfo>) { *ran = true; }, &first_ran));
  base::test::TestFuture<GatewayResult<GatewayInfo>> second;
  client.GetInfo(second.GetCallback());
  factory_.AddResponse("http://127.0.0.1:8766/v1/info",
                       R"j({"provider": "P", "max_text_chars": 10})j");
  EXPECT_TRUE(second.Get().has_value());
  EXPECT_FALSE(first_ran);
}

}  // namespace
}  // namespace vietbrowser::ai_summary
