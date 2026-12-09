#ifndef VIETBROWSER_BROWSER_ABOUT_ABOUT_VERSION_H_
#define VIETBROWSER_BROWSER_ABOUT_ABOUT_VERSION_H_

#include <string>

namespace vietbrowser {

// The version line of the about page, in the interface language, e.g.
// "Version 0.1.0 (development build), based on Chromium 156.0.8078.149
// (64-bit)". |processor_variation| is Chromium's "(64-bit)" text.
std::u16string GetAboutPageVersionText(const std::u16string& processor_variation);

}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_ABOUT_ABOUT_VERSION_H_
