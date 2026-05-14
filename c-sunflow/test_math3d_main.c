#include "sunflow.h"
#include <assert.h>

static int tests_passed = 0;

static void test_vec3_ops(void)
{
    Vec3 a = vec3(1, 2, 3), b = vec3(4, 5, 6);
    Vec3 c = vec3_add(a, b);
    assert(fabsf(c.x - 5.0f) < 1e-6f);
    assert(fabsf(c.y - 7.0f) < 1e-6f);
    assert(fabsf(c.z - 9.0f) < 1e-6f);

    Vec3 d = vec3_cross(vec3(1,0,0), vec3(0,1,0));
    assert(fabsf(d.z - 1.0f) < 1e-6f);

    Vec3 n = vec3_normalize(vec3(3, 0, 0));
    assert(fabsf(n.x - 1.0f) < 1e-6f);
    assert(fabsf(vec3_length(n) - 1.0f) < 1e-6f);

    printf("  PASS: test_vec3_ops\n");
    tests_passed++;
}

static void test_ray_triangle_hit(void)
{
    Triangle tri = {
        .v0 = {0, 0, 0}, .v1 = {1, 0, 0}, .v2 = {0, 1, 0},
        .n0 = {0, 0, 1}, .n1 = {0, 0, 1}, .n2 = {0, 0, 1}
    };
    Ray ray = {.origin = {0.2f, 0.2f, 1.0f}, .dir = {0, 0, -1}, .tmin = 0, .tmax = 100};
    float t, u, v;
    int hit = ray_triangle(&ray, &tri, &t, &u, &v);
    assert(hit);
    assert(fabsf(t - 1.0f) < 1e-4f);
    printf("  PASS: test_ray_triangle_hit\n");
    tests_passed++;
}

static void test_ray_triangle_miss(void)
{
    Triangle tri = {
        .v0 = {0, 0, 0}, .v1 = {1, 0, 0}, .v2 = {0, 1, 0},
        .n0 = {0, 0, 1}, .n1 = {0, 0, 1}, .n2 = {0, 0, 1}
    };
    Ray ray = {.origin = {5, 5, 1}, .dir = {0, 0, -1}, .tmin = 0, .tmax = 100};
    float t, u, v;
    int hit = ray_triangle(&ray, &tri, &t, &u, &v);
    assert(!hit);
    printf("  PASS: test_ray_triangle_miss\n");
    tests_passed++;
}

static void test_ray_sphere(void)
{
    Sphere sph = {.center = {0, 0, 0}, .radius = 1.0f, .material_id = 0};
    Ray ray = {.origin = {0, 0, 5}, .dir = {0, 0, -1}, .tmin = 0, .tmax = 100};
    float t;
    Vec3 normal;
    int hit = ray_sphere(&ray, &sph, &t, &normal);
    assert(hit);
    assert(fabsf(t - 4.0f) < 1e-4f);
    assert(fabsf(normal.z - 1.0f) < 1e-4f);
    printf("  PASS: test_ray_sphere\n");
    tests_passed++;
}

static void test_ray_aabb(void)
{
    AABB box = {.min = {-1, -1, -1}, .max = {1, 1, 1}};
    Ray hit_ray = {.origin = {0, 0, 5}, .dir = {0, 0, -1}, .tmin = 0, .tmax = 100};
    assert(ray_aabb(&hit_ray, &box));

    Ray miss_ray = {.origin = {5, 5, 5}, .dir = {0, 0, -1}, .tmin = 0, .tmax = 100};
    assert(!ray_aabb(&miss_ray, &box));

    printf("  PASS: test_ray_aabb\n");
    tests_passed++;
}

int main(void)
{
    printf("=== math3d.c tests ===\n");
    test_vec3_ops();
    test_ray_triangle_hit();
    test_ray_triangle_miss();
    test_ray_sphere();
    test_ray_aabb();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
