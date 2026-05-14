#include "math/ortho_normal_basis.hpp"
#include "math/vector3.hpp"
#include "alloc_track.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using org::sunflow::math::OrthoNormalBasis;
using org::sunflow::math::Vector3;
using org::sunflow::OrthoNormalBasisPtr;
using org::sunflow::Vector3Ptr;

static int failures = 0;

static bool nearly(float a, float b, float eps = 1e-5f) {
    return std::fabs(a - b) <= eps;
}
static void check(bool cond, const char* label) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s]\n", label);
        ++failures;
    }
}

static void check_orthonormal(const OrthoNormalBasis& onb, const char* label) {
    check(nearly(onb.u->lengthSquared(), 1.0f, 1e-4f),
          (std::string("|u|=1: ") + label).c_str());
    check(nearly(onb.v->lengthSquared(), 1.0f, 1e-4f),
          (std::string("|v|=1: ") + label).c_str());
    check(nearly(onb.w->lengthSquared(), 1.0f, 1e-4f),
          (std::string("|w|=1: ") + label).c_str());
    check(nearly(Vector3::dot(*onb.u, *onb.v), 0.0f, 1e-4f),
          (std::string("u.v=0: ") + label).c_str());
    check(nearly(Vector3::dot(*onb.u, *onb.w), 0.0f, 1e-4f),
          (std::string("u.w=0: ") + label).c_str());
    check(nearly(Vector3::dot(*onb.v, *onb.w), 0.0f, 1e-4f),
          (std::string("v.w=0: ") + label).c_str());
}

int main() {
    // ---- numerical correctness --------------------------------------------
    {
        Vector3 w(0.0f, 0.0f, 5.0f);  // not unit length
        OrthoNormalBasisPtr onb = OrthoNormalBasis::makeFromW(w);
        check_orthonormal(*onb, "makeFromW(z)");
        // W should be normalized to (0,0,1).
        check(nearly(onb->w->z, 1.0f) && nearly(onb->w->x, 0.0f) && nearly(onb->w->y, 0.0f),
              "makeFromW: w normalized");
    }
    {
        Vector3 w(1.0f, 0.0f, 0.0f);
        OrthoNormalBasisPtr onb = OrthoNormalBasis::makeFromW(w);
        check_orthonormal(*onb, "makeFromW(x)");
    }
    {
        Vector3 w(1.0f, 2.0f, 3.0f);
        Vector3 vHint(0.0f, 1.0f, 0.0f);
        OrthoNormalBasisPtr onb = OrthoNormalBasis::makeFromWV(w, vHint);
        check_orthonormal(*onb, "makeFromWV(arbitrary)");
    }
    {
        // Round-trip transform/untransform should be identity for an
        // orthonormal basis.
        Vector3 wAxis(0.0f, 0.0f, 1.0f);
        auto onb = OrthoNormalBasis::makeFromW(wAxis);
        Vector3 input(0.3f, -0.5f, 0.8f);
        Vector3Ptr world = onb->transform(input);
        Vector3Ptr local = onb->untransform(*world);
        check(nearly(local->x, input.x, 1e-4f) &&
              nearly(local->y, input.y, 1e-4f) &&
              nearly(local->z, input.z, 1e-4f),
              "untransform(transform(x)) ≈ x");
    }

    // ---- allocation behavior ----------------------------------------------
    Vector3 wAxis(0.0f, 0.0f, 1.0f);
    auto onb = OrthoNormalBasis::makeFromW(wAxis);
    Vector3 a(1.0f, 2.0f, 3.0f);
    auto out = std::make_shared<Vector3>();

    track_allocs = 1;

    long base = alloc_count.load();
    // No-arg transform allocates a new Vector3.
    auto t = onb->transform(a);
    auto u = onb->untransform(a);
    long after_no_out = alloc_count.load() - base;
    check(after_no_out >= 2, "no-out transform/untransform allocate >= 2");

    long mid = alloc_count.load();
    // Out-param transform does not allocate.
    onb->transform(a, out);
    onb->untransform(a, out);
    long after_out = alloc_count.load() - mid;
    check(after_out == 0, "out-param transform/untransform do not allocate");

    track_allocs = 0;

    std::fprintf(stderr, "OrthoNormalBasis alloc-stats:\n");
    print_alloc_stats(stderr);

    if (failures) {
        std::fprintf(stderr, "%d OrthoNormalBasis failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "All OrthoNormalBasis tests passed\n");
    return 0;
}
