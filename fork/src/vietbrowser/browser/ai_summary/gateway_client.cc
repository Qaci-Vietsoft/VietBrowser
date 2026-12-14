// The browser's side of the model gateway protocol (add-ai-page-summary,
// design D4). See gateway_client.h.

#include "vietbrowser/browser/ai_summary/gateway_client.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/string_util.h"
#include "base/types/expected_macros.h"
#include "base/values.h"
#include "net/base/load_flags.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "net/url_request/referrer_policy.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "vietbrowser/browser/ai_summary/config.h"
#include "vietbrowser/browser/ai_summary/page_text.h"

namespace vietbrowser::ai_summary {

namespace {

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("vietbrowser_ai_page_summary", R"(
      semantics {
        sender: "VietBrowser page summary"
        description:
          "Asks VietBrowser's model gateway for a short Vietnamese summary of "
          "the page the user is reading. The gateway sends the text to the "
          "AI provider it names, and answers with at most 5 points, each with "
          "the passages of the page it is based on."
        trigger:
          "The user chooses 'Summarize page' in the app menu or the page's "
          "context menu, and agrees to send the page's text to the provider "
          "for this site. Opening the panel also asks the gateway which "
          "provider it uses. Nothing is sent in the background."
        data:
          "The page's title, the text the page shows (no field values, no "
          "password fields: pages with a password field send nothing), the "
          "summary language and whether the text was cut. No address of the "
          "page, no cookies, no referrer."
        destination: OTHER
        destination_other: "VietBrowser's model gateway."
      }
      policy {
        cookies_allowed: NO
        setting:
          "Not sent unless the user asks for a summary and agrees for the "
          "site. Sites the user chose to remember can be removed in "
          "settings. Unavailable in incognito and guest windows, and in "
          "builds without a gateway address."
        policy_exception_justification: "Not implemented."
      })");

constexpr int kMaxTextCharsAccepted = 1'000'000;
constexpr int kMaxRetryAfterSeconds = 3600;
constexpr size_t kMaxPointChars = 2000;

constexpr std::pair<std::string_view, GatewayError> kErrorCodes[] = {
    {"too_large", GatewayError::kTooLarge},
    {"rate_limited", GatewayError::kRateLimited},
    {"provider_refused", GatewayError::kProviderRefused},
    {"provider_auth", GatewayError::kProviderAuth},
    {"provider_unavailable", GatewayError::kProviderUnavailable},
    {"no_summary", GatewayError::kNoSummary},
    {"bad_request", GatewayError::kBadRequest},
};

GatewayFailure Failure(GatewayError error) {
  return GatewayFailure{error, base::TimeDelta()};
}

// Characters, not bytes, of valid UTF-8 `text`.
size_t CountChars(std::string_view text) {
  return static_cast<size_t>(std::ranges::count_if(text, [](char c) {
    return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
  }));
}

bool HasControlCharacter(std::string_view text) {
  return std::ranges::any_of(
      text, [](char c) { return static_cast<unsigned char>(c) < 0x20; });
}

// The answer as a dictionary, or the failure it means. `http_status` and
// `body` as for ParseInfoAnswer().
base::expected<base::DictValue, GatewayFailure> ReadAnswer(
    std::optional<int> http_status,
    const std::string* body) {
  if (!http_status || !body) {
    return base::unexpected(Failure(GatewayError::kUnreachable));
  }
  std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  if (!dict) {
    return base::unexpected(Failure(GatewayError::kBadAnswer));
  }
  if (*http_status == 200) {
    return std::move(*dict);
  }
  const std::string* code = dict->FindString("error");
  for (const auto& [name, error] : kErrorCodes) {
    if (code && *code == name) {
      GatewayFailure failure = Failure(error);
      if (error == GatewayError::kRateLimited) {
        const int seconds =
            std::clamp(dict->FindInt("retry_after_seconds").value_or(60), 1,
                       kMaxRetryAfterSeconds);
        failure.retry_after = base::Seconds(seconds);
      }
      return base::unexpected(failure);
    }
  }
  return base::unexpected(Failure(GatewayError::kBadAnswer));
}

std::unique_ptr<network::SimpleURLLoader> MakeLoader(const GURL& url,
                                                     std::string_view method,
                                                     base::TimeDelta timeout) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = url;
  request->method = std::string(method);
  // No cookies and no referrer; nothing of the page but what the body says.
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->referrer_policy = net::ReferrerPolicy::NO_REFERRER;
  // The page's text is not kept in the HTTP cache.
  request->load_flags = net::LOAD_DISABLE_CACHE;
  request->headers.SetHeader(net::HttpRequestHeaders::kAccept,
                             "application/json");
  std::unique_ptr<network::SimpleURLLoader> loader =
      network::SimpleURLLoader::Create(std::move(request), kTrafficAnnotation);
  loader->SetTimeoutDuration(timeout);
  // The gateway's errors come with an HTTP error status and a JSON body.
  loader->SetAllowHttpErrorResults(true);
  return loader;
}

}  // namespace

std::string SummaryRequestBody(const SummaryRequest& request) {
  base::DictValue body;
  body.Set("title", CutText(request.title, kMaxTitleChars).text);
  body.Set("text", request.text);
  body.Set("language", "vi");
  body.Set("truncated", request.truncated);
  return base::WriteJson(body).value_or(std::string());
}

GatewayResult<GatewayInfo> ParseInfoAnswer(std::optional<int> http_status,
                                           const std::string* body) {
  ASSIGN_OR_RETURN(base::DictValue dict, ReadAnswer(http_status, body));
  const std::string* provider = dict.FindString("provider");
  const std::optional<int> max_text_chars = dict.FindInt("max_text_chars");
  if (!provider || provider->empty() ||
      CountChars(*provider) > kMaxProviderChars ||
      HasControlCharacter(*provider) || !max_text_chars ||
      *max_text_chars <= 0 || *max_text_chars > kMaxTextCharsAccepted) {
    return base::unexpected(Failure(GatewayError::kBadAnswer));
  }
  return GatewayInfo{*provider, static_cast<size_t>(*max_text_chars)};
}

GatewayResult<Summary> ParseSummaryAnswer(std::optional<int> http_status,
                                          const std::string* body,
                                          std::string_view sent_text) {
  ASSIGN_OR_RETURN(base::DictValue dict, ReadAnswer(http_status, body));
  const base::ListValue* points = dict.FindList("points");
  if (!points) {
    return base::unexpected(Failure(GatewayError::kBadAnswer));
  }
  Summary summary;
  if (const std::string* model = dict.FindString("model");
      model && CountChars(*model) <= kMaxProviderChars &&
      !HasControlCharacter(*model)) {
    summary.model = *model;
  }
  for (const base::Value& item : *points) {
    if (summary.points.size() == kMaxPoints) {
      break;
    }
    const base::DictValue* point = item.GetIfDict();
    const std::string* text = point ? point->FindString("text") : nullptr;
    const base::ListValue* sources =
        point ? point->FindList("sources") : nullptr;
    if (!text || !sources ||
        base::TrimWhitespaceASCII(*text, base::TRIM_ALL).empty() ||
        CountChars(*text) > kMaxPointChars) {
      continue;
    }
    SummaryPoint kept{*text, {}};
    for (const base::Value& source : *sources) {
      const std::string* passage = source.GetIfString();
      if (passage &&
          !base::TrimWhitespaceASCII(*passage, base::TRIM_ALL).empty() &&
          sent_text.find(*passage) != std::string_view::npos &&
          !std::ranges::contains(kept.sources, *passage)) {
        kept.sources.push_back(*passage);
      }
    }
    if (!kept.sources.empty()) {
      summary.points.push_back(std::move(kept));
    }
  }
  if (summary.points.empty()) {
    return base::unexpected(Failure(GatewayError::kNoSummary));
  }
  return summary;
}

GatewayClient::GatewayClient(
    GURL gateway,
    scoped_refptr<network::SharedURLLoaderFactory> factory)
    : gateway_(std::move(gateway)), factory_(std::move(factory)) {}

GatewayClient::~GatewayClient() = default;

void GatewayClient::GetInfo(
    base::OnceCallback<void(GatewayResult<GatewayInfo>)> done) {
  loader_ =
      MakeLoader(GatewayEndpoint(gateway_, "v1/info"), "GET", kInfoTimeout);
  loader_->DownloadToString(
      factory_.get(),
      base::BindOnce(&GatewayClient::OnInfo, weak_factory_.GetWeakPtr(),
                     std::move(done)),
      kMaxAnswerBytes);
}

void GatewayClient::Summarize(
    SummaryRequest request,
    base::OnceCallback<void(GatewayResult<Summary>)> done) {
  loader_ = MakeLoader(GatewayEndpoint(gateway_, "v1/summary"), "POST",
                       kSummaryTimeout);
  loader_->AttachStringForUpload(SummaryRequestBody(request),
                                 "application/json");
  loader_->DownloadToString(
      factory_.get(),
      base::BindOnce(&GatewayClient::OnSummary, weak_factory_.GetWeakPtr(),
                     std::move(request.text), std::move(done)),
      kMaxAnswerBytes);
}

std::optional<int> GatewayClient::HttpStatus() const {
  if (!loader_ || !loader_->ResponseInfo() ||
      !loader_->ResponseInfo()->headers) {
    return std::nullopt;
  }
  return loader_->ResponseInfo()->headers->response_code();
}

void GatewayClient::OnInfo(
    base::OnceCallback<void(GatewayResult<GatewayInfo>)> done,
    std::optional<std::string> body) {
  const std::optional<int> status = HttpStatus();
  loader_.reset();
  std::move(done).Run(ParseInfoAnswer(status, body ? &*body : nullptr));
}

void GatewayClient::OnSummary(
    std::string sent_text,
    base::OnceCallback<void(GatewayResult<Summary>)> done,
    std::optional<std::string> body) {
  const std::optional<int> status = HttpStatus();
  loader_.reset();
  std::move(done).Run(
      ParseSummaryAnswer(status, body ? &*body : nullptr, sent_text));
}

}  // namespace vietbrowser::ai_summary
