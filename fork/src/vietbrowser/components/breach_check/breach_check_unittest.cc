#include "vietbrowser/components/breach_check/breach_check.h"

#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/run_until.h"
#include "base/test/task_environment.h"
#include "base/test/test_future.h"
#include "components/password_manager/core/browser/leak_detection/leak_detection_request_utils.h"
#include "components/password_manager/core/browser/leak_detection/leak_detection_types.h"
#include "components/password_manager/core/browser/password_form.h"
#include "components/password_manager/core/browser/password_string.h"
#include "net/base/net_errors.h"
#include "net/http/http_status_code.h"
#include "services/network/public/cpp/weak_wrapper_shared_url_loader_factory.h"
#include "services/network/test/test_url_loader_factory.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace vietbrowser {
namespace {

using password_manager::IsLeaked;
using password_manager::LeakCheckCredential;
using password_manager::LeakDetectionError;
using password_manager::LeakDetectionInitiator;
using ::testing::HasSubstr;
using ::testing::Not;

constexpr char kBaseUrl[] = "https://security.test/breach";

// SHA-1 of "password" is 5BAA61E4C9B93F3F0682250B6CF8331B7EE68FD8.
constexpr char kPassword[] = "password";
constexpr char kPasswordPrefix[] = "5BAA6";
constexpr char kPasswordSuffix[] = "1E4C9B93F3F0682250B6CF8331B7EE68FD8";

std::string RangeUrl(const std::string& prefix) {
  return std::string(kBaseUrl) + "/range/" + prefix;
}

// A padded answer: `listed` with a count, plus padding lines with count 0.
std::string Answer(const std::vector<std::string>& listed) {
  std::string answer;
  for (const std::string& suffix : listed) {
    answer += suffix + ":42\r\n";
  }
  answer += "0000000000000000000000000000000000A:0\r\n";
  answer += "FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF:0\r\n";
  return answer;
}

TEST(BreachCheckTest, HashesTheUtf8Password) {
  EXPECT_EQ(PasswordSha1Hex(u"password"),
            "5BAA61E4C9B93F3F0682250B6CF8331B7EE68FD8");
  // Vietnamese text is hashed as UTF-8, as the breach data is.
  EXPECT_EQ(PasswordSha1Hex(u"mật khẩu").size(), 40u);
  EXPECT_NE(PasswordSha1Hex(u"mật khẩu"), PasswordSha1Hex(u"mat khau"));
}

TEST(BreachCheckTest, ReadsRangeAnswers) {
  EXPECT_EQ(RangeAnswerListsSuffix(Answer({kPasswordSuffix}), kPasswordSuffix),
            true);
  EXPECT_EQ(RangeAnswerListsSuffix(Answer({}), kPasswordSuffix), false);
  // Case does not matter.
  EXPECT_EQ(RangeAnswerListsSuffix(Answer({kPasswordSuffix}),
                                   "1e4c9b93f3f0682250b6cf8331b7ee68fd8"),
            true);
  // A padding line (count 0) never counts as breached.
  EXPECT_EQ(RangeAnswerListsSuffix(std::string(kPasswordSuffix) + ":0\n",
                                   kPasswordSuffix),
            false);
  EXPECT_EQ(RangeAnswerListsSuffix("", kPasswordSuffix), false);
  // Malformed answers.
  EXPECT_EQ(RangeAnswerListsSuffix("<html>error</html>", kPasswordSuffix),
            std::nullopt);
  EXPECT_EQ(RangeAnswerListsSuffix(std::string(kPasswordSuffix) + ":many\n",
                                   kPasswordSuffix),
            std::nullopt);
}

class BreachLeakCheckTest : public testing::Test {
 protected:
  scoped_refptr<network::SharedURLLoaderFactory> factory() {
    return base::MakeRefCounted<network::WeakWrapperSharedURLLoaderFactory>(
        &url_loader_factory_);
  }

  password_manager::PasswordForm Credentials(const std::string& username,
                                             const std::string& password) {
    password_manager::PasswordForm form;
    form.url = GURL("https://bank.test/login");
    form.signon_realm = "https://bank.test/";
    form.username_value = base::UTF8ToUTF16(username);
    form.password_value =
        password_manager::PasswordString(base::UTF8ToUTF16(password));
    return form;
  }

  base::test::TaskEnvironment task_environment_;
  network::TestURLLoaderFactory url_loader_factory_;
};

// covers: password-breach-check/only-a-hash-prefix-leaves-the-device#traffic-during-a-check
TEST_F(BreachLeakCheckTest, SendsOnlyThePrefix) {
  std::vector<network::ResourceRequest> requests;
  url_loader_factory_.SetInterceptor(base::BindRepeating(
      [](std::vector<network::ResourceRequest>* requests,
         const network::ResourceRequest& request) {
        requests->push_back(request);
      },
      &requests));
  url_loader_factory_.AddResponse(RangeUrl(kPasswordPrefix),
                                  Answer({kPasswordSuffix}));

  BreachLeakCheck check(factory(), kBaseUrl);
  base::test::TestFuture<base::expected<IsLeaked, LeakDetectionError>> result;
  check.Start(LeakDetectionInitiator::kSignInCheck,
              Credentials("nguyen.van.a@example.test", kPassword),
              result.GetCallback());
  ASSERT_TRUE(result.Get().has_value());

  ASSERT_EQ(requests.size(), 1u);
  const network::ResourceRequest& request = requests[0];
  EXPECT_EQ(request.url.spec(), RangeUrl(kPasswordPrefix));
  EXPECT_EQ(request.headers.GetHeader("Add-Padding"), "true");
  EXPECT_EQ(request.credentials_mode, network::mojom::CredentialsMode::kOmit);
  // Nothing else about the password, the username or the site.
  const std::string all =
      request.url.spec() + request.headers.ToString() + request.referrer.spec();
  EXPECT_THAT(all, Not(HasSubstr(kPasswordSuffix)));
  EXPECT_THAT(all, Not(HasSubstr(kPassword)));
  EXPECT_THAT(all, Not(HasSubstr("nguyen")));
  EXPECT_THAT(all, Not(HasSubstr("bank.test")));
  EXPECT_EQ(request.request_body, nullptr);
}

// covers: password-breach-check/warning-for-a-breached-password#submitted-password-found-in-the-breach-data
TEST_F(BreachLeakCheckTest, BreachedPassword) {
  url_loader_factory_.AddResponse(RangeUrl(kPasswordPrefix),
                                  Answer({kPasswordSuffix}));
  BreachLeakCheck check(factory(), kBaseUrl);
  base::test::TestFuture<base::expected<IsLeaked, LeakDetectionError>> result;
  check.Start(LeakDetectionInitiator::kSignInCheck,
              Credentials("user", kPassword), result.GetCallback());
  ASSERT_TRUE(result.Get().has_value());
  EXPECT_TRUE(result.Get().value().value());
}

// covers: password-breach-check/warning-for-a-breached-password#password-not-in-the-breach-data
TEST_F(BreachLeakCheckTest, PasswordNotInTheBreachData) {
  url_loader_factory_.AddResponse(RangeUrl(kPasswordPrefix), Answer({}));
  BreachLeakCheck check(factory(), kBaseUrl);
  base::test::TestFuture<base::expected<IsLeaked, LeakDetectionError>> result;
  check.Start(LeakDetectionInitiator::kSignInCheck,
              Credentials("user", kPassword), result.GetCallback());
  ASSERT_TRUE(result.Get().has_value());
  EXPECT_FALSE(result.Get().value().value());
}

TEST_F(BreachLeakCheckTest, ServerUnreachable) {
  url_loader_factory_.AddResponse(
      GURL(RangeUrl(kPasswordPrefix)), network::mojom::URLResponseHead::New(),
      "", network::URLLoaderCompletionStatus(net::ERR_CONNECTION_REFUSED));
  BreachLeakCheck check(factory(), kBaseUrl);
  base::test::TestFuture<base::expected<IsLeaked, LeakDetectionError>> result;
  check.Start(LeakDetectionInitiator::kSignInCheck,
              Credentials("user", kPassword), result.GetCallback());
  ASSERT_FALSE(result.Get().has_value());
  EXPECT_EQ(result.Get().error(), LeakDetectionError::kNetworkError);
}

TEST_F(BreachLeakCheckTest, ServerError) {
  url_loader_factory_.AddResponse(RangeUrl(kPasswordPrefix), "unavailable",
                                  net::HTTP_SERVICE_UNAVAILABLE);
  BreachLeakCheck check(factory(), kBaseUrl);
  base::test::TestFuture<base::expected<IsLeaked, LeakDetectionError>> result;
  check.Start(LeakDetectionInitiator::kSignInCheck,
              Credentials("user", kPassword), result.GetCallback());
  ASSERT_FALSE(result.Get().has_value());
  EXPECT_EQ(result.Get().error(), LeakDetectionError::kNetworkError);
}

// Records what a bulk check reports.
class RecordingDelegate
    : public password_manager::BulkLeakCheckDelegateInterface {
 public:
  void OnFinishedCredential(LeakCheckCredential credential,
                            IsLeaked is_leaked) override {
    finished.push_back(base::UTF16ToUTF8(credential.username()));
    if (is_leaked.value()) {
      leaked.push_back(base::UTF16ToUTF8(credential.username()));
    }
  }
  void OnError(LeakDetectionError error) override { errors.push_back(error); }

  std::vector<std::string> finished;
  std::vector<std::string> leaked;
  std::vector<LeakDetectionError> errors;
};

std::vector<LeakCheckCredential> FiveCredentials() {
  std::vector<LeakCheckCredential> credentials;
  credentials.emplace_back(u"a", u"password");  // breached
  credentials.emplace_back(u"b", u"123456");    // breached
  credentials.emplace_back(u"c", u"correct horse battery staple vn 1");
  credentials.emplace_back(u"d", u"correct horse battery staple vn 2");
  credentials.emplace_back(u"e", u"password");  // same prefix as a: no request
  return credentials;
}

void AddAnswers(network::TestURLLoaderFactory& factory,
                const std::vector<std::u16string>& breached,
                const std::vector<std::u16string>& clean) {
  for (const std::u16string& password : breached) {
    const std::string hash = PasswordSha1Hex(password);
    factory.AddResponse(RangeUrl(hash.substr(0, 5)), Answer({hash.substr(5)}));
  }
  for (const std::u16string& password : clean) {
    factory.AddResponse(RangeUrl(PasswordSha1Hex(password).substr(0, 5)),
                        Answer({}));
  }
}

// covers: password-breach-check/check-of-all-saved-passwords#saved-passwords-checked
TEST_F(BreachLeakCheckTest, BulkCheck) {
  AddAnswers(url_loader_factory_, {u"password", u"123456"},
             {u"correct horse battery staple vn 1",
              u"correct horse battery staple vn 2"});
  RecordingDelegate delegate;
  BreachBulkLeakCheck check(&delegate, factory(), kBaseUrl);
  check.CheckCredentials(LeakDetectionInitiator::kBulkSyncedPasswordsCheck,
                         FiveCredentials());
  EXPECT_EQ(check.GetPendingChecksCount(), 5u);
  // Answers arrive over Mojo; wait until every password is checked (times out
  // and fails if the check never finishes).
  ASSERT_TRUE(base::test::RunUntil(
      [&check] { return check.GetPendingChecksCount() == 0u; }));

  EXPECT_THAT(delegate.finished,
              testing::UnorderedElementsAre("a", "b", "c", "d", "e"));
  EXPECT_THAT(delegate.leaked, testing::UnorderedElementsAre("a", "b", "e"));
  EXPECT_TRUE(delegate.errors.empty());
  EXPECT_EQ(check.GetPendingChecksCount(), 0u);
  // One request per distinct prefix, each with only the prefix.
  EXPECT_EQ(url_loader_factory_.total_requests(), 4u);
}

// covers: password-breach-check/service-unreachable#offline-check-from-the-settings
TEST_F(BreachLeakCheckTest, BulkCheckOffline) {
  RecordingDelegate delegate;
  url_loader_factory_.AddResponse(
      GURL(RangeUrl(kPasswordPrefix)), network::mojom::URLResponseHead::New(),
      "", network::URLLoaderCompletionStatus(net::ERR_INTERNET_DISCONNECTED));
  BreachBulkLeakCheck check(&delegate, factory(), kBaseUrl);
  check.CheckCredentials(LeakDetectionInitiator::kBulkSyncedPasswordsCheck,
                         FiveCredentials());
  ASSERT_TRUE(
      base::test::RunUntil([&delegate] { return !delegate.errors.empty(); }));
  ASSERT_EQ(delegate.errors.size(), 1u);
  EXPECT_EQ(delegate.errors[0], LeakDetectionError::kNetworkError);
  // No password is reported, so none is shown as safe.
  EXPECT_TRUE(delegate.finished.empty());
  EXPECT_EQ(check.GetPendingChecksCount(), 0u);
}

}  // namespace
}  // namespace vietbrowser
