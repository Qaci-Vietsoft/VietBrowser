// Where "Summarize page" is offered (add-ai-page-summary, design D10; spec
// ai-page-summary, "Shown as unavailable without a gateway" and "Not offered
// where the page may be private").

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_AVAILABILITY_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_AVAILABILITY_H_

class Profile;

namespace content {
class WebContents;
}

namespace vietbrowser::ai_summary {

// Why the feature is unavailable, or kAvailable. The panel says why.
enum class Availability {
  kAvailable,
  // No gateway address in the build, and no development switch.
  kNoGateway,
  // An incognito or guest window, or any other profile that is not a regular
  // one.
  kNotRegularProfile,
  // Not an http or https page: chrome://, file:, data: and the like.
  kNotWebPage,
  // A network error page or a security warning page.
  kErrorOrWarningPage,
  // The page shows a password field (found by the extraction, page_text.h).
  kPasswordField,
};

// For the settings section and the menus: a gateway is configured and
// `profile` is a regular profile.
Availability AvailabilityForProfile(const Profile& profile);

// For the menus and the panel: AvailabilityForProfile() for the tab's
// profile, and the page now shown in the tab. The password check needs the
// page's text and is made when the panel reads it.
Availability AvailabilityForPage(content::WebContents& web_contents);

// The same checks without the gateway's: the tab's profile is a regular one
// and its page may be read. The Tiện ích AI panel's quick actions use them
// (add-ai-side-panel, design D6), as they send the page to a provider the
// user chose rather than through the gateway.
Availability AvailabilityForPageWithoutGateway(
    content::WebContents& web_contents);

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_AVAILABILITY_H_
