// Browser tests of VietBrowser's application icon in a Linux build.

#include <string>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "base/strings/stringprintf.h"
#include "base/threading/thread_restrictions.h"
#include "build/build_config.h"
#include "chrome/grit/theme_resources.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"

namespace vietbrowser {
namespace {

// Returns a description of the first pixel that differs, or "" if the two
// bitmaps are the same.
std::string FirstDifference(const SkBitmap& shown, const SkBitmap& expected) {
  if (shown.width() != expected.width() ||
      shown.height() != expected.height()) {
    return base::StringPrintf("size %dx%d, expected %dx%d", shown.width(),
                              shown.height(), expected.width(),
                              expected.height());
  }
  for (int y = 0; y < shown.height(); ++y) {
    for (int x = 0; x < shown.width(); ++x) {
      if (shown.getColor(x, y) != expected.getColor(x, y)) {
        return base::StringPrintf("pixel (%d, %d) is %08X, expected %08X", x,
                                  y, shown.getColor(x, y),
                                  expected.getColor(x, y));
      }
    }
  }
  return std::string();
}

using BrandTest = InProcessBrowserTest;

// covers: visual-identity/application-icon-from-the-design-source#icon-in-the-linux-build
// The product logos the browser loads from its resource packs are the files
// brand.py generated from the design source (the checkout copies, which
// verify.py brand compares with fork/branding), at 100% and 200%.
IN_PROC_BROWSER_TEST_F(BrandTest, ProductLogosAreTheGeneratedFiles) {
  base::ScopedAllowBlockingForTesting allow_blocking;
  base::FilePath src;
  ASSERT_TRUE(base::PathService::Get(base::DIR_SRC_TEST_DATA_ROOT, &src));

  struct Logo {
    int id;
    int size;
    // The file theme_resources.grd names, under default_<scale>_percent/.
    const char* file;
    // Whether Chromium's layout has a 200% file for it.
    bool has_200_percent;
  };
  const Logo kLogos[] = {
#if BUILDFLAG(IS_LINUX)
      // On Linux the 16 px logo is linux/product_logo_16.png. Chromium has
      // no 200% copy of it, so at 2x the browser scales the 100% file.
      {IDR_PRODUCT_LOGO_16, 16, "vietbrowser/linux/product_logo_16.png", false},
#else
      {IDR_PRODUCT_LOGO_16, 16, "vietbrowser/product_logo_16.png", true},
#endif
      {IDR_PRODUCT_LOGO_32, 32, "vietbrowser/product_logo_32.png", true},
  };

  for (const Logo& logo : kLogos) {
    const gfx::ImageSkia* shown =
        ui::ResourceBundle::GetSharedInstance().GetImageSkiaNamed(logo.id);
    ASSERT_TRUE(shown) << logo.file;
    for (float scale : {1.0f, 2.0f}) {
      const bool double_size = scale == 2.0f;
      const std::string path = base::StringPrintf(
          "chrome/app/theme/%s/%s",
          double_size ? "default_200_percent" : "default_100_percent",
          logo.file);
      SCOPED_TRACE(path);
      const gfx::ImageSkiaRep& rep = shown->GetRepresentation(scale);
      EXPECT_EQ(rep.scale(), scale);
      if (double_size && !logo.has_200_percent) {
        EXPECT_EQ(rep.GetBitmap().width(), logo.size * 2);
        continue;
      }
      std::string bytes;
      ASSERT_TRUE(base::ReadFileToString(src.AppendASCII(path), &bytes));
      SkBitmap expected = gfx::PNGCodec::Decode(base::as_byte_span(bytes));
      ASSERT_FALSE(expected.isNull());
      EXPECT_EQ(FirstDifference(rep.GetBitmap(), expected), "");
    }
  }
}

}  // namespace
}  // namespace vietbrowser
