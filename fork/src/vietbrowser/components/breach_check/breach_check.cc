#include "vietbrowser/components/breach_check/breach_check.h"

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/hash/sha1.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "components/password_manager/core/browser/password_form.h"
#include "net/base/load_flags.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "url/gurl.h"

namespace vietbrowser {

namespace {

using password_manager::LeakDetectionError;

constexpr size_t kSuffixLength = 40 - kBreachCheckPrefixLength;

// A padded answer has 800 to 1,000 lines of about 40 bytes.
constexpr size_t kMaxAnswerSize = 256 * 1024;

constexpr base::TimeDelta kTimeout = base::Seconds(15);

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("vietbrowser_password_breach_check",
                                        R"(
      semantics {
        sender: "VietBrowser password breach check"
        description:
          "Checks whether a password has appeared in a known data breach. "
          "Only the first 5 hexadecimal characters of the SHA-1 hash of the "
          "password are sent. The server answers with every breached hash "
          "that starts with them, padded so that the answer's size reveals "
          "nothing, and the comparison happens on the device."
        trigger:
          "The user submits or saves a password on a website, or checks "
          "saved passwords in the password settings."
        data:
          "The first 5 hexadecimal characters of the SHA-1 hash of the "
          "password. No username, no full hash, no site address, no cookies."
        destination: OTHER
        destination_other: "VietBrowser's security server."
      }
      policy {
        cookies_allowed: NO
        setting:
          "Settings, Privacy and security, Security: warnings about "
          "passwords found in data breaches."
        policy_exception_justification: "Not implemented."
      })");

// Requests the range answer for `prefix`. The answer, or std::nullopt on any
// failure (network error, timeout, HTTP error status, oversized answer),
// goes to `callback`.
std::unique_ptr<network::SimpleURLLoader> RequestRange(
    network::SharedURLLoaderFactory* url_loader_factory,
    const std::string& base_url,
    std::string_view prefix,
    network::SimpleURLLoader::BodyAsStringCallback callback) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(base_url + "/range/" + std::string(prefix));
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  // Not kept in the HTTP cache, which would record which prefixes were asked.
  request->load_flags = net::LOAD_DISABLE_CACHE;
  request->headers.SetHeader("Add-Padding", "true");
  std::unique_ptr<network::SimpleURLLoader> loader =
      network::SimpleURLLoader::Create(std::move(request), kTrafficAnnotation);
  loader->SetTimeoutDuration(kTimeout);
  // At most one retry (spec password-breach-check, "Service unreachable").
  loader->SetRetryOptions(
      1, network::SimpleURLLoader::RETRY_ON_5XX |
             network::SimpleURLLoader::RETRY_ON_NETWORK_CHANGE);
  loader->DownloadToString(url_loader_factory, std::move(callback),
                           kMaxAnswerSize);
  return loader;
}

bool IsHex(std::string_view text) {
  for (char c : text) {
    if (!base::IsHexDigit(c)) {
      return false;
    }
  }
  return true;
}

}  // namespace

std::string PasswordSha1Hex(std::u16string_view password) {
  return base::HexEncode(base::SHA1HashString(base::UTF16ToUTF8(password)));
}

std::optional<bool> RangeAnswerListsSuffix(std::string_view answer,
                                           std::string_view suffix) {
  bool listed = false;
  for (std::string_view line : base::SplitStringPiece(
           answer, "\n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    const size_t colon = line.find(':');
    if (colon != kSuffixLength || !IsHex(line.substr(0, colon))) {
      return std::nullopt;
    }
    uint64_t count = 0;
    if (!base::StringToUint64(line.substr(colon + 1), &count)) {
      return std::nullopt;
    }
    if (count > 0 &&
        base::EqualsCaseInsensitiveASCII(line.substr(0, colon), suffix)) {
      listed = true;
    }
  }
  return listed;
}

// --- BreachLeakCheck ---------------------------------------------------------

BreachLeakCheck::BreachLeakCheck(
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
    std::string base_url)
    : url_loader_factory_(std::move(url_loader_factory)),
      base_url_(std::move(base_url)) {}

BreachLeakCheck::~BreachLeakCheck() = default;

void BreachLeakCheck::Start(password_manager::LeakDetectionInitiator initiator,
                            const password_manager::PasswordForm& credentials,
                            LeakDetectionCallback callback) {
  CHECK(!callback_) << "Start is called once per check";
  callback_ = std::move(callback);
  std::string hash = PasswordSha1Hex(credentials.password_value.value());
  std::string prefix = hash.substr(0, kBreachCheckPrefixLength);
  std::string suffix = hash.substr(kBreachCheckPrefixLength);
  loader_ = RequestRange(
      url_loader_factory_.get(), base_url_, prefix,
      base::BindOnce(&BreachLeakCheck::OnAnswer, weak_ptr_factory_.GetWeakPtr(),
                     std::move(suffix)));
}

void BreachLeakCheck::OnAnswer(std::string suffix,
                               std::optional<std::string> answer) {
  loader_.reset();
  if (!answer) {
    std::move(callback_).Run(
        base::unexpected(LeakDetectionError::kNetworkError));
    return;
  }
  std::optional<bool> listed = RangeAnswerListsSuffix(*answer, suffix);
  if (!listed) {
    std::move(callback_).Run(
        base::unexpected(LeakDetectionError::kInvalidServerResponse));
    return;
  }
  // The callback may delete `this`.
  std::move(callback_).Run(password_manager::IsLeaked(*listed));
}

// --- BreachBulkLeakCheck -----------------------------------------------------

BreachBulkLeakCheck::BreachBulkLeakCheck(
    password_manager::BulkLeakCheckDelegateInterface* delegate,
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
    std::string base_url)
    : delegate_(delegate),
      url_loader_factory_(std::move(url_loader_factory)),
      base_url_(std::move(base_url)) {}

BreachBulkLeakCheck::~BreachBulkLeakCheck() = default;

void BreachBulkLeakCheck::CheckCredentials(
    password_manager::LeakDetectionInitiator initiator,
    std::vector<password_manager::LeakCheckCredential> credentials) {
  for (auto& credential : credentials) {
    queue_.push_back(std::move(credential));
  }
  if (!current_) {
    StartNext();
  }
}

size_t BreachBulkLeakCheck::GetPendingChecksCount() const {
  return queue_.size() + (current_ ? 1 : 0);
}

void BreachBulkLeakCheck::StartNext() {
  base::WeakPtr<BreachBulkLeakCheck> self = weak_ptr_factory_.GetWeakPtr();
  while (self && !current_ && !queue_.empty()) {
    current_.emplace(std::move(queue_.front()));
    queue_.pop_front();
    current_hash_ = PasswordSha1Hex(current_->password());
    std::string prefix = current_hash_.substr(0, kBreachCheckPrefixLength);
    auto known = answers_.find(prefix);
    if (known != answers_.end()) {
      Finish(known->second);  // May delete `this`.
      continue;
    }
    // The callback gets its own copy: `prefix` is also read by RequestRange,
    // and moving it out in the same call would empty it first.
    loader_ = RequestRange(
        url_loader_factory_.get(), base_url_, prefix,
        base::BindOnce(&BreachBulkLeakCheck::OnAnswer, self, prefix));
  }
}

void BreachBulkLeakCheck::OnAnswer(std::string prefix,
                                   std::optional<std::string> answer) {
  loader_.reset();
  if (!answer || !RangeAnswerListsSuffix(*answer, "")) {
    // The check cannot be completed. Other passwords are not checked either:
    // the settings say that the check failed (spec password-breach-check,
    // "Offline check from the settings"). The delegate may delete `this`.
    queue_.clear();
    current_.reset();
    delegate_->OnError(answer ? LeakDetectionError::kInvalidServerResponse
                              : LeakDetectionError::kNetworkError);
    return;
  }
  answers_[prefix] = *answer;
  base::WeakPtr<BreachBulkLeakCheck> self = weak_ptr_factory_.GetWeakPtr();
  Finish(answers_[prefix]);
  if (self) {
    StartNext();
  }
}

void BreachBulkLeakCheck::Finish(std::string_view answer) {
  const bool listed =
      RangeAnswerListsSuffix(
          answer,
          std::string_view(current_hash_).substr(kBreachCheckPrefixLength))
          .value_or(false);
  password_manager::LeakCheckCredential credential = std::move(*current_);
  current_.reset();
  current_hash_.clear();
  // May delete `this`.
  delegate_->OnFinishedCredential(std::move(credential),
                                  password_manager::IsLeaked(listed));
}

}  // namespace vietbrowser
