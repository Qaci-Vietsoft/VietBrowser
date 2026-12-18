// The Health panel and the Health page (add-health-center, design D2):
// - the panel, chrome://vietbrowser-health.top-chrome/, shown in a bubble
//   under the Health button by HealthPanelController;
// - the page, chrome://vietbrowser-health/, opened in a tab from the panel's
//   "Xem chi tiết" ("See details").
// Both are plain WebUI pages with chrome.send, and a Content Security Policy
// with no connections. Chromium registers their configurations through
// fork/patches/0039-health-center-entry-point.patch.

#ifndef VIETBROWSER_BROWSER_HEALTH_HEALTH_UI_H_
#define VIETBROWSER_BROWSER_HEALTH_HEALTH_UI_H_

#include <string_view>

#include "chrome/browser/ui/webui/top_chrome/top_chrome_web_ui_controller.h"
#include "chrome/browser/ui/webui/top_chrome/top_chrome_webui_config.h"
#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"

namespace vietbrowser::health {

// The ".top-chrome" pseudo-domain lets the panel share a renderer with
// Chromium's other toolbar bubbles, as Tab Search does.
inline constexpr char kHealthPanelHost[] = "vietbrowser-health.top-chrome";
inline constexpr char kHealthPanelURL[] =
    "chrome://vietbrowser-health.top-chrome/";
inline constexpr char kHealthPageHost[] = "vietbrowser-health";
inline constexpr char kHealthPageURL[] = "chrome://vietbrowser-health/";

class HealthPanelUI;
class HealthPageUI;

// Not preloaded (design D2): no renderer exists until the first press.
class HealthPanelUIConfig : public DefaultTopChromeWebUIConfig<HealthPanelUI> {
 public:
  HealthPanelUIConfig();

  // content::WebUIConfig:
  bool IsWebUIEnabled(content::BrowserContext* browser_context) override;
  // TopChromeWebUIConfig:
  bool ShouldAutoResizeHost() override;
};

// The panel. The bubble stays hidden until the page has drawn itself and
// asks to be shown ("showUI"), so that it never opens empty.
class HealthPanelUI : public TopChromeWebUIController {
 public:
  explicit HealthPanelUI(content::WebUI* web_ui);
  HealthPanelUI(const HealthPanelUI&) = delete;
  HealthPanelUI& operator=(const HealthPanelUI&) = delete;
  ~HealthPanelUI() override;

  // The name Chromium's top-chrome code gives this WebUI.
  static constexpr std::string_view GetWebUIName() {
    return "VietBrowserHealth";
  }

 private:
  WEB_UI_CONTROLLER_TYPE_DECL();
};

class HealthPageUIConfig : public content::DefaultWebUIConfig<HealthPageUI> {
 public:
  HealthPageUIConfig();

  // content::WebUIConfig:
  bool IsWebUIEnabled(content::BrowserContext* browser_context) override;
};

// The full page (design D5, "Page").
class HealthPageUI : public content::WebUIController {
 public:
  explicit HealthPageUI(content::WebUI* web_ui);
  HealthPageUI(const HealthPageUI&) = delete;
  HealthPageUI& operator=(const HealthPageUI&) = delete;
  ~HealthPageUI() override;

 private:
  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace vietbrowser::health

#endif  // VIETBROWSER_BROWSER_HEALTH_HEALTH_UI_H_
