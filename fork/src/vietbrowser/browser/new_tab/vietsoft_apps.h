// The VietSoft apps on VietBrowser's new-tab page (change add-new-tab-page,
// design D5): one list, in the order the tiles appear. An app's tile links to
// its address once the address is filled in; until then it says "Coming soon".

#ifndef VIETBROWSER_BROWSER_NEW_TAB_VIETSOFT_APPS_H_
#define VIETBROWSER_BROWSER_NEW_TAB_VIETSOFT_APPS_H_

#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_span.h"

namespace vietbrowser {

struct VietSoftApp {
  // Identifies the tile in the page (data-app) and in tests.
  std::string_view id;
  // The product name, the same in every language.
  std::string_view name;
  // The logo's file name under the page's generated/logos/ folder.
  std::string_view logo;
  // The app's address; empty while the app has none. Only an HTTPS address
  // makes the tile a link (see IsUsableAppAddress).
  std::string_view address;
};

// The apps, in tile order.
base::span<const VietSoftApp> VietSoftApps();

// Whether `address` may be a tile's link: a valid HTTPS URL.
bool IsUsableAppAddress(std::string_view address);

// Replaces the list for the lifetime of the object, for tests.
class ScopedVietSoftAppsForTesting {
 public:
  explicit ScopedVietSoftAppsForTesting(std::vector<VietSoftApp> apps);
  ScopedVietSoftAppsForTesting(const ScopedVietSoftAppsForTesting&) = delete;
  ScopedVietSoftAppsForTesting& operator=(const ScopedVietSoftAppsForTesting&) = delete;
  ~ScopedVietSoftAppsForTesting();

 private:
  std::vector<VietSoftApp> apps_;
  base::raw_span<const VietSoftApp> previous_;
};

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_NEW_TAB_VIETSOFT_APPS_H_
