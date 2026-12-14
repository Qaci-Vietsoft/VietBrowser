// Where the browser finds the model gateway for page summaries
// (add-ai-page-summary, design D10).

#ifndef VIETBROWSER_BROWSER_AI_SUMMARY_CONFIG_H_
#define VIETBROWSER_BROWSER_AI_SUMMARY_CONFIG_H_

#include <string_view>

#include "url/gurl.h"

namespace vietbrowser::ai_summary {

namespace switches {

// Development builds only: replaces the build setting
// vietbrowser_ai_gateway_url, for the development gateway
// (docs/development/ai-gateway.md) and the tests' fake gateways. Release
// builds ignore it.
inline constexpr char kAiGatewayUrl[] = "vietbrowser-ai-gateway-url";

}  // namespace switches

// The gateway's address from the build setting, or in a development build
// from the switch when it is given. An empty GURL when none is configured, or
// when the address is not usable: only http and https addresses with a host
// are accepted, and only https in a release build.
GURL GatewayUrl();

// `url` as a gateway address: without a query or a fragment, and with a path
// that ends with one slash, e.g. "http://127.0.0.1:8766/". An empty GURL when
// it is not usable, as for GatewayUrl(). Exposed for tests.
GURL GatewayUrlFrom(std::string_view url, bool release_build);

// The address of an endpoint of the gateway at `gateway`, a value of
// GatewayUrl(): `path` is relative, e.g. "v1/info".
GURL GatewayEndpoint(const GURL& gateway, std::string_view path);

}  // namespace vietbrowser::ai_summary

#endif  // VIETBROWSER_BROWSER_AI_SUMMARY_CONFIG_H_
