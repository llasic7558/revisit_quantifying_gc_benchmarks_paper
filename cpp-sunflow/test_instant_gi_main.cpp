#include "core/gi/instant_gi.hpp"
#include "core/intersection_state.hpp"
#include "core/light_server.hpp"
#include "core/options.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include "render_object_map.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-5f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    org::sunflow::core::Options options;
    options.addInteger("gi.igi.samples", 90);
    options.addInteger("gi.igi.sets", 2);
    options.addInteger("gi.igi.bias_samples", 3);
    options.addFloat("gi.igi.c", 0.000008f);

    org::sunflow::core::gi::InstantGI gi(options);
    require(gi.samples() == 90, "InstantGI parses samples");
    require(gi.sets() == 2, "InstantGI parses sets");
    require(gi.biasSamples() == 3, "InstantGI parses bias samples");
    require(close(gi.c(), 0.000008f), "InstantGI parses c");

    org::sunflow::core::Scene scene;
    org::sunflow::core::LightServer initServer;
    require(!gi.init(scene, initServer), "InstantGI init fails without lights when photons are requested");
    require(gi.virtualLightCount() == 0, "InstantGI does not synthesize fallback VPLs");

    org::sunflow::core::IntersectionState istate;
    istate.id = 0;
    auto ray = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 1.0f);
    auto state = org::sunflow::core::ShadingState::createState(&istate, 0.25f, 0.75f, ray, 0, nullptr);
    state->init();
    state->setPoint(std::make_shared<org::sunflow::math::Point3>(0.0f, 0.0f, 0.0f));
    state->setNormal(std::make_shared<org::sunflow::math::Vector3>(0.0f, 1.0f, 0.0f));

    auto a = gi.getIrradiance(*state, org::sunflow::image::Color(0.25f, 0.5f, 0.75f));
    auto b = gi.getIrradiance(*state, org::sunflow::image::Color(0.25f, 0.5f, 0.75f));
    require(a != nullptr && b != nullptr, "InstantGI irradiance allocated");
    require(a->isBlack(), "InstantGI empty photon map returns black irradiance");
    require(b->isBlack(), "InstantGI empty photon map is deterministic");

    org::sunflow::core::Options emptyOptions;
    emptyOptions.addInteger("gi.igi.samples", 0);
    emptyOptions.addInteger("gi.igi.sets", 2);
    org::sunflow::core::gi::InstantGI emptyGI(emptyOptions);
    require(emptyGI.init(scene, initServer), "InstantGI zero-photon init succeeds");
    require(emptyGI.virtualLightCount() == 0, "InstantGI zero-photon map is empty");
    auto zeroPhoton = emptyGI.getIrradiance(*state, org::sunflow::image::Color(1.0f));
    require(zeroPhoton != nullptr && zeroPhoton->isBlack(),
            "InstantGI zero-photon irradiance is black");

    org::sunflow::core::LightServer server;
    auto black = state->getIrradiance(org::sunflow::image::Color(1.0f));
    require(black->isBlack(), "ShadingState has no GI before server configuration");

    return 0;
}
