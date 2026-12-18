// Pictures of the browser's views for review, taken by browser tests with
// pixel output on (InProcessBrowserTest::EnablePixelOutput()) and saved when
// the run has --vb-capture-dir=<folder>. Used by the AI panel's and the AI
// agent's capture tests.

#ifndef VIETBROWSER_TEST_VIEW_CAPTURE_H_
#define VIETBROWSER_TEST_VIEW_CAPTURE_H_

#include <string_view>

#include "third_party/skia/include/core/SkBitmap.h"

class BrowserView;

namespace views {
class View;
}  // namespace views

namespace vietbrowser::test {

// The pixels of `view`, once the compositor has drawn them in
// `browser_view`'s window; empty when nothing was drawn within 5 seconds.
SkBitmap CaptureView(BrowserView& browser_view, views::View& view);

// Saves `pixels` as <folder>/<name>.png when the run was given
// --vb-capture-dir=<folder>; does nothing otherwise.
void SaveCapture(const SkBitmap& pixels, std::string_view name);

}  // namespace vietbrowser::test

#endif  // VIETBROWSER_TEST_VIEW_CAPTURE_H_
