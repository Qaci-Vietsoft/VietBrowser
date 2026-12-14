// The page summary panel's page, chrome://vietbrowser-summary/
// (add-ai-page-summary, design D9).

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_UI_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_UI_H_

#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"

namespace vietbrowser::ai_summary {

inline constexpr char kSummaryHost[] = "vietbrowser-summary";
inline constexpr char kSummaryURL[] = "chrome://vietbrowser-summary/";

class SummaryUI;

// Enabled where the feature can be: a regular profile, with a gateway
// address.
class SummaryUIConfig : public content::DefaultWebUIConfig<SummaryUI> {
 public:
  SummaryUIConfig();

  // content::WebUIConfig:
  bool IsWebUIEnabled(content::BrowserContext* browser_context) override;
};

// Shows the state of the tab's SummaryController. The page shows model text
// with textContent only, and has no links: a source is a button, and the
// browser builds the address it opens (design D7).
class SummaryUI : public content::WebUIController {
 public:
  explicit SummaryUI(content::WebUI* web_ui);
  SummaryUI(const SummaryUI&) = delete;
  SummaryUI& operator=(const SummaryUI&) = delete;
  ~SummaryUI() override;

 private:
  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_SUMMARY_UI_H_
