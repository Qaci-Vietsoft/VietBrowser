#include "vietbrowser/test/view_capture.h"

#include <algorithm>
#include <map>
#include <optional>
#include <vector>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/location.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/test/test_future.h"
#include "base/threading/thread_restrictions.h"
#include "base/time/time.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/models/combobox_model.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/image/image.h"
#include "ui/snapshot/snapshot_aura.h"
#include "ui/views/controls/combobox/combobox.h"
#include "ui/views/controls/label.h"
#include "ui/views/view.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace vietbrowser::test {

SkBitmap CaptureView(BrowserView& browser_view, views::View& view) {
  const gfx::Rect bounds = view.ConvertRectToWidget(view.GetLocalBounds());
  for (int attempt = 0; attempt < 50; ++attempt) {
    base::test::TestFuture<gfx::Image> future;
    ui::GrabWindowSnapshotAura(browser_view.GetWidget()->GetNativeView(),
                               bounds, future.GetCallback());
    const gfx::Image image = future.Take();
    if (!image.IsEmpty() && !image.Size().IsEmpty()) {
      SkBitmap bitmap = image.AsBitmap();
      if (SkColorGetA(bitmap.getColor(bitmap.width() / 2,
                                      bitmap.height() / 2)) == SK_AlphaOPAQUE) {
        return bitmap;
      }
    }
    base::RunLoop run_loop;
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), base::Milliseconds(100));
    run_loop.Run();
  }
  return SkBitmap();
}

void SaveCapture(const SkBitmap& pixels, std::string_view name) {
  const base::FilePath folder =
      base::CommandLine::ForCurrentProcess()->GetSwitchValuePath(
          "vb-capture-dir");
  if (folder.empty()) {
    return;
  }
  base::ScopedAllowBlockingForTesting allow_blocking;
  ASSERT_TRUE(base::CreateDirectory(folder));
  std::optional<std::vector<uint8_t>> png =
      gfx::PNGCodec::EncodeBGRASkBitmap(pixels,
                                        /*discard_transparency=*/true);
  ASSERT_TRUE(png.has_value());
  ASSERT_TRUE(
      base::WriteFile(folder.AppendASCII(base::StrCat({name, ".png"})), *png));
}

double TextContrast(const SkBitmap& pixels, const SkIRect& area) {
  std::map<SkColor, int> counts;
  for (int y = area.top(); y < area.bottom(); ++y) {
    for (int x = area.left(); x < area.right(); ++x) {
      ++counts[pixels.getColor(x, y)];
    }
  }
  if (counts.empty()) {
    return 0;
  }
  const SkColor background =
      std::max_element(counts.begin(), counts.end(), [](auto& a, auto& b) {
        return a.second < b.second;
      })->first;
  double highest = 1;
  for (const auto& [colour, count] : counts) {
    highest = std::max(highest, static_cast<double>(color_utils::GetContrastRatio(
                                    colour, background)));
  }
  return highest;
}

std::vector<std::string> LowContrastText(const SkBitmap& pixels,
                                         views::View& captured,
                                         views::View& root,
                                         float scale,
                                         double minimum) {
  std::vector<std::string> low;
  std::vector<views::View*> views = {&root};
  while (!views.empty()) {
    views::View* view = views.back();
    views.pop_back();
    if (!view->GetVisible()) {
      continue;
    }
    for (views::View* child : view->children()) {
      views.push_back(child);
    }
    std::u16string text;
    if (auto* label = views::AsViewClass<views::Label>(view)) {
      text = std::u16string(label->GetText());
    } else if (auto* menu = views::AsViewClass<views::Combobox>(view)) {
      text = menu->GetModel()->GetItemAt(menu->GetSelectedIndex().value_or(0));
    } else {
      continue;
    }
    if (text.empty() || view->size().IsEmpty()) {
      continue;
    }
    gfx::Point origin;
    views::View::ConvertPointToTarget(view, &captured, &origin);
    const SkIRect area = SkIRect::MakeXYWH(
        static_cast<int>(origin.x() * scale),
        static_cast<int>(origin.y() * scale),
        static_cast<int>(view->width() * scale),
        static_cast<int>(view->height() * scale));
    if (area.right() > pixels.width() || area.bottom() > pixels.height()) {
      low.push_back(base::UTF16ToUTF8(text) + ": outside the capture");
      continue;
    }
    const double contrast = TextContrast(pixels, area);
    if (contrast < minimum) {
      low.push_back(base::StringPrintf("%s: %.2f:1",
                                       base::UTF16ToUTF8(text).c_str(),
                                       contrast));
    }
  }
  return low;
}

}  // namespace vietbrowser::test
