#ifndef CPP_SUNFLOW_BENCHMARK_VALIDATION_HPP
#define CPP_SUNFLOW_BENCHMARK_VALIDATION_HPP

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace org { namespace sunflow { namespace benchmark {

struct PixelDelta {
    int x = -1;
    int y = -1;
    int diff = 0;
    std::uint32_t validation_rgb = 0;
    std::uint32_t reference_rgb = 0;
};

struct ValidationResult {
    long long diff = 0;
    bool passed = false;
    int differing_pixels = 0;
    int max_pixel_diff = 0;
    int max_pixel_x = -1;
    int max_pixel_y = -1;
    int min_diff_x = -1;
    int min_diff_y = -1;
    int max_diff_x = -1;
    int max_diff_y = -1;
    long long signed_red_diff = 0;
    long long signed_green_diff = 0;
    long long signed_blue_diff = 0;
    std::array<long long, 4> region_diff = {{0, 0, 0, 0}};
    std::array<int, 4> region_differing_pixels = {{0, 0, 0, 0}};
    std::array<PixelDelta, 5> largest_pixel_deltas = {};
};

struct ImageData {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> argb;

    bool valid() const;
};

ImageData load_png_argb(const std::string& filename);
ImageData load_png_argb_from_zip_entry(const std::string& zip_filename,
                                       const std::string& entry_name);

// Mirrors org.sunflow.Benchmark.kernelEnd(): compare RGB channels only and
// pass when total absolute channel difference is <= errorThreshold.
ValidationResult validate_rgb(const std::vector<std::uint32_t>& validation,
                              const std::vector<std::uint32_t>& reference,
                              int error_threshold,
                              int width = 0,
                              int height = 0);

// Mirrors Benchmark's reference PNG load orientation:
// referenceImage[i] = bi.getRGB(x, resolution - 1 - y)
std::vector<std::uint32_t> flip_rows_argb(const std::vector<std::uint32_t>& argb,
                                          int width,
                                          int height);

}}}  // namespace org::sunflow::benchmark

#endif
