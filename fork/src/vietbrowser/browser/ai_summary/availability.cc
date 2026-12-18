// Where "Summarize page" is offered (add-ai-page-summary, design D10). See
// availability.h.

#include "vietbrowser/browser/ai_summary/availability.h"

#include "chrome/browser/profiles/profile.h"
#include "components/security_interstitials/content/security_interstitial_tab_helper.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_summary/config.h"

namespace vietbrowser::ai_summary {

Availability AvailabilityForProfile(const Profile& profile) {
  if (!GatewayUrl().is_valid()) {
    return Availability::kNoGateway;
  }
  if (!profile.IsRegularProfile()) {
    return Availability::kNotRegularProfile;
  }
  return Availability::kAvailable;
}

Availability AvailabilityForPage(content::WebContents& web_contents) {
  const Availability for_profile = AvailabilityForProfile(
      *Profile::FromBrowserContext(web_contents.GetBrowserContext()));
  if (for_profile != Availability::kAvailable) {
    return for_profile;
  }
  return AvailabilityForPageWithoutGateway(web_contents);
}

Availability AvailabilityForPageWithoutGateway(
    content::WebContents& web_contents) {
  if (!Profile::FromBrowserContext(web_contents.GetBrowserContext())
           ->IsRegularProfile()) {
    return Availability::kNotRegularProfile;
  }
  if (!web_contents.GetLastCommittedURL().SchemeIsHTTPOrHTTPS()) {
    return Availability::kNotWebPage;
  }
  // Security warnings are committed as error pages; the tab helper also
  // knows the ones shown over a page.
  const auto* interstitials =
      security_interstitials::SecurityInterstitialTabHelper::FromWebContents(
          &web_contents);
  if (web_contents.GetPrimaryMainFrame()->IsErrorDocument() ||
      (interstitials && interstitials->IsDisplayingInterstitial())) {
    return Availability::kErrorOrWarningPage;
  }
  return Availability::kAvailable;
}

}  // namespace vietbrowser::ai_summary
