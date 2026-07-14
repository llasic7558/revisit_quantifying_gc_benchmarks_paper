#include "shading_state.hpp"

#include "intersection_state.hpp"
#include "ray.hpp"
#include "../math/vector3.hpp"
#include "../math/point2.hpp"
#include "../math/point3.hpp"
#include "../math/ortho_normal_basis.hpp"
#include "../math/qmc.hpp"
#include "../image/color.hpp"

#include <algorithm>
#include <cmath>
#include <vector>
#include <utility>

#include <limits>

namespace org { namespace sunflow { namespace core {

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
      bias(0.001f),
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
      map(nullptr),
      lightSamples() {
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
    qmcD0I = math::QMC::halton(d, i);
    qmcD1I = math::QMC::halton(d + 1, i);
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
    p     = std::make_shared<math::Point3>();
    n     = std::make_shared<math::Vector3>();
    tex   = std::make_shared<math::Point2>();
    ng    = std::make_shared<math::Vector3>();
    basis = nullptr;
    shader = nullptr;
    modifier = nullptr;
    cosND = std::numeric_limits<float>::quiet_NaN();
    bias = 0.001f;
    behind = false;
    if (r) {
        r->getPoint(p);
    }
}

void ShadingState::faceforward(bool back_facing) {
    // Java path on back-facing hit: ng.negate(), n.negate(),
    // basis.flipW(), and behind = true.
    if (back_facing) {
        if (ng) {
            ng->negate();
        }
        if (n) {
            n->negate();
        }
        if (basis) {
            basis->flipW();
        }
        behind = true;
    }
    // Always: cosND = max(0, -ray.dot(n)). No allocation.
    if (r && n) {
        float d_n = r->dx * n->x + r->dy * n->y + r->dz * n->z;
        cosND = std::max(0.0f, -d_n);
    }
    if (p && ng) {
        p->x += bias * ng->x;
        p->y += bias * ng->y;
        p->z += bias * ng->z;
    }
}

void ShadingState::correctShadingNormal() {
    if (n && ng && math::Vector3::dot(*n, *ng) < 0.0f) {
        n->negate();
        if (basis) {
            basis->flipW();
        }
    }
}

void ShadingState::faceforward() {
    bool backFacing = false;
    if (r && ng) {
        backFacing = r->dot(*ng) > 0.0f;
    }
    faceforward(backFacing);
}

Point3Ptr ShadingState::getPoint() const {
    return p;
}

void ShadingState::setPoint(Point3Ptr point) {
    p = std::move(point);
}

Vector3Ptr ShadingState::getNormal() const {
    return n;
}

void ShadingState::setNormal(Vector3Ptr normal) {
    n = std::move(normal);
}

Vector3Ptr ShadingState::getGeoNormal() const {
    return ng;
}

void ShadingState::setGeoNormal(Vector3Ptr normal) {
    ng = std::move(normal);
}

Point2Ptr ShadingState::getUV() const {
    return tex;
}

void ShadingState::setUV(Point2Ptr uv) {
    tex = std::move(uv);
}

OrthoNormalBasisPtr ShadingState::getBasis() const {
    return basis;
}

void ShadingState::setBasis(OrthoNormalBasisPtr basis_) {
    basis = std::move(basis_);
}

ColorPtr ShadingState::getResult() const {
    return result;
}

void ShadingState::setResult(ColorPtr result_) {
    result = std::move(result_);
}

Shader* ShadingState::getShader() const {
    return shader;
}

void ShadingState::setShader(Shader* shader_) {
    shader = shader_;
}

Modifier* ShadingState::getModifier() const {
    return modifier;
}

void ShadingState::setModifier(Modifier* modifier_) {
    modifier = modifier_;
}

RayPtr ShadingState::getRay() const {
    return r;
}

float ShadingState::getCosND() const {
    return cosND;
}

int ShadingState::getDiffuseDepth() const {
    return diffuseDepth;
}

int ShadingState::getReflectionDepth() const {
    return reflectionDepth;
}

int ShadingState::getRefractionDepth() const {
    return refractionDepth;
}

bool ShadingState::isBehind() const {
    return behind;
}

bool ShadingState::includeSpecularEnabled() const {
    return includeSpecular;
}

double ShadingState::getRandom(int j, int dim) const {
    if (dim == 0) {
        return math::QMC::mod1(qmcD0I + math::QMC::halton(0, j));
    }
    if (dim == 1) {
        return math::QMC::mod1(qmcD1I + math::QMC::halton(1, j));
    }
    return math::QMC::mod1(math::QMC::halton(d + dim, i) + math::QMC::halton(dim, j));
}

double ShadingState::getRandom(int j, int dim, int n) const {
    if (n <= 0) {
        return getRandom(j, dim);
    }
    if (dim == 0) {
        return math::QMC::mod1(qmcD0I + static_cast<double>(j) / static_cast<double>(n));
    }
    if (dim == 1) {
        return math::QMC::mod1(qmcD1I + math::QMC::halton(0, j));
    }
    return math::QMC::mod1(math::QMC::halton(d + dim, i) + math::QMC::halton(dim - 1, j));
}

void ShadingState::addSample(const LightSample& sample) {
    if (!sample.isValid()) {
        return;
    }
    lightSamples.insert(lightSamples.begin(), sample);
    lightSample = &lightSamples.front();
}

void ShadingState::clearLightSamples() {
    lightSamples.clear();
    lightSample = nullptr;
}

const std::vector<LightSample>& ShadingState::getLightSamples() const {
    return lightSamples;
}

std::vector<LightSample>& ShadingState::mutableLightSamples() {
    return lightSamples;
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
