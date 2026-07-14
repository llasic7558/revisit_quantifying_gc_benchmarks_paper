#include "render_object_map.hpp"
#include "core/camera/pinhole_lens.hpp"
#include "core/display.hpp"
#include "core/image_sampler.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include "image/color.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

using org::sunflow::core::Display;
using org::sunflow::core::ImageSampler;
using org::sunflow::core::Options;
using org::sunflow::core::Scene;

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

class TestDisplay final : public Display {
public:
    TestDisplay() : beginCount(0), updateCount(0), endCount(0) {}

    void imageBegin(int width, int height, int bucketSize) override {
        lastWidth = width;
        lastHeight = height;
        lastBucketSize = bucketSize;
        ++beginCount;
    }

    void imagePrepare(int x, int y, int width, int height, int id) override {
        (void) x;
        (void) y;
        (void) width;
        (void) height;
        (void) id;
    }

    void imageUpdate(int x, int y, int width, int height,
                     const std::vector<org::sunflow::image::Color>& data,
                     const std::vector<float>& alpha) override {
        (void) x;
        (void) y;
        (void) width;
        (void) height;
        (void) data;
        (void) alpha;
        ++updateCount;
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

    int beginCount;
    int updateCount;
    int endCount;
    int lastWidth = 0;
    int lastHeight = 0;
    int lastBucketSize = 0;
};

class TestSampler final : public ImageSampler {
public:
    explicit TestSampler(bool prepareResult_) : prepareResult(prepareResult_) {}

    bool prepare(Options& options, Scene& scene, int width, int height) override {
        (void) options;
        seenScene = &scene;
        seenWidth = width;
        seenHeight = height;
        ++prepareCount;
        return prepareResult;
    }

    void render(Display& display) override {
        ++renderCount;
        display.imageBegin(seenWidth, seenHeight, 16);
        std::vector<org::sunflow::image::Color> data = {org::sunflow::image::Color(1.0f)};
        std::vector<float> alpha = {1.0f};
        display.imageUpdate(0, 0, 1, 1, data, alpha);
        display.imageEnd();
    }

    bool prepareResult;
    int prepareCount = 0;
    int renderCount = 0;
    int seenWidth = 0;
    int seenHeight = 0;
    Scene* seenScene = nullptr;
};

class BoxPrimitiveList final : public org::sunflow::core::PrimitiveList {
public:
    BoxPrimitiveList(std::array<float, 6> bounds_, int* intersections_)
        : bounds(bounds_), intersections(intersections_) {}

    bool update(org::sunflow::core::ParameterList& pl, org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }

    org::sunflow::BoundingBoxPtr getWorldBounds(const org::sunflow::math::Matrix4* objectToWorld) override {
        auto box = std::make_shared<org::sunflow::math::BoundingBox>();
        box->include(bounds[0], bounds[2], bounds[4]);
        box->include(bounds[1], bounds[3], bounds[5]);
        return objectToWorld ? objectToWorld->transform(*box) : box;
    }

    int getNumPrimitives() const override {
        return 1;
    }

    float getPrimitiveBound(int primID, int i) const override {
        (void) primID;
        return bounds[static_cast<std::size_t>(i)];
    }

    void intersectPrimitive(org::sunflow::core::Ray& ray, int primID,
                            org::sunflow::core::IntersectionState& state) override {
        (void) primID;
        ++(*intersections);
        float tMin = ray.getMin();
        float tMax = ray.getMax();
        for (int axis = 0; axis < 3; ++axis) {
            float origin = axis == 0 ? ray.ox : (axis == 1 ? ray.oy : ray.oz);
            float dir = axis == 0 ? ray.dx : (axis == 1 ? ray.dy : ray.dz);
            float bMin = bounds[static_cast<std::size_t>(axis * 2)];
            float bMax = bounds[static_cast<std::size_t>(axis * 2 + 1)];
            if (std::fabs(dir) < 1.0e-12f) {
                if (origin < bMin || origin > bMax) {
                    return;
                }
                continue;
            }
            float inv = 1.0f / dir;
            float t0 = (bMin - origin) * inv;
            float t1 = (bMax - origin) * inv;
            if (t0 > t1) {
                std::swap(t0, t1);
            }
            tMin = std::max(tMin, t0);
            tMax = std::min(tMax, t1);
            if (tMin > tMax) {
                return;
            }
        }
        ray.setMax(tMin);
        state.setIntersection(0, 0.0f, 0.0f);
    }

    void prepareShadingState(org::sunflow::core::ShadingState& state) override {
        (void) state;
    }

    std::shared_ptr<org::sunflow::core::PrimitiveList> getBakingPrimitives() override {
        return {};
    }

    std::array<float, 6> bounds;
    int* intersections;
};

}  // namespace

int main() {
    {
        Scene scene;
        Options options;
        TestSampler sampler(true);
        TestDisplay display;

        scene.render(options, &sampler, &display);
        require(sampler.prepareCount == 0, "Scene render stops without camera");
    }

    {
        Scene scene;
        scene.setCamera(std::make_shared<org::sunflow::core::Camera>(
            std::make_shared<org::sunflow::core::camera::PinholeLens>()));

        Options options;
        options.addInteger("threads", 3);
        options.addBoolean("threads.lowPriority", false);
        options.addInteger("resolutionX", 20000);
        options.addInteger("resolutionY", 0);

        TestSampler sampler(true);
        TestDisplay display;
        scene.render(options, &sampler, &display);

        require(scene.getThreads() == 3, "Scene thread option");
        require(scene.getThreadPriority() == 5, "Scene priority option");
        require(scene.imageWidth() == (1 << 14), "Scene clamps max width");
        require(scene.imageHeight() == 1, "Scene clamps min height");
        require(!scene.accelerationNeedsRebuild(), "Scene marks acceleration built before sampling");
        require(sampler.prepareCount == 1, "Scene prepares sampler");
        require(sampler.renderCount == 1, "Scene renders sampler");
        require(sampler.seenScene == &scene, "Scene passes itself to sampler");
        require(display.beginCount == 1, "Sampler used supplied display");
        require(display.updateCount == 1, "Display received update");
        require(display.endCount == 1, "Display ended");
        require(display.lastWidth == (1 << 14) && display.lastHeight == 1, "Display saw clamped size");

        org::sunflow::core::IntersectionState istate;
        require(scene.getRadiance(istate, 0.5f, 0.5f, 0.0, 0.0, 0.0, 0) == nullptr,
                "Scene getRadiance returns null until LightServer is ported");
    }

    {
        Scene scene;
        scene.setCamera(std::make_shared<org::sunflow::core::Camera>(
            std::make_shared<org::sunflow::core::camera::PinholeLens>()));
        Options options;
        TestSampler sampler(false);
        TestDisplay display;
        scene.render(options, &sampler, &display);
        require(sampler.prepareCount == 1, "Scene prepares failing sampler");
        require(sampler.renderCount == 0, "Scene skips render when prepare fails");
        require(display.beginCount == 0, "Failing sampler does not touch display");
    }

    {
        Scene scene;
        int intersections = 0;
        std::vector<std::shared_ptr<org::sunflow::core::Instance>> instances;
        std::vector<std::array<float, 6>> boxes = {
            std::array<float, 6>{-4.0f, -3.0f, -0.5f, 0.5f, -0.5f, 0.5f},
            std::array<float, 6>{-0.5f, 0.5f, -0.5f, 0.5f, 3.0f, 4.0f},
            std::array<float, 6>{3.0f, 4.0f, -0.5f, 0.5f, -0.5f, 0.5f},
            std::array<float, 6>{8.0f, 9.0f, -0.5f, 0.5f, -0.5f, 0.5f}
        };
        for (const auto& bounds : boxes) {
            auto prims = std::make_shared<BoxPrimitiveList>(bounds, &intersections);
            auto geometry = std::make_shared<org::sunflow::core::Geometry>(prims);
            auto instance = std::make_shared<org::sunflow::core::Instance>();
            instance->setGeometry(geometry);
            instances.push_back(instance);
        }
        scene.setInstanceLists(instances, {});
        require(scene.accelerationNeedsRebuild(), "Scene instance acceleration marked dirty");

        org::sunflow::core::Ray ray(0.0f, 0.0f, -5.0f, 0.0f, 0.0f, 1.0f);
        org::sunflow::core::IntersectionState istate;
        scene.intersect(ray, istate);
        require(!scene.accelerationNeedsRebuild(), "Scene intersect rebuilds acceleration");
        require(istate.hit(), "Scene accelerated instance hit");
        require(intersections < static_cast<int>(boxes.size()), "Scene BIH prunes instance tests");
    }

    return 0;
}
