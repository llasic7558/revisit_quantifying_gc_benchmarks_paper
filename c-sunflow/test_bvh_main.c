#include "sunflow.h"
#include <assert.h>

static int tests_passed = 0;

static void test_bvh_build(void)
{
    Scene *scene = scene_create_cornell_box();
    assert(scene != NULL);
    assert(scene->num_triangles > 0);
    assert(scene->num_nodes > 0);
    printf("  Scene: %d triangles, %d BVH nodes\n",
           scene->num_triangles, scene->num_nodes);
    scene_free(scene);
    printf("  PASS: test_bvh_build\n");
    tests_passed++;
}

static void test_bvh_intersect_floor(void)
{
    Scene *scene = scene_create_cornell_box();
    /* Ray pointing down at the floor */
    Ray ray = {
        .origin = {2.5f, 3.0f, 2.5f},
        .dir = {0, -1, 0},
        .tmin = 1e-4f, .tmax = 1e6f
    };
    HitRecord hit = bvh_intersect(scene, &ray);
    assert(hit.hit);
    /* Should hit floor near y=0 */
    assert(hit.point.y < 0.1f);
    assert(hit.normal.y > 0.9f); /* Normal pointing up */
    scene_free(scene);
    printf("  PASS: test_bvh_intersect_floor\n");
    tests_passed++;
}

static void test_bvh_intersect_miss(void)
{
    Scene *scene = scene_create_cornell_box();
    /* Ray pointing away from scene */
    Ray ray = {
        .origin = {2.5f, 2.5f, 10.0f},
        .dir = {0, 0, 1},
        .tmin = 1e-4f, .tmax = 1e6f
    };
    HitRecord hit = bvh_intersect(scene, &ray);
    assert(!hit.hit);
    scene_free(scene);
    printf("  PASS: test_bvh_intersect_miss\n");
    tests_passed++;
}

static void test_bvh_intersect_sphere(void)
{
    Scene *scene = scene_create_cornell_box();
    /* Ray aimed at first sphere center */
    Vec3 sph_c = scene->spheres[0].center;
    Ray ray = {
        .origin = {sph_c.x, sph_c.y, 10.0f},
        .dir = {0, 0, -1},
        .tmin = 1e-4f, .tmax = 1e6f
    };
    HitRecord hit = bvh_intersect(scene, &ray);
    assert(hit.hit);
    assert(hit.material_id == scene->spheres[0].material_id);
    scene_free(scene);
    printf("  PASS: test_bvh_intersect_sphere\n");
    tests_passed++;
}

int main(void)
{
    printf("=== bvh.c tests ===\n");
    test_bvh_build();
    test_bvh_intersect_floor();
    test_bvh_intersect_miss();
    test_bvh_intersect_sphere();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
