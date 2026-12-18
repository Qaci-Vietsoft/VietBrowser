#include "vietbrowser/test/view_capture.h"

#include <optional>
#include <vector>

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/location.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/task/sequenced_task_runner.h"
#include "base/test/test_future.h"
#include "base/threading/thread_restrictions.h"
#include "base/time/time.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/image/image.h"
#include "ui/snapshot/snapshot_aura.h"
#include "ui/views/view.h"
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

}  // namespace vietbrowser::test
