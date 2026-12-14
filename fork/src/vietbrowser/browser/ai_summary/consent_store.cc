// The sites remembered for page summaries (add-ai-page-summary, design D8).
// See consent_store.h.

#include "vietbrowser/browser/ai_summary/consent_store.h"

#include "base/values.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "net/base/schemeful_site.h"
#include "url/gurl.h"

namespace vietbrowser::ai_summary {

void RegisterProfilePrefs(PrefRegistrySimple& registry) {
  registry.RegisterListPref(kAllowedSitesPref);
}

ConsentStore::ConsentStore(PrefService& prefs) : prefs_(prefs) {}

ConsentStore::~ConsentStore() = default;

// static
std::string ConsentStore::SiteKey(const GURL& url) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || !url.has_host()) {
    return std::string();
  }
  return net::SchemefulSite(url).Serialize();
}

bool ConsentStore::IsRemembered(const GURL& url) const {
  const std::string key = SiteKey(url);
  return !key.empty() && prefs_->GetList(kAllowedSitesPref).contains(key);
}

void ConsentStore::Remember(const GURL& url) {
  const std::string key = SiteKey(url);
  if (key.empty() || IsRemembered(url)) {
    return;
  }
  ScopedListPrefUpdate update(&*prefs_, kAllowedSitesPref);
  update->Append(key);
}

void ConsentStore::Forget(std::string_view site_key) {
  ScopedListPrefUpdate update(&*prefs_, kAllowedSitesPref);
  update->EraseValue(base::Value(site_key));
}

std::vector<std::string> ConsentStore::RememberedSites() const {
  std::vector<std::string> sites;
  for (const base::Value& site : prefs_->GetList(kAllowedSitesPref)) {
    if (const std::string* key = site.GetIfString()) {
      sites.push_back(*key);
    }
  }
  return sites;
}

}  // namespace vietbrowser::ai_summary
