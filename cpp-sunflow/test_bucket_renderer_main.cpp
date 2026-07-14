#include "core/renderer/bucket_renderer.hpp"
#include "core/camera/pinhole_lens.hpp"
#include "core/display.hpp"
#include "render_object_map.hpp"

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

using org::sunflow::core::Display;
using org::sunflow::core::Options;
using org::sunflow::core::Scene;
using org::sunflow::core::renderer::BucketRenderer;

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

class RecordingDisplay final : public Display {
public:
    struct Rect {
        int x;
        int y;
        int w;
        int h;
    };

    void imageBegin(int width, int height, int bucketSize) override {
        beginWidth = width;
        beginHeight = height;
        beginBucketSize = bucketSize;
        ++beginCount;
    }

    void imagePrepare(int x, int y, int width, int height, int id) override {
        (void) id;
        std::lock_guard<std::mutex> lock(mutex);
        prepared.push_back({x, y, width, height});
    }

    void imageUpdate(int x, int y, int width, int height,
                     const std::vector<org::sunflow::image::Color>& data,
                     const std::vector<float>& alpha) override {
        std::lock_guard<std::mutex> lock(mutex);
        updated.push_back({x, y, width, height});
        require(data.size() == static_cast<std::size_t>(width * height), "bucket update data size");
        require(alpha.size() == data.size(), "bucket alpha size");
        for (float value : alpha) {
            require(value == 1.0f, "BucketRenderer writes opaque alpha");
        }
        for (const auto& color : data) {
            require(color.isBlack(), "BucketRenderer scaffold writes black placeholders");
        }
    }

    void imageFill(int x, int y, int width, int height,
                   const org::sunflow::image::Color& c,
                   float alpha) override {
        (void) x;
        (void) y;
        (void) width;
        (void) height;
        (void) c;
        (void) alpha;
    }

    void imageEnd() override {
        ++endCount;
    }

    int beginCount = 0;
    int endCount = 0;
    int beginWidth = 0;
    int beginHeight = 0;
    int beginBucketSize = 0;
    std::vector<Rect> prepared;
    std::vector<Rect> updated;
    std::mutex mutex;
};

}  // namespace

int main() {
    Scene scene;
    scene.setCamera(std::make_shared<org::sunflow::core::Camera>(
        std::make_shared<org::sunflow::core::camera::PinholeLens>()));

    Options options;
    options.addInteger("bucket.size", 1);
    options.addString("bucket.order", "hilbert");
    options.addInteger("aa.min", -10);
    options.addInteger("aa.max", 10);
    options.addInteger("aa.samples", 999);
    options.addBoolean("aa.jitter", true);
    options.addFloat("aa.contrast", 2.0f);
    options.addString("filter", "triangle");

    BucketRenderer renderer;
    require(renderer.prepare(options, scene, 33, 17), "BucketRenderer prepare");
    require(renderer.imageWidth() == 33 && renderer.imageHeight() == 17, "image dimensions");
    require(renderer.bucketSize() == 16, "bucket size lower clamp");
    require(renderer.numBucketsX() == 3 && renderer.numBucketsY() == 2, "bucket grid");
    require(renderer.bucketCoords().size() == 12, "bucket sequence length");
    require(renderer.minAADepth() == -4, "min AA clamp");
    require(renderer.maxAADepth() == 5, "max AA clamp");
    require(renderer.superSampling() == 256, "super sampling clamp");
    require(renderer.subPixelSize() == 32, "subpixel size");
    require(renderer.minStepSize() == 1, "min step size");
    require(renderer.maxStepSize() == 512, "max step size");
    require(renderer.useJitter(), "jitter enabled");
    require(!renderer.progressEnabled(), "progress disabled by default");
    require(renderer.filterName() == "triangle", "triangle filter selected");
    require(renderer.filterSampleRadius() == 16, "triangle filter radius");
    require(renderer.sigma().size() == static_cast<std::size_t>(32 << 7), "sigma table size");

    Options renderOptions;
    renderOptions.addInteger("bucket.size", 16);
    renderOptions.addInteger("aa.min", 0);
    renderOptions.addInteger("aa.max", 0);
    renderOptions.addString("filter", "box");
    BucketRenderer renderRenderer;
    require(renderRenderer.prepare(renderOptions, scene, 33, 17), "render renderer prepare");

    RecordingDisplay display;
    renderRenderer.render(display);
    require(display.beginCount == 1, "display begin count");
    require(display.endCount == 1, "display end count");
    require(display.beginWidth == 33 && display.beginHeight == 17, "display begin dimensions");
    require(display.beginBucketSize == 16, "display begin bucket size");
    require(display.prepared.size() == 6, "prepared bucket count");
    require(display.updated.size() == 6, "updated bucket count");

    bool sawRightEdge = false;
    bool sawBottomEdge = false;
    for (const auto& rect : display.updated) {
        if (rect.x == 32) {
            sawRightEdge = rect.w == 1;
        }
        if (rect.y == 16) {
            sawBottomEdge = rect.h == 1;
        }
    }
    require(sawRightEdge, "right edge bucket clipped");
    require(sawBottomEdge, "bottom edge bucket clipped");

    Options fallbackOptions;
    fallbackOptions.addString("filter", "does-not-exist");
    BucketRenderer fallbackRenderer;
    require(fallbackRenderer.prepare(fallbackOptions, scene, 16, 16), "fallback prepare");
    require(fallbackRenderer.filterName() == "box", "unknown filter falls back to box");
    require(fallbackRenderer.filterSampleRadius() == 0, "box filter radius");

    Options sampleOptions;
    sampleOptions.addInteger("bucket.size", 16);
    sampleOptions.addInteger("aa.min", 0);
    sampleOptions.addInteger("aa.max", 0);
    sampleOptions.addString("filter", "box");
    sampleOptions.addBoolean("bench.progress", true);
    BucketRenderer sampleRenderer;
    require(sampleRenderer.prepare(sampleOptions, scene, 5, 4), "sample layout prepare");
    require(sampleRenderer.progressEnabled(), "progress enabled from options");
    auto layout = sampleRenderer.sampleLayoutForBucket(0, 0);
    require(layout.x0 == 0 && layout.y0 == 0, "sample layout pixel origin");
    require(layout.bucketWidth == 5 && layout.bucketHeight == 4, "sample layout clipped dimensions");
    require(layout.sx0 == 0 && layout.sy0 == 0, "sample layout subpixel origin");
    require(layout.sampleWidth == 5 && layout.sampleHeight == 4, "sample layout sample dimensions");
    require(layout.sampleCount() == 20, "sample layout count");
    auto samples = sampleRenderer.createSamples(layout);
    require(samples.size() == 20, "sample creation count");
    require(samples[0].rx == 0.5f && samples[0].ry == 2.5f, "first sample coordinates");
    require(samples[1].rx == 1.5f && samples[1].ry == 2.5f, "second sample coordinates");
    require(samples[5].rx == 0.5f && samples[5].ry == 1.5f, "next row sample coordinates");

    return 0;
}
