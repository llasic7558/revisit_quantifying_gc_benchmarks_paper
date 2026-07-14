#include "benchmark_validation.hpp"
#include "image/bitmap.hpp"
#include "image/color.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

using org::sunflow::benchmark::flip_rows_argb;
using org::sunflow::benchmark::load_png_argb;
using org::sunflow::benchmark::validate_rgb;
using org::sunflow::image::Bitmap;
using org::sunflow::image::Color;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

int main() {
    {
        std::vector<std::uint32_t> reference = {0x00112233, 0x00abcdef};
        std::vector<std::uint32_t> validation = reference;
        auto result = validate_rgb(validation, reference, 0, 2, 1);
        require(result.diff == 0, "identical image diff");
        require(result.passed, "identical image pass");
        require(result.differing_pixels == 0, "identical image differing pixels");
        require(result.min_diff_x == -1 && result.max_diff_x == -1, "identical image diff bounds");
    }

    {
        std::vector<std::uint32_t> reference = {0x00000000};
        std::vector<std::uint32_t> validation = {0x00010203};
        auto result = validate_rgb(validation, reference, 6, 1, 1);
        require(result.diff == 6, "threshold image diff");
        require(result.passed, "threshold inclusive pass");
        require(result.differing_pixels == 1, "threshold differing pixel count");
        require(result.max_pixel_diff == 6, "threshold max pixel diff");
        require(result.max_pixel_x == 0 && result.max_pixel_y == 0, "threshold max pixel coords");
        require(result.region_diff[3] == 6, "threshold quadrant diff");

        result = validate_rgb(validation, reference, 5, 1, 1);
        require(result.diff == 6, "failing image diff");
        require(!result.passed, "over-threshold failure");
    }

    {
        std::vector<std::uint32_t> reference = {
            0x00000000, 0x00000000,
            0x00000000, 0x00000000,
        };
        std::vector<std::uint32_t> validation = {
            0x00000000, 0x00010203,
            0x00000000, 0x00090909,
        };
        auto result = validate_rgb(validation, reference, 32, 2, 2);
        require(result.diff == 33, "multi-pixel diff total");
        require(result.differing_pixels == 2, "multi-pixel differing count");
        require(result.max_pixel_diff == 27, "multi-pixel max diff");
        require(result.max_pixel_x == 1 && result.max_pixel_y == 1, "multi-pixel max coords");
        require(result.min_diff_x == 1 && result.max_diff_x == 1, "multi-pixel x bounds");
        require(result.min_diff_y == 0 && result.max_diff_y == 1, "multi-pixel y bounds");
        require(result.region_diff[1] == 6 && result.region_differing_pixels[1] == 1,
                "top-right region diff");
        require(result.region_diff[3] == 27 && result.region_differing_pixels[3] == 1,
                "bottom-right region diff");
        require(result.largest_pixel_deltas[0].x == 1 &&
                result.largest_pixel_deltas[0].y == 1 &&
                result.largest_pixel_deltas[0].diff == 27,
                "largest hotspot first");
        require(result.largest_pixel_deltas[1].x == 1 &&
                result.largest_pixel_deltas[1].y == 0 &&
                result.largest_pixel_deltas[1].diff == 6,
                "largest hotspot second");
    }

    {
        std::vector<std::uint32_t> png_order = {
            0x00000001, 0x00000002,
            0x00000003, 0x00000004,
        };
        std::vector<std::uint32_t> expected_java_reference_order = {
            0x00000003, 0x00000004,
            0x00000001, 0x00000002,
        };
        require(flip_rows_argb(png_order, 2, 2) == expected_java_reference_order,
                "Java reference row flip");
    }

    {
        std::vector<std::uint32_t> a = {0x00000000};
        std::vector<std::uint32_t> b = {0x00000000, 0x00000000};
        auto result = validate_rgb(a, b, 0, 1, 1);
        require(result.diff == -1, "size mismatch diff sentinel");
        require(!result.passed, "size mismatch failure");
        require(flip_rows_argb(a, 2, 2).empty(), "invalid flip dimensions");
    }

    {
        Bitmap bitmap(2, 2, false);
        bitmap.setPixel(0, 0, Color(1.0f, 0.0f, 0.0f));
        bitmap.setPixel(1, 0, Color(0.0f, 1.0f, 0.0f));
        bitmap.setPixel(0, 1, Color(0.0f, 0.0f, 1.0f));
        bitmap.setPixel(1, 1, Color(1.0f, 1.0f, 1.0f));
        require(bitmap.save("test_benchmark_validation.png"), "PNG save");

        auto image = load_png_argb("test_benchmark_validation.png");
        require(image.valid(), "PNG load");
        require(image.width == 2 && image.height == 2, "PNG dimensions");
        require(image.argb[0] == 0xFFFF0000U, "PNG first pixel");
        require(image.argb[1] == 0xFF00FF00U, "PNG second pixel");
        require(image.argb[2] == 0xFF0000FFU, "PNG third pixel");
        require(image.argb[3] == 0xFFFFFFFFU, "PNG fourth pixel");
    }

    return 0;
}
