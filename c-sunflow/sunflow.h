#ifndef SUNFLOW_H
#define SUNFLOW_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <stdatomic.h>

/* ── Math Types (stack-allocated) ────────────────────────────────── */

typedef struct { float x, y, z; } Vec3;
typedef struct { Vec3 origin, dir; float tmin, tmax; } Ray;
typedef struct { Vec3 min, max; } AABB;

/* ── Vec3 inline ops ─────────────────────────────────────────────── */

static inline Vec3 vec3(float x, float y, float z) { return (Vec3){x, y, z}; }
static inline Vec3 vec3_add(Vec3 a, Vec3 b) { return (Vec3){a.x+b.x, a.y+b.y, a.z+b.z}; }
static inline Vec3 vec3_sub(Vec3 a, Vec3 b) { return (Vec3){a.x-b.x, a.y-b.y, a.z-b.z}; }
static inline Vec3 vec3_mul(Vec3 a, Vec3 b) { return (Vec3){a.x*b.x, a.y*b.y, a.z*b.z}; }
static inline Vec3 vec3_scale(Vec3 v, float s) { return (Vec3){v.x*s, v.y*s, v.z*s}; }
static inline float vec3_dot(Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline Vec3 vec3_cross(Vec3 a, Vec3 b) {
    return (Vec3){a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}
static inline float vec3_length(Vec3 v) { return sqrtf(vec3_dot(v, v)); }
static inline Vec3 vec3_normalize(Vec3 v) {
    float len = vec3_length(v);
    return len > 1e-8f ? vec3_scale(v, 1.0f / len) : v;
}
static inline Vec3 vec3_neg(Vec3 v) { return (Vec3){-v.x, -v.y, -v.z}; }
static inline Vec3 vec3_lerp(Vec3 a, Vec3 b, float t) {
    return vec3_add(vec3_scale(a, 1.0f - t), vec3_scale(b, t));
}
static inline float vec3_max_comp(Vec3 v) {
    float m = v.x > v.y ? v.x : v.y;
    return m > v.z ? m : v.z;
}
static inline Vec3 vec3_min(Vec3 a, Vec3 b) {
    return (Vec3){fminf(a.x,b.x), fminf(a.y,b.y), fminf(a.z,b.z)};
}
static inline Vec3 vec3_max(Vec3 a, Vec3 b) {
    return (Vec3){fmaxf(a.x,b.x), fmaxf(a.y,b.y), fmaxf(a.z,b.z)};
}
static inline Vec3 vec3_reflect(Vec3 v, Vec3 n) {
    return vec3_sub(v, vec3_scale(n, 2.0f * vec3_dot(v, n)));
}
static inline float clampf(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}
static inline Vec3 vec3_clamp(Vec3 v, float lo, float hi) {
    return (Vec3){clampf(v.x,lo,hi), clampf(v.y,lo,hi), clampf(v.z,lo,hi)};
}

/* ── Scene Geometry (heap-allocated) ─────────────────────────────── */

typedef struct {
    Vec3 v0, v1, v2;
    Vec3 n0, n1, n2;
} Triangle;

typedef struct {
    Vec3  center;
    float radius;
    int   material_id;
} Sphere;

typedef struct {
    Vec3  diffuse;
    Vec3  specular;
    float shininess;
    float reflectivity;
    float transparency;
    float ior;
} Material;

/* ── BVH ─────────────────────────────────────────────────────────── */

typedef struct {
    AABB bbox;
    int  left, right;
    int  tri_start, tri_count;
} BVHNode;

/* ── Scene ───────────────────────────────────────────────────────── */

typedef struct {
    Triangle *triangles;
    int       num_triangles;
    int      *tri_materials;
    Sphere   *spheres;
    int       num_spheres;
    BVHNode  *nodes;
    int       num_nodes;
    int       node_capacity;
    Material *materials;
    int       num_materials;
    Vec3      light_pos;
    Vec3      light_emission;
    float     light_size;
    /* Sorted triangle indices for BVH leaves */
    int      *tri_indices;
} Scene;

/* ── Hit record ──────────────────────────────────────────────────── */

typedef struct {
    float t;
    Vec3  normal;
    Vec3  point;
    int   material_id;
    int   hit;           /* 0 = miss */
} HitRecord;

/* ── Rendering ───────────────────────────────────────────────────── */

typedef struct { int x, y, w, h; } Tile;

typedef struct {
    const Scene *scene;
    uint8_t     *framebuffer;
    int          width, height;
    Tile        *tiles;
    int          num_tiles;
    atomic_int   tile_cursor;
    int          max_depth;
    int          shadow_samples;
    Vec3         cam_pos, cam_dir, cam_up, cam_right;
    float        fov;
} RenderCtx;

/* ── Function Prototypes ─────────────────────────────────────────── */

/* math3d.c */
int   ray_triangle(const Ray *ray, const Triangle *tri, float *t_out,
                   float *u_out, float *v_out);
int   ray_sphere(const Ray *ray, const Sphere *sph, float *t_out, Vec3 *normal_out);
int   ray_aabb(const Ray *ray, const AABB *box);
AABB  aabb_union(AABB a, AABB b);
AABB  triangle_aabb(const Triangle *tri);
Vec3  triangle_centroid(const Triangle *tri);

/* bvh.c */
void  bvh_build(Scene *scene);
HitRecord bvh_intersect(const Scene *scene, const Ray *ray);

/* scene.c */
Scene *scene_create_cornell_box(void);
void   scene_free(Scene *scene);

/* render.c */
void  render_image(RenderCtx *ctx, int num_threads);
Vec3  trace_ray(const RenderCtx *ctx, Ray ray, int depth);

/* teapot_data.c */
extern const float teapot_patches[32][4][4][3];
extern const int   teapot_num_patches;
void  tessellate_teapot(Triangle **out_tris, int *out_count,
                        int resolution, Vec3 offset, float scale);

/* ── Allocation tracking (same pattern as c-luindex) ─────────────── */

extern _Atomic long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern _Atomic long alloc_by_bucket[];
int size_to_bucket(size_t sz);

/* Workload counters */
extern _Atomic long wl_rays_cast;
extern _Atomic long wl_ray_triangle_tests;
extern _Atomic long wl_ray_sphere_tests;
extern _Atomic long wl_pixels_shaded;
extern _Atomic long wl_bvh_nodes_traversed;

static inline void *tracked_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)sz, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void *tracked_calloc(size_t n, size_t sz)
{
    void *p = calloc(n, sz);
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)(n * sz), memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(n * sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void *tracked_realloc(void *ptr, size_t sz)
{
    void *p = realloc(ptr, sz);
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)sz, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void tracked_free(void *ptr)
{
    if (track_allocs && ptr)
        atomic_fetch_add_explicit(&free_count, 1, memory_order_relaxed);
    free(ptr);
}

#define TRACKED_MALLOC(sz)       (track_allocs ? tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)    (track_allocs ? tracked_calloc(n, sz) : calloc(n, sz))
#define TRACKED_REALLOC(p, sz)   (track_allocs ? tracked_realloc(p, sz) : realloc(p, sz))
#define TRACKED_FREE(p)          (track_allocs ? tracked_free(p) : free(p))

#endif /* SUNFLOW_H */
