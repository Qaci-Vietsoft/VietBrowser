#include "vietbrowser/browser/new_tab/vietsoft_apps.h"

#include <utility>

#include "url/gurl.h"
#include "url/url_constants.h"

namespace vietbrowser {

namespace {

// The six apps of the owner's screenshot (2026-12-10), in its order. None has
// an address yet: the design pack says they are coming soon. Fill in an
// address here when an app launches (HTTPS only). The Store's logo is the
// VietSoft mark, as on the screenshot's Store tab (design open question 2).
constexpr VietSoftApp kApps[] = {
    {"store", "Store", "vietsoft-mark.svg", ""},
    {"vietmail", "VietMail", "VietMail.svg", ""},
    {"vietcalendar", "VietCalendar", "VietCalendar.svg", ""},
    {"vietword", "VietWord", "VietWord.svg", ""},
    {"vietcell", "VietCell", "VietCell.svg", ""},
    {"vietnotion", "VietNotion", "VietNotion.svg", ""},
};

base::span<const VietSoftApp>& CurrentApps() {
  static base::span<const VietSoftApp> apps = kApps;
  return apps;
}

}  // namespace

base::span<const VietSoftApp> VietSoftApps() {
  return CurrentApps();
}

bool IsUsableAppAddress(std::string_view address) {
  if (address.empty()) {
    return false;
  }
  const GURL url(address);
  return url.is_valid() && url.SchemeIs(url::kHttpsScheme) && url.has_host();
}

ScopedVietSoftAppsForTesting::ScopedVietSoftAppsForTesting(
    std::vector<VietSoftApp> apps)
    : apps_(std::move(apps)), previous_(CurrentApps()) {
  CurrentApps() = apps_;
}

ScopedVietSoftAppsForTesting::~ScopedVietSoftAppsForTesting() {
  CurrentApps() = previous_;
}

}  // namespace vietbrowser
