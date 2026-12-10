// VietBrowser's password breach check (add-scam-and-login-protection, design
// D4; spec password-breach-check).
//
// For each password, the browser computes the SHA-1 hash of its UTF-8 bytes,
// in upper-case hexadecimal. Only the first 5 characters go to the security
// server, as "<BreachCheckUrl()>/range/<prefix>" with the header
// "Add-Padding: true" (the Pwned Passwords range method). The answer lists
// the remaining 35 characters of every known breached hash with that prefix,
// one "SUFFIX:COUNT" per line, plus padding lines with a count of 0, so that
// its size does not reveal the prefix. The comparison happens on the device.
// The username, the full hash and the site's address are never sent.
//
// A failed request is retried at most once (server errors and network
// changes only), and a failure never shows a warning.

#ifndef VIETBROWSER_COMPONENTS_BREACH_CHECK_BREACH_CHECK_H_
#define VIETBROWSER_COMPONENTS_BREACH_CHECK_BREACH_CHECK_H_

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "components/password_manager/core/browser/leak_detection/bulk_leak_check.h"
#include "components/password_manager/core/browser/leak_detection/bulk_leak_check_delegate_interface.h"
#include "components/password_manager/core/browser/leak_detection/leak_detection_check.h"

namespace network {
class SharedURLLoaderFactory;
class SimpleURLLoader;
}  // namespace network

namespace vietbrowser {

// Number of hexadecimal characters of the hash that leave the device.
inline constexpr size_t kBreachCheckPrefixLength = 5;

// The upper-case hexadecimal SHA-1 hash of `password`'s UTF-8 bytes (40
// characters).
std::string PasswordSha1Hex(std::u16string_view password);

// Whether a range answer lists `suffix` (35 hexadecimal characters, any case)
// with a count above 0. Padding lines have a count of 0 and never match.
// std::nullopt when the answer is not a well-formed range answer.
std::optional<bool> RangeAnswerListsSuffix(std::string_view answer,
                                           std::string_view suffix);

// The check of one submitted or saved password (Chromium's
// LeakDetectionCheck), made by LeakDetectionCheckFactoryImpl.
class BreachLeakCheck : public password_manager::LeakDetectionCheck {
 public:
  // `base_url` is BreachCheckUrl(), without a trailing slash.
  BreachLeakCheck(
      scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
      std::string base_url);
  ~BreachLeakCheck() override;

  // password_manager::LeakDetectionCheck:
  void Start(password_manager::LeakDetectionInitiator initiator,
             const password_manager::PasswordForm& credentials,
             LeakDetectionCallback callback) override;

 private:
  void OnAnswer(std::string suffix, std::optional<std::string> answer);

  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory_;
  const std::string base_url_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  LeakDetectionCallback callback_;
  base::WeakPtrFactory<BreachLeakCheck> weak_ptr_factory_{this};
};

// The check of many saved passwords, from the password settings (Chromium's
// BulkLeakCheck), made by LeakDetectionCheckFactoryImpl. Passwords are checked
// one after the other; an answer is reused for passwords with the same prefix.
class BreachBulkLeakCheck : public password_manager::BulkLeakCheck {
 public:
  BreachBulkLeakCheck(
      password_manager::BulkLeakCheckDelegateInterface* delegate,
      scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
      std::string base_url);
  ~BreachBulkLeakCheck() override;

  // password_manager::BulkLeakCheck:
  void CheckCredentials(
      password_manager::LeakDetectionInitiator initiator,
      std::vector<password_manager::LeakCheckCredential> credentials) override;
  size_t GetPendingChecksCount() const override;

 private:
  void StartNext();
  void OnAnswer(std::string prefix, std::optional<std::string> answer);
  // Reports the current credential. May delete `this`.
  void Finish(std::string_view answer);

  const raw_ptr<password_manager::BulkLeakCheckDelegateInterface> delegate_;
  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory_;
  const std::string base_url_;
  std::deque<password_manager::LeakCheckCredential> queue_;
  std::optional<password_manager::LeakCheckCredential> current_;
  std::string current_hash_;
  std::map<std::string, std::string> answers_;  // prefix -> answer
  std::unique_ptr<network::SimpleURLLoader> loader_;
  base::WeakPtrFactory<BreachBulkLeakCheck> weak_ptr_factory_{this};
};

}  // namespace vietbrowser

#endif  // VIETBROWSER_COMPONENTS_BREACH_CHECK_BREACH_CHECK_H_
