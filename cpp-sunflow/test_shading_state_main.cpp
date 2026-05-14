#include "core/shading_state.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "alloc_track.hpp"

#include <cmath>
#include <cstdio>

// The opaque core types are forward-declared in core/forward.hpp but not yet
// ported. Provide complete (empty) bodies at test scope so we can take real
// addresses for the raw-pointer factory args. Strictly test-only — production
// code only ever holds them by pointer through the opaque forward decl.
// LightSample is now a complete type in core/forward.hpp.
namespace org { namespace sunflow { namespace core {
class Instance     {};
class LightServer  {};
class PhotonStore  {};
class Shader       {};
class Modifier     {};
}}}

using org::sunflow::core::IntersectionState;
using org::sunflow::core::Ray;
using org::sunflow::core::ShadingState;
using org::sunflow::core::Instance;
using org::sunflow::core::LightServer;
using org::sunflow::core::PhotonStore;
using org::sunflow::ShadingStatePtr;
using org::sunflow::RayPtr;

static int failures = 0;

static bool nearly(float a, float b, float eps = 1e-6f) {
    return std::fabs(a - b) <= eps;
}

static void check(bool cond, const char* label) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s]\n", label);
        ++failures;
    }
}

// Build an IntersectionState configured as a hit on a fake instance, with
// the values ShadingState's ctor reads (u, v, instance, id).
static void prime_istate(IntersectionState& s, Instance* fake) {
    s.current  = fake;
    s.instance = fake;
    s.id       = 42;
    s.u        = 0.3f;
    s.v        = 0.7f;
}

int main() {
    // ---- numerical / behavioral correctness -------------------------------

    // createState: root state from camera ray.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        auto state = ShadingState::createState(&istate, 0.5f, 0.7f, ray, 1, &ls);

        check(nearly(state->rx, 0.5f), "createState: rx");
        check(nearly(state->ry, 0.7f), "createState: ry");
        check(state->server == &ls, "createState: server pointer");
        check(state->i == 1, "createState: i");
        check(state->d == 4, "createState: d");
        check(state->r == ray, "createState: r is shared with caller");
        check(state->istate == &istate, "createState: istate pointer");
        check(nearly(state->hitU, 0.3f), "createState: hitU latched from istate.u");
        check(nearly(state->hitV, 0.7f), "createState: hitV latched from istate.v");
        check(state->primitiveID == 42, "createState: primitiveID latched from istate.id");
        check(state->instance == &fake, "createState: instance latched from istate.instance");
        check(state->diffuseDepth == 0,    "createState: diffuseDepth == 0 (parent null)");
        check(state->reflectionDepth == 0, "createState: reflectionDepth == 0");
        check(state->refractionDepth == 0, "createState: refractionDepth == 0");
        check(state->includeLights,        "createState: includeLights == true");
        check(state->includeSpecular,      "createState: includeSpecular == true");
        check(!state->behind,              "createState: behind == false");
        check(std::isnan(state->cosND),    "createState: cosND is NaN");
        check(!state->result,              "createState: result is null");
        check(state->map == nullptr,       "createState: map null (no parent, no map arg)");
        check(state->shader == nullptr,    "createState: shader null");
        check(state->modifier == nullptr,  "createState: modifier null");
    }

    // createPhotonState.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        static PhotonStore ps;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        auto state = ShadingState::createPhotonState(ray, &istate, 7, &ps, &ls);

        check(state->server == &ls, "createPhotonState: server");
        check(state->map == &ps,    "createPhotonState: map");
        check(state->i == 7,        "createPhotonState: i");
        check(state->d == 4,        "createPhotonState: d");
        check(state->r == ray,      "createPhotonState: r");
        check(state->primitiveID == 42, "createPhotonState: primitiveID");
        check(state->instance == &fake, "createPhotonState: instance");
        check(nearly(state->rx, 0.0f) && nearly(state->ry, 0.0f),
              "createPhotonState: rx/ry default 0");
        check(state->includeLights && state->includeSpecular,
              "createPhotonState: includeLights/Specular default true");
    }

    // createDiffuseBounceState — child inherits from parent, depth+1.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        auto parent = ShadingState::createState(&istate, 0.5f, 0.7f, ray, 1, &ls);
        // Set some non-trivial depths on parent to verify inheritance.
        parent->diffuseDepth    = 3;
        parent->reflectionDepth = 5;
        parent->refractionDepth = 2;

        auto newRay = std::make_shared<Ray>(1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f);
        auto child  = ShadingState::createDiffuseBounceState(parent.get(), newRay, 2);

        check(child->i == parent->i + 2, "diffuse: i sums (parent.i + 2)");
        check(child->d == parent->d + 2, "diffuse: d sums (parent.d + 2)");
        check(child->diffuseDepth    == parent->diffuseDepth + 1, "diffuse: diffuseDepth +1");
        check(child->reflectionDepth == parent->reflectionDepth,  "diffuse: reflectionDepth copied");
        check(child->refractionDepth == parent->refractionDepth,  "diffuse: refractionDepth copied");
        check(child->server == parent->server, "diffuse: server inherited");
        check(nearly(child->rx, parent->rx),   "diffuse: rx inherited");
        check(nearly(child->ry, parent->ry),   "diffuse: ry inherited");
        check(child->includeLights,            "diffuse: includeLights still true");
        check(child->includeSpecular,          "diffuse: includeSpecular still true");
        check(child->istate == &istate,        "diffuse: istate inherited from parent.istate");
        check(child->r == newRay,              "diffuse: r is new ray");
    }

    // createGlossyBounceState — reflectionDepth+1, lights/specular off.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        auto parent = ShadingState::createState(&istate, 0.5f, 0.7f, ray, 1, &ls);
        parent->diffuseDepth    = 3;
        parent->reflectionDepth = 5;
        parent->refractionDepth = 2;

        auto child = ShadingState::createGlossyBounceState(parent.get(), ray, 2);

        check(!child->includeLights,    "glossy: includeLights == false");
        check(!child->includeSpecular,  "glossy: includeSpecular == false");
        check(child->reflectionDepth == parent->reflectionDepth + 1,
              "glossy: reflectionDepth +1");
        check(child->diffuseDepth    == parent->diffuseDepth,    "glossy: diffuseDepth unchanged");
        check(child->refractionDepth == parent->refractionDepth, "glossy: refractionDepth unchanged");
    }

    // createReflectionBounceState.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        auto parent = ShadingState::createState(&istate, 0.5f, 0.7f, ray, 1, &ls);
        parent->diffuseDepth    = 3;
        parent->reflectionDepth = 5;
        parent->refractionDepth = 2;

        auto child = ShadingState::createReflectionBounceState(parent.get(), ray, 2);

        check(child->reflectionDepth == parent->reflectionDepth + 1,
              "reflection: reflectionDepth +1");
        check(child->diffuseDepth    == parent->diffuseDepth,    "reflection: diffuseDepth unchanged");
        check(child->refractionDepth == parent->refractionDepth, "reflection: refractionDepth unchanged");
        check(child->includeLights && child->includeSpecular,
              "reflection: lights/specular still on");
    }

    // createRefractionBounceState.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        auto parent = ShadingState::createState(&istate, 0.5f, 0.7f, ray, 1, &ls);
        parent->diffuseDepth    = 3;
        parent->reflectionDepth = 5;
        parent->refractionDepth = 2;

        auto child = ShadingState::createRefractionBounceState(parent.get(), ray, 2);

        check(child->refractionDepth == parent->refractionDepth + 1,
              "refraction: refractionDepth +1");
        check(child->diffuseDepth    == parent->diffuseDepth,    "refraction: diffuseDepth unchanged");
        check(child->reflectionDepth == parent->reflectionDepth, "refraction: reflectionDepth unchanged");
        check(child->includeLights && child->includeSpecular,
              "refraction: lights/specular still on");
    }

    // createFinalGatherState — diffuseDepth+1 + lights/specular off.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        auto parent = ShadingState::createState(&istate, 0.5f, 0.7f, ray, 1, &ls);
        parent->diffuseDepth    = 3;
        parent->reflectionDepth = 5;
        parent->refractionDepth = 2;

        auto child = ShadingState::createFinalGatherState(parent.get(), ray, 2);

        check(child->diffuseDepth    == parent->diffuseDepth + 1, "finalGather: diffuseDepth +1");
        check(child->reflectionDepth == parent->reflectionDepth,  "finalGather: reflectionDepth unchanged");
        check(child->refractionDepth == parent->refractionDepth,  "finalGather: refractionDepth unchanged");
        check(!child->includeLights,    "finalGather: includeLights == false");
        check(!child->includeSpecular,  "finalGather: includeSpecular == false");
    }

    // ---- allocation behavior ---------------------------------------------

    track_allocs = 1;

    // Each factory: exactly one ShadingState alloc per call.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        static PhotonStore ps;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        // We must build a parent first for the bounce factories. Capture its
        // alloc as part of its own measurement, not the bounce measurements.
        long base = alloc_count.load();
        auto parent = ShadingState::createState(&istate, 0.5f, 0.7f, ray, 1, &ls);
        long delta = alloc_count.load() - base;
        check(delta == 1, "createState: 1 alloc per call");

        base = alloc_count.load();
        auto ps_state = ShadingState::createPhotonState(ray, &istate, 7, &ps, &ls);
        delta = alloc_count.load() - base;
        check(delta == 1, "createPhotonState: 1 alloc per call");
        (void)ps_state;

        base = alloc_count.load();
        auto diffuse = ShadingState::createDiffuseBounceState(parent.get(), ray, 2);
        delta = alloc_count.load() - base;
        check(delta == 1, "createDiffuseBounceState: 1 alloc per call");
        (void)diffuse;

        base = alloc_count.load();
        auto glossy = ShadingState::createGlossyBounceState(parent.get(), ray, 2);
        delta = alloc_count.load() - base;
        check(delta == 1, "createGlossyBounceState: 1 alloc per call");
        (void)glossy;

        base = alloc_count.load();
        auto reflection = ShadingState::createReflectionBounceState(parent.get(), ray, 2);
        delta = alloc_count.load() - base;
        check(delta == 1, "createReflectionBounceState: 1 alloc per call");
        (void)reflection;

        base = alloc_count.load();
        auto refraction = ShadingState::createRefractionBounceState(parent.get(), ray, 2);
        delta = alloc_count.load() - base;
        check(delta == 1, "createRefractionBounceState: 1 alloc per call");
        (void)refraction;

        base = alloc_count.load();
        auto fg = ShadingState::createFinalGatherState(parent.get(), ray, 2);
        delta = alloc_count.load() - base;
        check(delta == 1, "createFinalGatherState: 1 alloc per call");
        (void)fg;
    }

    // 1000 x createState: exactly 1000 allocs.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        long base = alloc_count.load();
        for (int k = 0; k < 1000; ++k) {
            auto s = ShadingState::createState(&istate, 0.5f, 0.7f, ray, k, &ls);
            (void)s;  // released at end of iteration; no extra allocs here.
        }
        long delta = alloc_count.load() - base;
        check(delta == 1000, "1000 x createState: 1000 allocs");
    }

    // Deeply nested diffuse bounces: 100 children -> 100 allocs.
    {
        IntersectionState istate;
        static Instance    fake;
        static LightServer ls;
        prime_istate(istate, &fake);
        auto ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        auto root = ShadingState::createState(&istate, 0.5f, 0.7f, ray, 1, &ls);

        long base = alloc_count.load();
        ShadingStatePtr cur = root;
        for (int k = 0; k < 100; ++k) {
            cur = ShadingState::createDiffuseBounceState(cur.get(), ray, 2);
        }
        long delta = alloc_count.load() - base;
        check(delta == 100, "100 nested diffuse bounces: 100 allocs");
    }

    track_allocs = 0;

    std::fprintf(stderr, "ShadingState alloc-stats:\n");
    print_alloc_stats(stderr);

    if (failures) {
        std::fprintf(stderr, "%d ShadingState failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "All ShadingState tests passed\n");
    return 0;
}
