#include "core/accel/bounding_interval_hierarchy.hpp"
#include "core/accel/kd_tree.hpp"
#include "core/accel/null_accelerator.hpp"
#include "core/acceleration_structure_factory.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include "render_object_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>
#include <vector>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

class TestPrimitiveList final : public org::sunflow::core::PrimitiveList {
public:
    explicit TestPrimitiveList(int count) : count_(count), intersections(0) {}

    bool update(org::sunflow::core::ParameterList& pl, org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }

    org::sunflow::BoundingBoxPtr getWorldBounds(const org::sunflow::math::Matrix4* objectToWorld) override {
        (void) objectToWorld;
        return std::make_shared<org::sunflow::math::BoundingBox>(1.0f);
    }

    int getNumPrimitives() const override {
        return count_;
    }

    float getPrimitiveBound(int primID, int i) const override {
        (void) primID;
        return i % 2 == 0 ? -1.0f : 1.0f;
    }

    void intersectPrimitive(org::sunflow::core::Ray& ray, int primID,
                            org::sunflow::core::IntersectionState& state) override {
        (void) ray;
        ++intersections;
        state.setIntersection(primID, 0.0f, 0.0f);
    }

    void prepareShadingState(org::sunflow::core::ShadingState& state) override {
        (void) state;
    }

    std::shared_ptr<org::sunflow::core::PrimitiveList> getBakingPrimitives() override {
        return {};
    }

    int count_;
    int intersections;
};

class BoxPrimitiveList final : public org::sunflow::core::PrimitiveList {
public:
    explicit BoxPrimitiveList(std::vector<std::array<float, 6>> boxes)
        : boxes_(std::move(boxes)), intersections(0) {}

    bool update(org::sunflow::core::ParameterList& pl, org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }

    org::sunflow::BoundingBoxPtr getWorldBounds(const org::sunflow::math::Matrix4* objectToWorld) override {
        (void) objectToWorld;
        auto bounds = std::make_shared<org::sunflow::math::BoundingBox>();
        for (const auto& box : boxes_) {
            bounds->include(box[0], box[2], box[4]);
            bounds->include(box[1], box[3], box[5]);
        }
        return bounds;
    }

    int getNumPrimitives() const override {
        return static_cast<int>(boxes_.size());
    }

    float getPrimitiveBound(int primID, int i) const override {
        return boxes_[static_cast<std::size_t>(primID)][static_cast<std::size_t>(i)];
    }

    void intersectPrimitive(org::sunflow::core::Ray& ray, int primID,
                            org::sunflow::core::IntersectionState& state) override {
        ++intersections;
        const auto& box = boxes_[static_cast<std::size_t>(primID)];
        float tMin = ray.getMin();
        float tMax = ray.getMax();
        for (int axis = 0; axis < 3; ++axis) {
            float origin = axis == 0 ? ray.ox : (axis == 1 ? ray.oy : ray.oz);
            float dir = axis == 0 ? ray.dx : (axis == 1 ? ray.dy : ray.dz);
            float bMin = box[static_cast<std::size_t>(axis * 2)];
            float bMax = box[static_cast<std::size_t>(axis * 2 + 1)];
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
        state.setIntersection(primID, 0.0f, 0.0f);
    }

    void prepareShadingState(org::sunflow::core::ShadingState& state) override {
        (void) state;
    }

    std::shared_ptr<org::sunflow::core::PrimitiveList> getBakingPrimitives() override {
        return {};
    }

    std::vector<std::array<float, 6>> boxes_;
    int intersections;
};

}  // namespace

int main() {
    TestPrimitiveList primitives(3);
    org::sunflow::core::accel::NullAccelerator accel;
    accel.build(primitives);
    require(accel.primitiveCount() == 3, "NullAccelerator primitive count");

    org::sunflow::core::Ray ray;
    org::sunflow::core::IntersectionState state;
    accel.intersect(ray, state);
    require(primitives.intersections == 3, "NullAccelerator intersects every primitive");
    require(state.id == 2, "NullAccelerator last primitive id");

    auto explicitNull = org::sunflow::core::AccelerationStructureFactory::create("null", 100, true);
    require(dynamic_cast<org::sunflow::core::accel::NullAccelerator*>(explicitNull.get()) != nullptr,
            "factory explicit null");

    auto smallAuto = org::sunflow::core::AccelerationStructureFactory::create("auto", 2, true);
    require(dynamic_cast<org::sunflow::core::accel::NullAccelerator*>(smallAuto.get()) != nullptr,
            "factory small primitive auto");

    BoxPrimitiveList boxes({
        std::array<float, 6>{-4.0f, -3.0f, -0.5f, 0.5f, -0.5f, 0.5f},
        std::array<float, 6>{-0.5f, 0.5f, -0.5f, 0.5f, 3.0f, 4.0f},
        std::array<float, 6>{3.0f, 4.0f, -0.5f, 0.5f, -0.5f, 0.5f},
        std::array<float, 6>{8.0f, 9.0f, -0.5f, 0.5f, -0.5f, 0.5f}
    });
    org::sunflow::core::accel::BoundingIntervalHierarchy bih;
    bih.build(boxes);
    require(bih.primitiveCount() == 4, "BIH primitive count");
    require(bih.nodeCount() >= 3, "BIH node count");

    org::sunflow::core::Ray bihRay(0.0f, 0.0f, -5.0f, 0.0f, 0.0f, 1.0f);
    org::sunflow::core::IntersectionState bihState;
    bihState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    bih.intersect(bihRay, bihState);
    require(bihState.hit(), "BIH ray hit");
    require(bihState.id == 1, "BIH closest primitive id");
    require(boxes.intersections < boxes.getNumPrimitives(), "BIH prunes primitive tests");

    boxes.intersections = 0;
    org::sunflow::core::Ray missBihRay(0.0f, 5.0f, -5.0f, 0.0f, 0.0f, 1.0f);
    org::sunflow::core::IntersectionState missBihState;
    bih.intersect(missBihRay, missBihState);
    require(!missBihState.hit(), "BIH ray miss");
    require(boxes.intersections == 0, "BIH prunes root miss");

    BoxPrimitiveList kdBoxes({
        std::array<float, 6>{-4.0f, -3.0f, -0.5f, 0.5f, -0.5f, 0.5f},
        std::array<float, 6>{-0.5f, 0.5f, -0.5f, 0.5f, 3.0f, 4.0f},
        std::array<float, 6>{3.0f, 4.0f, -0.5f, 0.5f, -0.5f, 0.5f},
        std::array<float, 6>{8.0f, 9.0f, -0.5f, 0.5f, -0.5f, 0.5f}
    });
    org::sunflow::core::accel::KDTree kd;
    kd.build(kdBoxes);
    require(kd.primitiveCount() == 4, "KDTree primitive count");
    require(kd.nodeCount() >= 3, "KDTree node count");

    org::sunflow::core::Ray kdRay(0.0f, 0.0f, -5.0f, 0.0f, 0.0f, 1.0f);
    org::sunflow::core::IntersectionState kdState;
    kdState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    kd.intersect(kdRay, kdState);
    require(kdState.hit(), "KDTree ray hit");
    require(kdState.id == 1, "KDTree closest primitive id");
    require(kdBoxes.intersections < kdBoxes.getNumPrimitives(), "KDTree prunes primitive tests");

    kdBoxes.intersections = 0;
    org::sunflow::core::Ray missKdRay(0.0f, 5.0f, -5.0f, 0.0f, 0.0f, 1.0f);
    org::sunflow::core::IntersectionState missKdState;
    kd.intersect(missKdRay, missKdState);
    require(!missKdState.hit(), "KDTree ray miss");
    require(kdBoxes.intersections == 0, "KDTree prunes root miss");

    auto explicitBih = org::sunflow::core::AccelerationStructureFactory::create("bih", 10, true);
    require(dynamic_cast<org::sunflow::core::accel::BoundingIntervalHierarchy*>(explicitBih.get()) != nullptr,
            "factory explicit bih");

    auto explicitKd = org::sunflow::core::AccelerationStructureFactory::create("kdtree", 10, true);
    require(dynamic_cast<org::sunflow::core::accel::KDTree*>(explicitKd.get()) != nullptr,
            "factory explicit kdtree");

    auto primitiveAuto = org::sunflow::core::AccelerationStructureFactory::create("auto", 10, true);
    require(dynamic_cast<org::sunflow::core::accel::KDTree*>(primitiveAuto.get()) != nullptr,
            "factory primitive auto KDTree");

    auto instanceAuto = org::sunflow::core::AccelerationStructureFactory::create("auto", 10, false);
    require(dynamic_cast<org::sunflow::core::accel::BoundingIntervalHierarchy*>(instanceAuto.get()) != nullptr,
            "factory instance auto BIH");

    auto unknown = org::sunflow::core::AccelerationStructureFactory::create("unknown", 10, true);
    require(dynamic_cast<org::sunflow::core::accel::KDTree*>(unknown.get()) != nullptr,
            "factory unknown primitive fallback");

    auto geometryBoxes = std::make_shared<BoxPrimitiveList>(std::vector<std::array<float, 6>>{
        std::array<float, 6>{-4.0f, -3.0f, -0.5f, 0.5f, -0.5f, 0.5f},
        std::array<float, 6>{-0.5f, 0.5f, -0.5f, 0.5f, 3.0f, 4.0f},
        std::array<float, 6>{3.0f, 4.0f, -0.5f, 0.5f, -0.5f, 0.5f},
        std::array<float, 6>{8.0f, 9.0f, -0.5f, 0.5f, -0.5f, 0.5f}
    });
    org::sunflow::core::Geometry geometry(geometryBoxes);
    org::sunflow::core::ParameterList geometryParams;
    geometryParams.addString("accel", "kdtree");
    require(geometry.update(geometryParams, nullptr), "Geometry builds explicit KDTree");
    org::sunflow::core::Ray geometryRay(0.0f, 0.0f, -5.0f, 0.0f, 0.0f, 1.0f);
    org::sunflow::core::IntersectionState geometryState;
    geometryState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    geometry.intersect(geometryRay, geometryState);
    require(geometryState.hit(), "Geometry accelerator hit");
    require(geometryState.id == 1, "Geometry accelerator closest primitive");
    require(geometryBoxes->intersections < geometryBoxes->getNumPrimitives(),
            "Geometry accelerator prunes primitive tests");

    return 0;
}
