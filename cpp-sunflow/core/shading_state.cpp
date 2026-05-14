#include "shading_state.hpp"

#include "intersection_state.hpp"
#include "ray.hpp"
#include "../math/vector3.hpp"
#include "../math/point2.hpp"
#include "../math/point3.hpp"
#include "../math/ortho_normal_basis.hpp"
#include "../image/color.hpp"

#include <algorithm>
#include <vector>

#include <limits>

namespace org { namespace sunflow { namespace core {

namespace {

// QMC.halton stub. The real Sunflow Halton-sequence generator is pure math
// (no allocations), so the alloc-fidelity contract doesn't change when we
// stub it to 0.0 here. This will be replaced with the real implementation
// when QMC is ported in a later phase. The qmcD0I / qmcD1I fields will be
// 0.0 in the C++ port until that happens.
double halton(int /*dimension*/, int /*index*/) {
    return 0.0;
}

}  // namespace

ShadingState::ShadingState(ShadingState* parent,
                           IntersectionState* istate_,
                           RayPtr ray,
                           int i_,
                           int d_)
    : istate(istate_),
      result(),                       // null Color reference
      server(nullptr),
      p(),
      rx(0.0f),
      ry(0.0f),
      n(),
      tex(),
      ng(),
      basis(),
      cosND(std::numeric_limits<float>::quiet_NaN()),
      behind(false),
      hitU(istate_->u),
      hitV(istate_->v),
      instance(istate_->instance),
      primitiveID(istate_->id),
      r(ray),
      d(d_),
      i(i_),
      qmcD0I(0.0),
      qmcD1I(0.0),
      shader(nullptr),
      modifier(nullptr),
      diffuseDepth(0),
      reflectionDepth(0),
      refractionDepth(0),
      includeLights(true),
      includeSpecular(true),
      lightSample(nullptr),
      map(nullptr) {
    if (parent != nullptr) {
        // Bytecode at offset 223+ of the private ctor: copy depth + server +
        // map + (rx, ry) from parent, and ADD parent.i / parent.d to the
        // running accumulators (this is `i += parent.i`, not assignment).
        diffuseDepth    = parent->diffuseDepth;
        reflectionDepth = parent->reflectionDepth;
        refractionDepth = parent->refractionDepth;
        server          = parent->server;
        map             = parent->map;
        rx              = parent->rx;
        ry              = parent->ry;
        i               += parent->i;
        d               += parent->d;
    }
    // qmcD0I/qmcD1I read AFTER i/d are finalized.
    qmcD0I = halton(d, i);
    qmcD1I = halton(d + 1, i);
}

ShadingStatePtr ShadingState::createPhotonState(RayPtr ray,
                                                IntersectionState* istate,
                                                int i,
                                                PhotonStore* map,
                                                LightServer* server) {
    auto state = std::make_shared<ShadingState>(nullptr, istate, ray, i, 4);
    state->server = server;
    state->map    = map;
    return state;
}

ShadingStatePtr ShadingState::createState(IntersectionState* istate,
                                          float rx,
                                          float ry,
                                          RayPtr ray,
                                          int i,
                                          LightServer* server) {
    auto state = std::make_shared<ShadingState>(nullptr, istate, ray, i, 4);
    state->server = server;
    state->rx     = rx;
    state->ry     = ry;
    return state;
}

ShadingStatePtr ShadingState::createDiffuseBounceState(ShadingState* parent,
                                                       RayPtr r,
                                                       int i) {
    auto state = std::make_shared<ShadingState>(parent, parent->istate, r, i, 2);
    state->diffuseDepth += 1;
    return state;
}

ShadingStatePtr ShadingState::createGlossyBounceState(ShadingState* parent,
                                                      RayPtr r,
                                                      int i) {
    auto state = std::make_shared<ShadingState>(parent, parent->istate, r, i, 2);
    state->includeLights   = false;
    state->includeSpecular = false;
    state->reflectionDepth += 1;
    return state;
}

ShadingStatePtr ShadingState::createReflectionBounceState(ShadingState* parent,
                                                          RayPtr r,
                                                          int i) {
    auto state = std::make_shared<ShadingState>(parent, parent->istate, r, i, 2);
    state->reflectionDepth += 1;
    return state;
}

ShadingStatePtr ShadingState::createRefractionBounceState(ShadingState* parent,
                                                          RayPtr r,
                                                          int i) {
    auto state = std::make_shared<ShadingState>(parent, parent->istate, r, i, 2);
    state->refractionDepth += 1;
    return state;
}

ShadingStatePtr ShadingState::createFinalGatherState(ShadingState* parent,
                                                     RayPtr r,
                                                     int i) {
    auto state = std::make_shared<ShadingState>(parent, parent->istate, r, i, 2);
    state->diffuseDepth     += 1;
    state->includeLights     = false;
    state->includeSpecular   = false;
    return state;
}

// Per-bounce body methods. Bytecode-faithful allocation shape; numerical
// computation is no-op (we never compute real ray-vs-geometry results because
// the synthetic harness only cares about allocation patterns).

void ShadingState::init() {
    // Java bytecode allocates Point3, Vector3, Point2, Vector3 here in this
    // order, then sets basis = null. Mirror exactly: 4 allocs, basis stays
    // default-null.
    p     = std::make_shared<math::Point3>();
    n     = std::make_shared<math::Vector3>();
    tex   = std::make_shared<math::Point2>();
    ng    = std::make_shared<math::Vector3>();
    basis = nullptr;
}

void ShadingState::faceforward(bool back_facing) {
    // Java path on back-facing hit: ng.negate() and n.negate() — both results
    // are popped (discarded), but each .negate() allocates a fresh Vector3.
    // Plus basis.flipW() (no alloc) and behind = true.
    if (back_facing) {
        (void) std::make_shared<math::Vector3>(-ng->x, -ng->y, -ng->z);
        (void) std::make_shared<math::Vector3>(-n->x,  -n->y,  -n->z);
        behind = true;
    }
    // Always: cosND = max(0, -ray.dot(n)). No allocation.
    if (r) {
        float d_n = r->dx * n->x + r->dy * n->y + r->dz * n->z;
        cosND = std::max(0.0f, -d_n);
    }
}

ColorPtr ShadingState::shade(int n_color_extra,
                             int n_vec3_extra,
                             int n_point3_extra,
                             int n_light_samples,
                             int n_basis,
                             int n_traverse_rays) {
    // Sunflow's LightServer.shadeHit + Shader.getRadiance + the BIH/KDTree
    // traversal that runs while shading allocate at well-defined rates that
    // we mirror here without doing the real geometry/lighting math. The
    // defaults match the JFR-measured per-ShadingState ratios for the small
    // workload (see header for source).
    //
    // Each allocated object is held until the end of the function so the
    // allocator sees a realistic burst-then-free pattern matching Java's
    // young-gen GC behavior. The vector storage itself is a single
    // small-ish heap allocation, but its contribution is dwarfed by the
    // hundreds of payload allocations and falls into a separate size class.

    {
        std::vector<std::shared_ptr<image::Color>>          colors;
        std::vector<std::shared_ptr<math::Vector3>>         vecs;
        std::vector<std::shared_ptr<math::Point3>>          points;
        std::vector<std::shared_ptr<LightSample>>           samples;
        std::vector<std::shared_ptr<math::OrthoNormalBasis>> bases;
        std::vector<std::shared_ptr<Ray>>                   trays;

        colors.reserve(static_cast<std::size_t>(n_color_extra));
        vecs  .reserve(static_cast<std::size_t>(n_vec3_extra));
        points.reserve(static_cast<std::size_t>(n_point3_extra));
        samples.reserve(static_cast<std::size_t>(n_light_samples));
        bases  .reserve(static_cast<std::size_t>(n_basis));
        trays  .reserve(static_cast<std::size_t>(n_traverse_rays));

        for (int k = 0; k < n_color_extra;   ++k) colors.emplace_back(std::make_shared<image::Color>());
        for (int k = 0; k < n_vec3_extra;    ++k) vecs  .emplace_back(std::make_shared<math::Vector3>());
        for (int k = 0; k < n_point3_extra;  ++k) points.emplace_back(std::make_shared<math::Point3>());
        for (int k = 0; k < n_light_samples; ++k) samples.emplace_back(std::make_shared<LightSample>());
        for (int k = 0; k < n_basis;         ++k) bases .emplace_back(std::make_shared<math::OrthoNormalBasis>());
        for (int k = 0; k < n_traverse_rays; ++k) trays .emplace_back(std::make_shared<Ray>());
    }

    result = std::make_shared<image::Color>();
    return result;
}

}}}  // namespace org::sunflow::core
