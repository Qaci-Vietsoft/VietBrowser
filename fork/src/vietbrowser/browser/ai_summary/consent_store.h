// The sites where the user agreed to send pages for summaries and chose to
// remember it (add-ai-page-summary, design D8; spec ai-page-summary, "Consent
// per site, naming the provider").
//
// Consent is kept per schemeful site, the scheme and the registrable domain
// ("https://tin-tuc.test"), so that it covers the site's subdomains. Only
// remembered sites are stored; a one-time agreement lives with the open panel.
// Incognito and guest profiles never show the feature and store nothing.

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_CONSENT_STORE_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_CONSENT_STORE_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ref.h"

class GURL;
class PrefRegistrySimple;
class PrefService;

namespace vietbrowser::ai_summary {

// A list of site keys (ConsentStore::SiteKey()), in the order they were
// remembered. A profile preference, not synced.
inline constexpr char kAllowedSitesPref[] =
    "vietbrowser.ai_summary.allowed_sites";

void RegisterProfilePrefs(PrefRegistrySimple& registry);

class ConsentStore {
 public:
  // `prefs` is a regular profile's preferences, and must outlive this.
  explicit ConsentStore(PrefService& prefs);
  ConsentStore(const ConsentStore&) = delete;
  ConsentStore& operator=(const ConsentStore&) = delete;
  ~ConsentStore();

  // The key consent is stored under for a page at `url`: its schemeful site,
  // e.g. "https://tin-tuc.test" for "https://www.tin-tuc.test/bai-viet".
  // Empty when `url` is not an http or https address.
  static std::string SiteKey(const GURL& url);

  bool IsRemembered(const GURL& url) const;
  // Remembers the site of `url`. Does nothing for an address without a site
  // key, or a site already remembered.
  void Remember(const GURL& url);
  // Forgets a site, given as a key RememberedSites() returned.
  void Forget(std::string_view site_key);
  std::vector<std::string> RememberedSites() const;

 private:
  const raw_ref<PrefService> prefs_;
};

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_CONSENT_STORE_H_
