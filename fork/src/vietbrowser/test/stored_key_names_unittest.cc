// Stored-login protection: VietBrowser keeps its encryption key under its own
// names in the operating system's secret store, not the names every Chromium
// build shares (patch 0019; add-scam-and-login-protection, design D5, task
// 7.1). These tests check the names a non-Google-branded build uses. Whether
// the Keychain then behaves as the spec says is task 7.5, on a Mac.

#include <string>

#include "build/branding_buildflags.h"
#include "build/build_config.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(IS_LINUX)
#include "components/os_crypt/async/browser/freedesktop_secret_key_provider.h"
#endif
#if BUILDFLAG(IS_MAC)
#include "components/os_crypt/common/keychain_password_mac.h"
#endif

#if !BUILDFLAG(GOOGLE_CHROME_BRANDING)

#if BUILDFLAG(IS_LINUX)
namespace os_crypt_async {

// The libsecret and KWallet names (patch 0019 makes this test a friend of
// FreedesktopSecretKeyProvider, whose names are private).
TEST(VietBrowserStoredKeyNamesTest, LinuxSecretStoreNames) {
  EXPECT_STREQ(FreedesktopSecretKeyProvider::kKeyName,
               "VietBrowser Safe Storage");
  EXPECT_STREQ(FreedesktopSecretKeyProvider::kKWalletFolder,
               "VietBrowser Keys");
  EXPECT_STREQ(FreedesktopSecretKeyProvider::kAppName, "vietbrowser");
}

}  // namespace os_crypt_async
#endif  // BUILDFLAG(IS_LINUX)

#if BUILDFLAG(IS_MAC)
// covers: stored-login-protection/keychain-item-under-vietbrowsers-name-on-macos#keychain-item-name
// (the names only; the Keychain itself is checked on a Mac in task 7.5)
TEST(VietBrowserStoredKeyNamesTest, KeychainNames) {
  EXPECT_EQ(std::string(KeychainPassword::GetServiceName()),
            "VietBrowser Safe Storage");
  EXPECT_EQ(std::string(KeychainPassword::GetAccountName()), "VietBrowser");
}
#endif  // BUILDFLAG(IS_MAC)

#endif  // !BUILDFLAG(GOOGLE_CHROME_BRANDING)
