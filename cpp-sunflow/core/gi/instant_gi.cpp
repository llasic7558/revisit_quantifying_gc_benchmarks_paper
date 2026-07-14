#include "instant_gi.hpp"

#include "../options.hpp"
#include "../intersection_state.hpp"
#include "../light_server.hpp"
#include "../ray.hpp"
#include "../shading_state.hpp"
#include "../../image/color.hpp"
#include "../../math/math_utils.hpp"
#include "../../math/ortho_normal_basis.hpp"
#include "../../math/point3.hpp"
#include "../../math/qmc.hpp"
#include "../../math/vector3.hpp"
#include "../../render_object_map.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace org { namespace sunflow { namespace core { namespace gi {

namespace {

class PointLightStore final : public PhotonStore {
public:
    explicit PointLightStore(int photons) : virtualLights(), photons_(photons) {}

    int numEmit() const override {
        return photons_;
    }

    bool observesStoredPowerMutation() const override {
        return true;
    }

    void store(ShadingState& state,
               const math::Vector3& direction,
               const image::Color& power,
               const image::Color& diffuse) override {
        auto copy = power.copy();
        storeMutablePower(state, direction, copy, diffuse);
    }

    void storeMutablePower(ShadingState& state,
                           const math::Vector3& direction,
                           const ColorPtr& power,
                           const image::Color& diffuse) override {
        (void) direction;
        (void) diffuse;
        if (!power) {
            return;
        }
        state.faceforward();
        if (!state.getPoint() || !state.getNormal()) {
            return;
        }
        MutablePointLight vpl;
        vpl.p = *state.getPoint();
        vpl.n = *state.getNormal();
        vpl.power = power;
        virtualLights.push_back(std::move(vpl));
    }

    struct MutablePointLight {
        math::Point3 p;
        math::Vector3 n;
        ColorPtr power;
    };

    std::vector<MutablePointLight> virtualLights;

private:
    int photons_;
};

}  // namespace

InstantGI::InstantGI(Options& options)
    : samples_(options.getInt("gi.igi.samples", 64)),
      sets_(options.getInt("gi.igi.sets", 1)),
      biasSamples_(options.getInt("gi.igi.bias_samples", 0)),
      c_(options.getFloat("gi.igi.c", 3.0e-5f)),
      virtualLights_() {}

bool InstantGI::init(Scene& scene, LightServer& server) {
    if (sets_ < 1) {
        sets_ = 1;
    }
    return buildPhotonVirtualLights(scene, server);
}

ColorPtr InstantGI::getGlobalRadiance(ShadingState& state) {
    if (virtualLights_.empty() || !state.getPoint() || !state.getNormal()) {
        return image::Color::black();
    }
    int set = static_cast<int>(state.getRandom(0, 1, 1) * static_cast<double>(sets_));
    set = std::clamp(set, 0, static_cast<int>(virtualLights_.size()) - 1);
    const auto& lights = virtualLights_[static_cast<std::size_t>(set)];
    float maxPower = 0.0f;
    float bestDistance = 1.0f;
    const PointLight* best = nullptr;
    for (const auto& vpl : lights) {
        maxPower = std::max(maxPower, vpl.power.getAverage());
        if (math::Vector3::dot(*state.getNormal(), vpl.n) <= 0.9f) {
            continue;
        }
        float d = state.getPoint()->distanceToSquared(vpl.p);
        if (d < bestDistance) {
            bestDistance = d;
            best = &vpl;
        }
    }
    if (!best || maxPower <= 0.0f) {
        return image::Color::black();
    }
    auto out = best->power.copy();
    out->mul(1.0f / maxPower);
    return out;
}

ColorPtr InstantGI::getIrradiance(ShadingState& state, const image::Color& diffuse) {
    if (virtualLights_.empty() || !state.getPoint() || !state.getNormal() || diffuse.getMax() <= 0.0f) {
        return image::Color::black();
    }

    float biasBound = 3.14159265358979323846f * c_ / diffuse.getMax();
    auto result = std::make_shared<image::Color>();
    int set = static_cast<int>(state.getRandom(0, 1, 1) * static_cast<double>(sets_));
    set = std::clamp(set, 0, static_cast<int>(virtualLights_.size()) - 1);
    const auto& lights = virtualLights_[static_cast<std::size_t>(set)];

    for (const auto& vpl : lights) {
        auto ray = std::make_shared<Ray>(*state.getPoint(), vpl.p);
        float cosLight = -(ray->dx * vpl.n.x + ray->dy * vpl.n.y + ray->dz * vpl.n.z);
        float cosSurface = ray->dx * state.getNormal()->x +
                           ray->dy * state.getNormal()->y +
                           ray->dz * state.getNormal()->z;
        if (cosLight <= 0.0f || cosSurface <= 0.0f) {
            continue;
        }
        float dist2 = ray->getMax() * ray->getMax();
        if (dist2 <= std::numeric_limits<float>::epsilon()) {
            continue;
        }
        auto shadow = state.traceShadow(ray);
        image::Color visible = *image::Color::blend(vpl.power, image::Color(0.0f), *shadow);
        float geometric = (cosSurface * cosLight) / dist2;
        result->madd(0.25f * std::min(geometric, biasBound), visible);
    }

    int biasRays = (state.getDiffuseDepth() == 0 || biasSamples_ <= 0) ? biasSamples_ : 1;
    if (biasRays > 0 && state.getBasis()) {
        math::Vector3 local;
        float scale = 3.14159265358979323846f / static_cast<float>(biasRays);
        for (int i = 0; i < biasRays; ++i) {
            float randX = static_cast<float>(state.getRandom(i, 0, biasRays));
            float randY = static_cast<float>(state.getRandom(i, 1, biasRays));
            float phi = static_cast<float>(2.0 * 3.14159265358979323846) * randX;
            float cosPhi = static_cast<float>(std::cos(phi));
            float sinPhi = static_cast<float>(std::sin(phi));
            float r = static_cast<float>(std::sqrt(randY));
            float z = static_cast<float>(std::sqrt(1.0f - randY));
            local.x = cosPhi * r;
            local.y = sinPhi * r;
            local.z = z;
            auto world = state.getBasis()->transform(local, std::make_shared<math::Vector3>());
            auto ray = std::make_shared<Ray>(*state.getPoint(), *world);
            ray->setMax(static_cast<float>(std::sqrt(z / biasBound)));
            auto gather = state.traceFinalGather(ray, i);
            if (!gather || !gather->instance) {
                continue;
            }
            gather->instance->prepareShadingState(*gather);
            if (!gather->getShader() || !gather->getRay() || !gather->getNormal()) {
                continue;
            }
            float distance = gather->getRay()->getMax();
            float dist2 = distance * distance;
            float cosTheta = -math::Vector3::dot(*world, *gather->getNormal());
            if (cosTheta <= 0.0f || dist2 <= std::numeric_limits<float>::epsilon()) {
                continue;
            }
            float geometric = (z * cosTheta) / dist2;
            if (geometric > biasBound) {
                result->madd(scale * (geometric - biasBound) / geometric,
                             *gather->getShader()->getRadiance(*gather));
            }
        }
    }

    return result;
}

int InstantGI::samples() const {
    return samples_;
}

int InstantGI::sets() const {
    return sets_;
}

int InstantGI::biasSamples() const {
    return biasSamples_;
}

float InstantGI::c() const {
    return c_;
}

std::size_t InstantGI::virtualLightCount() const {
    std::size_t total = 0;
    for (const auto& set : virtualLights_) {
        total += set.size();
    }
    return total;
}

const std::vector<InstantGI::PointLight>& InstantGI::virtualLightSet(std::size_t set) const {
    static const std::vector<PointLight> empty;
    return set < virtualLights_.size() ? virtualLights_[set] : empty;
}

bool InstantGI::buildPhotonVirtualLights(Scene& scene, LightServer& server) {
    virtualLights_.assign(static_cast<std::size_t>(sets_), {});

    if (samples_ <= 0) {
        return true;
    }
    for (int set = 0; set < sets_; ++set) {
        PointLightStore store(samples_);
        if (!server.calculatePhotons(scene, store, set * samples_)) {
            return false;
        }
        auto& lights = virtualLights_[static_cast<std::size_t>(set)];
        lights.reserve(store.virtualLights.size());
        for (const auto& stored : store.virtualLights) {
            if (!stored.power) {
                continue;
            }
            PointLight vpl;
            vpl.p = stored.p;
            vpl.n = stored.n;
            vpl.power = *stored.power;
            lights.push_back(vpl);
        }
    }
    return true;
}

}}}}  // namespace org::sunflow::core::gi
