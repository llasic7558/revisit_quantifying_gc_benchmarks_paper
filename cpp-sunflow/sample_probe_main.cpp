#define private public
#include "core/renderer/bucket_renderer.hpp"
#undef private

#include "benchmark_scene.hpp"
#include "core/intersection_state.hpp"

#include <cstdlib>
#include <iostream>

namespace {

int clampInt(int value, int minValue, int maxValue) {
    if (value < minValue) {
        return minValue;
    }
    if (value > maxValue) {
        return maxValue;
    }
    return value;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: cpp_sunflow_sample_probe <x> <y>\n";
        return 1;
    }

    const int x = std::atoi(argv[1]);
    const int y = std::atoi(argv[2]);
    constexpr int kResolution = 1024;

    auto renderScene = org::sunflow::benchmark::buildBenchmarkRenderScene(kResolution, 1);
    renderScene.scene.render(renderScene.description.options, nullptr, nullptr);
    org::sunflow::core::renderer::BucketRenderer renderer;
    if (!renderer.prepare(renderScene.description.options,
                          renderScene.scene,
                          kResolution,
                          kResolution)) {
        std::cerr << "renderer prepare failed\n";
        return 2;
    }

    const int px = clampInt(x, 0, kResolution - 1);
    const int py = clampInt(y, 0, kResolution - 1);
    const int displayY = (kResolution - 1) - py;
    const int bx = px / renderer.bucketSize();
    const int by = displayY / renderer.bucketSize();
    auto layout = renderer.sampleLayoutForBucket(bx, by);
    auto samples = renderer.createSamples(layout);
    auto directSamples = renderer.createSamples(layout);

    org::sunflow::core::IntersectionState istate;
    for (int sx = 0; sx < layout.sampleWidth - 1; sx += renderer.maxStepSize()) {
        for (int sy = 0; sy < layout.sampleHeight - 1; sy += renderer.maxStepSize()) {
            renderer.refineSamples(samples, layout.sampleWidth, sx, sy,
                                   renderer.maxStepSize(), renderer.threshold(), istate);
        }
    }

    const int localX = px - layout.x0;
    const int localY = displayY - layout.y0;
    const int fs = renderer.filterSampleRadius();
    const int subPixelSize = renderer.subPixelSize();
    int sampled = 0;
    int interpolated = 0;
    int processed = 0;
    for (int j = -fs, sy = localY * subPixelSize; j <= fs; ++j, ++sy) {
        for (int i = -fs, sx = localX * subPixelSize; i <= fs; ++i, ++sx) {
            const auto& sample = samples[static_cast<std::size_t>(sx + sy * layout.sampleWidth)];
            if (sample.processed()) {
                ++processed;
            }
            if (sample.sampled()) {
                ++sampled;
            } else if (sample.processed()) {
                ++interpolated;
            }
        }
    }

    org::sunflow::core::IntersectionState directIstate;
    for (int j = -fs, sy = localY * subPixelSize; j <= fs; ++j, ++sy) {
        for (int i = -fs, sx = localX * subPixelSize; i <= fs; ++i, ++sx) {
            auto& sample = directSamples[static_cast<std::size_t>(sx + sy * layout.sampleWidth)];
            renderer.computeSubPixel(sample, directIstate);
        }
    }

    std::vector<org::sunflow::image::Color> bucketRGB;
    std::vector<float> bucketAlpha;
    renderer.filterSamplesToBucket(layout, samples, bucketRGB, bucketAlpha);
    const auto& color = bucketRGB[static_cast<std::size_t>(localY * layout.bucketWidth + localX)];

    std::vector<org::sunflow::image::Color> directBucketRGB;
    std::vector<float> directBucketAlpha;
    renderer.filterSamplesToBucket(layout, directSamples, directBucketRGB, directBucketAlpha);
    const auto& directColor =
        directBucketRGB[static_cast<std::size_t>(localY * layout.bucketWidth + localX)];

    std::cout << "pixel (" << px << "," << py << ")\n";
    std::cout << "  bucket: (" << bx << "," << by << ")"
              << " origin=(" << layout.x0 << "," << layout.y0 << ")"
              << " size=" << layout.bucketWidth << "x" << layout.bucketHeight << "\n";
    std::cout << "  subpixel: size=" << subPixelSize
              << " fs=" << fs
              << " sample_grid=" << layout.sampleWidth << "x" << layout.sampleHeight << "\n";
    std::cout << "  contributors: processed=" << processed
              << " sampled=" << sampled
              << " interpolated=" << interpolated << "\n";
    for (int j = -fs, sy = localY * subPixelSize; j <= fs; ++j, ++sy) {
        for (int i = -fs, sx = localX * subPixelSize; i <= fs; ++i, ++sx) {
            const auto& sample = samples[static_cast<std::size_t>(sx + sy * layout.sampleWidth)];
            std::cout << "    local(" << (i >= 0 ? "+" : "") << i
                      << "," << (j >= 0 ? "+" : "") << j
                      << "): sampled=" << (sample.sampled() ? "true" : "false")
                      << " i=" << sample.i
                      << " rx=" << sample.rx
                      << " ry=" << sample.ry
                      << " rgb=(" << sample.c.getR()
                      << "," << sample.c.getG()
                      << "," << sample.c.getB() << ")\n";
        }
    }
    std::cout << "  filtered_result: " << color.getR() << ", "
              << color.getG() << ", " << color.getB() << "\n";
    auto filteredSrgb = color.copy();
    filteredSrgb->toNonLinear();
    std::cout << "  filtered_rgb24: 0x" << std::hex << filteredSrgb->toRGB() << std::dec << "\n";
    std::cout << "  forced_result: " << directColor.getR() << ", "
              << directColor.getG() << ", " << directColor.getB() << "\n";
    auto forcedSrgb = directColor.copy();
    forcedSrgb->toNonLinear();
    std::cout << "  forced_rgb24: 0x" << std::hex << forcedSrgb->toRGB() << std::dec << "\n";

    return 0;
}
