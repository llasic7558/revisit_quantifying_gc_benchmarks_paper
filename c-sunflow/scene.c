#include "sunflow.h"

/* Add triangles to scene, growing arrays as needed */
static void scene_add_triangles(Scene *s, const Triangle *tris, int count, int mat_id)
{
    int new_count = s->num_triangles + count;
    s->triangles = TRACKED_REALLOC(s->triangles, (size_t)new_count * sizeof(Triangle));
    s->tri_materials = TRACKED_REALLOC(s->tri_materials, (size_t)new_count * sizeof(int));
    memcpy(&s->triangles[s->num_triangles], tris, (size_t)count * sizeof(Triangle));
    for (int i = 0; i < count; i++)
        s->tri_materials[s->num_triangles + i] = mat_id;
    s->num_triangles = new_count;
}

static void scene_add_quad(Scene *s, Vec3 v0, Vec3 v1, Vec3 v2, Vec3 v3,
                           Vec3 normal, int mat_id)
{
    Triangle tris[2] = {
        {v0, v1, v2, normal, normal, normal},
        {v0, v2, v3, normal, normal, normal}
    };
    scene_add_triangles(s, tris, 2, mat_id);
}

Scene *scene_create_cornell_box(void)
{
    Scene *s = TRACKED_CALLOC(1, sizeof(Scene));

    /* Materials */
    s->num_materials = 6;
    s->materials = TRACKED_MALLOC((size_t)s->num_materials * sizeof(Material));

    /* 0: White diffuse (floor, ceiling, back wall) */
    s->materials[0] = (Material){
        .diffuse = {0.75f, 0.75f, 0.75f}, .specular = {0,0,0},
        .shininess = 0, .reflectivity = 0, .transparency = 0, .ior = 1
    };
    /* 1: Red diffuse (left wall) */
    s->materials[1] = (Material){
        .diffuse = {0.75f, 0.15f, 0.15f}, .specular = {0,0,0},
        .shininess = 0, .reflectivity = 0, .transparency = 0, .ior = 1
    };
    /* 2: Green diffuse (right wall) */
    s->materials[2] = (Material){
        .diffuse = {0.15f, 0.75f, 0.15f}, .specular = {0,0,0},
        .shininess = 0, .reflectivity = 0, .transparency = 0, .ior = 1
    };
    /* 3: Shiny teapot (reflective) */
    s->materials[3] = (Material){
        .diffuse = {0.6f, 0.6f, 0.7f}, .specular = {1.0f, 1.0f, 1.0f},
        .shininess = 64, .reflectivity = 0.4f, .transparency = 0, .ior = 1
    };
    /* 4: Glass sphere */
    s->materials[4] = (Material){
        .diffuse = {0.1f, 0.1f, 0.1f}, .specular = {1.0f, 1.0f, 1.0f},
        .shininess = 128, .reflectivity = 0.1f, .transparency = 0.9f, .ior = 1.5f
    };
    /* 5: Light material (emissive, not used for shading) */
    s->materials[5] = (Material){
        .diffuse = {1,1,1}, .specular = {0,0,0},
        .shininess = 0, .reflectivity = 0, .transparency = 0, .ior = 1
    };

    /* Cornell box dimensions: 0..5 on each axis */
    float lo = 0.0f, hi = 5.0f;

    /* Floor (y=0) */
    scene_add_quad(s,
        vec3(lo,lo,lo), vec3(hi,lo,lo), vec3(hi,lo,hi), vec3(lo,lo,hi),
        vec3(0,1,0), 0);
    /* Ceiling (y=5) */
    scene_add_quad(s,
        vec3(lo,hi,hi), vec3(hi,hi,hi), vec3(hi,hi,lo), vec3(lo,hi,lo),
        vec3(0,-1,0), 0);
    /* Back wall (z=0) */
    scene_add_quad(s,
        vec3(lo,lo,lo), vec3(lo,hi,lo), vec3(hi,hi,lo), vec3(hi,lo,lo),
        vec3(0,0,1), 0);
    /* Left wall (x=0) — red */
    scene_add_quad(s,
        vec3(lo,lo,hi), vec3(lo,hi,hi), vec3(lo,hi,lo), vec3(lo,lo,lo),
        vec3(1,0,0), 1);
    /* Right wall (x=5) — green */
    scene_add_quad(s,
        vec3(hi,lo,lo), vec3(hi,hi,lo), vec3(hi,hi,hi), vec3(hi,lo,hi),
        vec3(-1,0,0), 2);

    /* Teapot 1: left side */
    Triangle *teapot_tris;
    int teapot_count;
    tessellate_teapot(&teapot_tris, &teapot_count, 4,
                      vec3(1.5f, 0.0f, 2.0f), 0.4f);
    scene_add_triangles(s, teapot_tris, teapot_count, 3);
    TRACKED_FREE(teapot_tris);

    /* Teapot 2: right side */
    tessellate_teapot(&teapot_tris, &teapot_count, 4,
                      vec3(3.5f, 0.0f, 1.5f), 0.35f);
    scene_add_triangles(s, teapot_tris, teapot_count, 3);
    TRACKED_FREE(teapot_tris);

    /* Glass spheres */
    s->num_spheres = 2;
    s->spheres = TRACKED_MALLOC((size_t)s->num_spheres * sizeof(Sphere));
    s->spheres[0] = (Sphere){.center = {1.5f, 0.8f, 3.5f}, .radius = 0.6f, .material_id = 4};
    s->spheres[1] = (Sphere){.center = {3.5f, 0.6f, 3.0f}, .radius = 0.5f, .material_id = 4};

    /* Area light (on ceiling) */
    s->light_pos = vec3(2.5f, 4.95f, 2.5f);
    s->light_emission = vec3(15.0f, 15.0f, 15.0f);
    s->light_size = 1.0f;

    /* Build BVH */
    bvh_build(s);

    return s;
}

void scene_free(Scene *s)
{
    if (!s) return;
    TRACKED_FREE(s->triangles);
    TRACKED_FREE(s->tri_materials);
    TRACKED_FREE(s->spheres);
    TRACKED_FREE(s->nodes);
    TRACKED_FREE(s->materials);
    TRACKED_FREE(s->tri_indices);
    TRACKED_FREE(s);
}
