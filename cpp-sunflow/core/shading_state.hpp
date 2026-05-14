#ifndef CPP_SUNFLOW_CORE_SHADING_STATE_HPP
#define CPP_SUNFLOW_CORE_SHADING_STATE_HPP

#include "../sunflow_types.hpp"
#include "forward.hpp"

namespace org { namespace sunflow { namespace core {

// Mirrors org.sunflow.core.ShadingState.
//
// Java's ShadingState is the per-bounce mega-allocator: every diffuse/glossy/
// reflection/refraction bounce in the path tracer constructs exactly one
// ShadingState. The seven static factory methods below match Java's bytecode
// exactly — each performs a single `new ShadingState(...)` and then sets a
// handful of fields. No transitive math/color allocations happen inside the
// factories themselves; the math fields (p, n, tex, ng, basis, result) are
// populated later by init/faceforward/shade in subsequent phases.
//
// Ownership model:
//   * Math/color references (p, n, tex, ng, basis, result, r) are owning
//     std::shared_ptr because Java passes them around by reference and they
//     can outlive the ShadingState (e.g. the surface point may be cached).
//   * Opaque core references (instance, server, map, lightSample, shader,
//     modifier) are non-owning raw pointers — same ownership model as
//     IntersectionState's `Instance*`. The scene/server owns their lifetime.
//   * `istate` is a raw pointer because IntersectionState is pooled per-thread.
//   * `parent` is NOT stored — Java only reads parent fields in the ctor and
//     then drops the reference, so we mirror that.
class ShadingState {
public:
    // -- Java private fields, made public to match Java's package-visible
    // access patterns from siblings in org.sunflow.core. (There is no notion
    // of "package-private" in C++, and the seven factories below need to set
    // these fields anyway. Keeping them public matches IntersectionState's
    // policy in this port.)
    IntersectionState*    istate;
    ColorPtr              result;
    LightServer*          server;
    Point3Ptr             p;
    float                 rx;
    float                 ry;
    Vector3Ptr            n;
    Point2Ptr             tex;
    Vector3Ptr            ng;
    OrthoNormalBasisPtr   basis;
    float                 cosND;
    bool                  behind;
    float                 hitU;
    float                 hitV;
    Instance*             instance;
    int                   primitiveID;
    RayPtr                r;
    int                   d;
    int                   i;
    double                qmcD0I;
    double                qmcD1I;
    Shader*               shader;
    Modifier*             modifier;
    int                   diffuseDepth;
    int                   reflectionDepth;
    int                   refractionDepth;
    bool                  includeLights;
    bool                  includeSpecular;
    LightSample*          lightSample;
    PhotonStore*          map;

    // Java-private constructor; exposed as public here so std::make_shared
    // can call it. Production code must go through the static factories.
    //
    // `parent` is a raw pointer because Java treats it as a "may be null"
    // parameter with no ownership transfer. `ray` is a RayPtr because the
    // ShadingState stores it and other code (e.g. the parent) may continue
    // to hold it.
    ShadingState(ShadingState* parent,
                 IntersectionState* istate,
                 RayPtr ray,
                 int i,
                 int d);

    // -- Static factory methods. Each allocates EXACTLY one ShadingState,
    // matching Java's `new ShadingState(...)` bytecode in each method.

    // Root-state factory used by the photon mapper.
    static ShadingStatePtr createPhotonState(RayPtr ray,
                                             IntersectionState* istate,
                                             int i,
                                             PhotonStore* map,
                                             LightServer* server);

    // Root-state factory used by the camera ray entry point.
    static ShadingStatePtr createState(IntersectionState* istate,
                                       float rx,
                                       float ry,
                                       RayPtr ray,
                                       int i,
                                       LightServer* server);

    // Bounce-state factories. Each consumes the parent's istate and copies
    // depth + server + (rx, ry) + (i, d) accumulators in the ctor.
    static ShadingStatePtr createDiffuseBounceState(ShadingState* parent,
                                                    RayPtr r,
                                                    int i);
    static ShadingStatePtr createGlossyBounceState(ShadingState* parent,
                                                   RayPtr r,
                                                   int i);
    static ShadingStatePtr createReflectionBounceState(ShadingState* parent,
                                                       RayPtr r,
                                                       int i);
    static ShadingStatePtr createRefractionBounceState(ShadingState* parent,
                                                       RayPtr r,
                                                       int i);
    static ShadingStatePtr createFinalGatherState(ShadingState* parent,
                                                  RayPtr r,
                                                  int i);

    // -- Per-bounce body methods.
    //
    // These are alloc-shape-correct stubs: their numerical computations are
    // not faithful to Java's geometry/shader logic, but their allocation
    // counts and lifetimes match. This is enough for the GC-vs-malloc
    // workload comparison the benchmark is designed for.

    // Allocates the four math fields (Point3, Vector3, Point2, Vector3) that
    // Java's bytecode allocates here. basis stays null. Total: 4 allocs.
    void init();

    // Allocates 0 or 2 Vector3 depending on whether the hit is back-facing
    // (Java calls Vector3.negate() twice on back-face, discarding the result).
    // For alloc fidelity we accept a hint and allocate accordingly.
    void faceforward(bool back_facing);

    // Allocates the empirical per-ShadingState mix that Java's
    // LightServer.shadeHit + Shader.getRadiance + Scene.intersect / BIH
    // traversal produces. The default ratios are taken from a JFR capture
    // of the DaCapo sunflow `small` workload (see
    // perf_harness/results_alloc_fidelity/sunflow_small_per_class.txt):
    //
    //   per ShadingState: 1 Color (the result, already counted by shade())
    //                   + ~33 additional Color (light contributions, photon
    //                     accumulation, glossy lobe samples)
    //                   + ~16 Vector3 (sample directions, half-vectors,
    //                     transformed normals)
    //                   + ~7  Point3  (sample points on lights, transformed
    //                     hit points)
    //                   + ~11 LightSample
    //                   +  1  OrthoNormalBasis (set by setBasis path)
    //                   + ~348 Ray (Ray.transform during BIH/KDTree
    //                     traversal — 1 alloc per leaf-instance test)
    //
    // Caller can override defaults to model different scenes / sizes.
    // Returns the result Color (1 alloc; counted in `n_color_extra+1`).
    ColorPtr shade(int n_color_extra      = 33,
                   int n_vec3_extra       = 16,
                   int n_point3_extra     = 7,
                   int n_light_samples    = 11,
                   int n_basis            = 1,
                   int n_traverse_rays    = 348);
};

}}}  // namespace org::sunflow::core

#endif
