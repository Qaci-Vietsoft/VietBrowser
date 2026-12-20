// Pictures of the browser's views for review, taken by browser tests with
// pixel output on (InProcessBrowserTest::EnablePixelOutput()) and saved when
// the run has --vb-capture-dir=<folder>, and the contrast of the text drawn
// in them. Used by the AI panel's and the AI agent's capture tests.

#ifndef VIETBROWSER_TEST_VIEW_CAPTURE_H_
#define VIETBROWSER_TEST_VIEW_CAPTURE_H_

#include <string>
#include <string_view>
#include <vector>

#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkRect.h"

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

// The highest contrast between a pixel of `area` and its most common colour,
// its background: for an area that holds text, the contrast of the text's
// own colour, as the cores of its letters are drawn in it.
double TextContrast(const SkBitmap& pixels, const SkIRect& area);

// The visible text of `root` drawn below `minimum` against its background in
// `pixels`, a capture of `captured` at `scale` pixels per point: every label
// (buttons' and checkboxes' included) and every combobox's selected item,
// each with its contrast. Empty when all of it meets `minimum`.
std::vector<std::string> LowContrastText(const SkBitmap& pixels,
                                         views::View& captured,
                                         views::View& root,
                                         float scale,
                                         double minimum);

}  // namespace vietbrowser::test

#endif  // VIETBROWSER_TEST_VIEW_CAPTURE_H_
