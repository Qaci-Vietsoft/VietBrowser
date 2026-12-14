// The browser's side of the model gateway protocol (add-ai-page-summary,
// design D4):
//
//   GET  <gateway>/v1/info     -> {"provider", "max_text_chars"}
//   POST <gateway>/v1/summary  {"title", "text", "language": "vi",
//                               "truncated"}
//                              -> {"points": [{"text", "sources"}], "model",
//                                  "usage"} or {"error",
//                                  "retry_after_seconds"?}
//
// Requests carry no cookies, no referrer and no address of the page, and are
// not kept in the HTTP cache. The browser does not trust the answer (design
// D9): it keeps only points whose sources are passages of the text it sent.

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_GATEWAY_CLIENT_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_GATEWAY_CLIENT_H_

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/types/expected.h"
#include "url/gurl.h"

namespace network {
class SharedURLLoaderFactory;
class SimpleURLLoader;
}  // namespace network

namespace vietbrowser::ai_summary {

// The longest answer the browser reads, and the longest provider name and
// title it accepts or sends.
inline constexpr size_t kMaxAnswerBytes = 256 * 1024;
inline constexpr size_t kMaxProviderChars = 100;
inline constexpr size_t kMaxTitleChars = 2000;
// At most this many points are shown (spec ai-page-summary, "Short summary in
// Vietnamese").
inline constexpr size_t kMaxPoints = 5;
// How long the browser waits. A summary can take the provider up to 120
// seconds (vbai.claude's timeout).
inline constexpr base::TimeDelta kInfoTimeout = base::Seconds(15);
inline constexpr base::TimeDelta kSummaryTimeout = base::Seconds(150);

// Why no answer was used. The gateway's error codes, and the browser's own.
enum class GatewayError {
  // No answer: the address does not answer, a network error, or a timeout.
  kUnreachable,
  // An answer that is not the gateway's: unreadable, or missing fields.
  kBadAnswer,
  // The gateway's codes ("too_large", "rate_limited" and so on).
  kTooLarge,
  kRateLimited,
  kProviderRefused,
  kProviderAuth,
  kProviderUnavailable,
  kNoSummary,
  kBadRequest,
};

struct GatewayFailure {
  GatewayError error = GatewayError::kUnreachable;
  // For kRateLimited: when to try again, as the gateway says, from 1 second
  // to 1 hour. Zero otherwise.
  base::TimeDelta retry_after;

  bool operator==(const GatewayFailure&) const = default;
};

template <typename T>
using GatewayResult = base::expected<T, GatewayFailure>;

struct GatewayInfo {
  // The provider the text goes to, as the consent question names it.
  std::string provider;
  // The longest page text the gateway accepts, in characters.
  size_t max_text_chars = 0;
};

struct SummaryRequest {
  std::string title;
  std::string text;
  bool truncated = false;
};

struct SummaryPoint {
  std::string text;
  // Passages of the page, each found in the text that was sent.
  std::vector<std::string> sources;

  bool operator==(const SummaryPoint&) const = default;
};

struct Summary {
  std::vector<SummaryPoint> points;
  std::string model;
};

// The JSON body of a summary request: the title (cut to kMaxTitleChars), the
// text, the language "vi" and the cut flag. Nothing else.
std::string SummaryRequestBody(const SummaryRequest& request);

// Reads an answer. `http_status` is empty when no HTTP answer came. Exposed
// for tests; GatewayClient uses them.
GatewayResult<GatewayInfo> ParseInfoAnswer(std::optional<int> http_status,
                                           const std::string* body);
// Keeps at most kMaxPoints points, each with the sources that are passages of
// `sent_text`; a point left without a source is dropped. No point left is
// kNoSummary.
GatewayResult<Summary> ParseSummaryAnswer(std::optional<int> http_status,
                                          const std::string* body,
                                          std::string_view sent_text);

// One request at a time: a new request cancels the one in progress, and
// destroying the client cancels it too, without running its callback.
class GatewayClient {
 public:
  // `gateway` is a value of GatewayUrl().
  GatewayClient(GURL gateway,
                scoped_refptr<network::SharedURLLoaderFactory> factory);
  GatewayClient(const GatewayClient&) = delete;
  GatewayClient& operator=(const GatewayClient&) = delete;
  ~GatewayClient();

  void GetInfo(base::OnceCallback<void(GatewayResult<GatewayInfo>)> done);
  void Summarize(SummaryRequest request,
                 base::OnceCallback<void(GatewayResult<Summary>)> done);

 private:
  void OnInfo(base::OnceCallback<void(GatewayResult<GatewayInfo>)> done,
              std::optional<std::string> body);
  void OnSummary(std::string sent_text,
                 base::OnceCallback<void(GatewayResult<Summary>)> done,
                 std::optional<std::string> body);
  std::optional<int> HttpStatus() const;

  const GURL gateway_;
  const scoped_refptr<network::SharedURLLoaderFactory> factory_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  base::WeakPtrFactory<GatewayClient> weak_factory_{this};
};

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_GATEWAY_CLIENT_H_
