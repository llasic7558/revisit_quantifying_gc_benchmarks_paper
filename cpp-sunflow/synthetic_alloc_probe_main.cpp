// cpp_sunflow_alloc_probe — synthetic per-bounce-allocation harness.
//
// Drives the ported Sunflow per-bounce code path (createState → init →
// faceforward → shade → bounce factories) at a configurable rate. The
// goal is allocation fidelity, not numerical correctness: we never
// compute real ray-vs-geometry intersections. We just allocate the same
// objects at the same per-bounce rates that Java's sunflow does, so
// the GC-vs-malloc workload comparison is valid.
//
// Each "primary ray" runs a chain of length max_depth. At each hit we:
//   1. createState (or createXxxBounceState for inner hits) — 1 alloc
//   2. state->init()                                          — 4 allocs
//   3. state->faceforward(back_facing)                        — 0 or 2 allocs
//   4. state->shade()                                         — 1 alloc
//
// Plus the IntersectionState (pooled per-thread; 0 alloc per ray) and
// the Ray itself (heap-allocated via shared_ptr — 1 alloc per ray).
//
// Total per primary ray, depth D: roughly 1 (Ray) + D * (6 to 8) allocs.
//
// Usage: cpp_sunflow_alloc_probe [primary_rays=500000] [max_depth=3]
//                                [back_face_prob=0.5]

#include "alloc_track.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

using org::sunflow::core::IntersectionState;
using org::sunflow::core::Ray;
using org::sunflow::core::ShadingState;
using org::sunflow::ShadingStatePtr;

// We need addresses for the opaque-typed pointers ShadingState holds. These
// are non-owning; the harness never dereferences them. Sunflow's actual
// LightServer / PhotonStore / Instance are not on the per-bounce alloc hot
// path so empty bodies suffice.
namespace org { namespace sunflow { namespace core {
class Instance     {};
class LightServer  {};
class PhotonStore  {};
}}}

namespace {

enum class BounceKind { Diffuse, Glossy, Reflection, Refraction, FinalGather };

ShadingStatePtr make_child(ShadingState* parent,
                           org::sunflow::RayPtr child_ray,
                           int sample_idx,
                           BounceKind kind) {
    switch (kind) {
        case BounceKind::Diffuse:
            return ShadingState::createDiffuseBounceState(parent, child_ray, sample_idx);
        case BounceKind::Glossy:
            return ShadingState::createGlossyBounceState(parent, child_ray, sample_idx);
        case BounceKind::Reflection:
            return ShadingState::createReflectionBounceState(parent, child_ray, sample_idx);
        case BounceKind::Refraction:
            return ShadingState::createRefractionBounceState(parent, child_ray, sample_idx);
        case BounceKind::FinalGather:
            return ShadingState::createFinalGatherState(parent, child_ray, sample_idx);
    }
    return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
    long primary_rays    = (argc > 1) ? std::atol(argv[1]) : 500000L;
    int  max_depth       = (argc > 2) ? std::atoi(argv[2]) : 3;
    double back_face_prob = (argc > 3) ? std::atof(argv[3]) : 0.5;

    std::fprintf(stderr,
                 "cpp_sunflow_alloc_probe synthetic harness:\n"
                 "  primary_rays   = %ld\n"
                 "  max_depth      = %d\n"
                 "  back_face_prob = %.3f\n",
                 primary_rays, max_depth, back_face_prob);

    // Pooled per-thread; no heap alloc.
    IntersectionState& istate = IntersectionState::thread_local_instance();

    // Stub opaque pointers. Sunflow accesses these only via methods we don't
    // call from the harness, so taking the address is safe.
    static org::sunflow::core::LightServer dummy_server;

    // Seed istate to look like a real hit: non-null instance, hit u/v.
    static org::sunflow::core::Instance dummy_instance;
    istate.current  = &dummy_instance;
    istate.instance = &dummy_instance;
    istate.id       = 7;
    istate.u        = 0.3f;
    istate.v        = 0.7f;

    std::mt19937 rng(0xdeadbeefu);
    std::uniform_real_distribution<double> uniform01(0.0, 1.0);
    std::uniform_int_distribution<int> bounce_kind_dist(0, 4);

    track_allocs = 1;
    long base_count = alloc_count.load();
    long base_bytes = alloc_bytes.load();
    auto t0 = std::chrono::steady_clock::now();

    for (long ray_idx = 0; ray_idx < primary_rays; ++ray_idx) {
        // 1 Ray alloc per primary (Java's renderer also allocates a fresh
        // primary ray per pixel sample).
        auto primary = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

        // Root state — 1 ShadingState alloc.
        ShadingStatePtr state = ShadingState::createState(
            &istate, 0.5f, 0.5f, primary, /*sample_idx*/ static_cast<int>(ray_idx & 0x7fffffff),
            &dummy_server);

        // Per-hit body: 4 (init) + 0/2 (faceforward) + 1 (shade) allocs.
        state->init();
        bool back = uniform01(rng) < back_face_prob;
        state->faceforward(back);
        state->shade();

        // Inner bounces — chain of length max_depth. We overwrite the same
        // ShadingStatePtr each iteration: rhs is evaluated (reading parent
        // fields in the ctor) before the assignment drops the old reference.
        // This mirrors Java's behavior: each bounce's parent reference is
        // held only during the recursive shade() call.
        for (int d = 1; d < max_depth; ++d) {
            // 1 Ray alloc per bounce (Java allocates a child ray for each
            // shadow/reflection/refraction/diffuse step).
            auto child_ray = std::make_shared<Ray>(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);

            BounceKind kind = static_cast<BounceKind>(bounce_kind_dist(rng));
            state = make_child(state.get(), child_ray, d, kind);
            state->init();
            bool back_child = uniform01(rng) < back_face_prob;
            state->faceforward(back_child);
            state->shade();
        }
    }

    auto t1 = std::chrono::steady_clock::now();
    long delta_count = alloc_count.load() - base_count;
    long delta_bytes = alloc_bytes.load() - base_bytes;
    track_allocs = 0;

    double elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    double per_ray_count = static_cast<double>(delta_count) / static_cast<double>(primary_rays);
    double per_ray_bytes = static_cast<double>(delta_bytes) / static_cast<double>(primary_rays);

    std::fprintf(stderr,
                 "\n--- results ---\n"
                 "elapsed              : %.2f ms\n"
                 "total allocs         : %ld\n"
                 "total alloc bytes    : %ld (%.2f MB)\n"
                 "allocs per primary   : %.2f\n"
                 "bytes  per primary   : %.2f\n"
                 "throughput           : %.2f Mrays/sec\n\n",
                 elapsed_ms,
                 delta_count,
                 delta_bytes,
                 static_cast<double>(delta_bytes) / (1024.0 * 1024.0),
                 per_ray_count,
                 per_ray_bytes,
                 static_cast<double>(primary_rays) / (elapsed_ms * 1e3));

    print_alloc_stats(stderr);

    return 0;
}
