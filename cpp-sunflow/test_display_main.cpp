#include "core/display/file_display.hpp"
#include "image/bitmap.hpp"
#include "image/color.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

using org::sunflow::core::display::FileDisplay;
using org::sunflow::image::Bitmap;
using org::sunflow::image::Color;

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

}  // namespace

int main() {
    {
        Bitmap bitmap(2, 2, false);
        bitmap.setPixel(0, 0, Color(0.5f, 0.5f, 0.5f));
        require(bitmap.pixels()[0] == 0x00BCBCBCU, "Bitmap stores non-linear RGB");
        Color c = bitmap.getPixel(0, 0);
        require(c.toRGB() == 0x00BCBCBC, "Bitmap returns stored non-HDR RGB color");
        require(bitmap.getPixel(-1, 0).isBlack(), "Bitmap out-of-bounds returns black");
    }

    {
        FileDisplay display(false);
        display.imageBegin(2, 2, 16);
        std::vector<Color> topRow = {
            Color(1.0f, 0.0f, 0.0f),
            Color(0.0f, 1.0f, 0.0f),
        };
        std::vector<float> topAlpha = {0.25f, 0.5f};
        display.imageUpdate(0, 0, 2, 1, topRow, topAlpha);
        const Bitmap* bitmap = display.bitmap();
        require(bitmap != nullptr, "FileDisplay creates bitmap");
        require(bitmap->pixels()[2] == 0x00FF0000U, "FileDisplay flips update row to bitmap bottom");
        require(bitmap->pixels()[3] == 0x0000FF00U, "FileDisplay writes row-major bucket data");
        require(bitmap->getPixel(0, 1).toRGB() == 0x00FF0000U, "FileDisplay ignores update alpha");

        display.imageFill(0, 1, 2, 1, Color(0.0f, 0.0f, 1.0f), 0.25f);
        require(bitmap->pixels()[0] == 0x000000FFU, "FileDisplay flips fill row to bitmap top");
        require(bitmap->pixels()[1] == 0x000000FFU, "FileDisplay fill covers region");
        require(bitmap->getPixel(0, 0).toRGB() == 0x000000FFU, "FileDisplay ignores fill alpha");
        display.imageEnd();
        require(!display.saved(), "FileDisplay benchmark no-save mode");
    }

    return 0;
}
