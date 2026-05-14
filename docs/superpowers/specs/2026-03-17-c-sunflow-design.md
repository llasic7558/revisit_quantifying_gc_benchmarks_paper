# c-sunflow: C Implementation of DaCapo sunflow

## Purpose

C implementation of the DaCapo sunflow benchmark for the Hertz & Berger (OOPSLA 2005) replication study. Whitted-style ray tracer rendering a Cornell box with 2 Utah teapots and 2 glass spheres. Sunflow has 10,518 bytes/usec allocation rate (#4/20), 20% GC time (#4/22), and 711x memory turnover (#3/20).

## Architecture

```
Scene (hardcoded)                    Renderer
┌───────────────────────────┐        ┌─────────────────────────────┐
│ Cornell box walls (10 tri)│        │ Decompose image into tiles  │
│ 2 Utah teapots (~2K tri)  │──BVH──▶│ Spawn N worker threads      │
│ 2 glass spheres           │ build  │ Per tile, per pixel:        │
│ Area light                │        │   cast ray → intersect BVH  │
└───────────────────────────┘        │   shade (diffuse + specular)│
                                     │   shadow rays → area light  │
                                     │   reflection/refraction rays│
                                     │ Write PPM / print checksum  │
                                     └─────────────────────────────┘
```

## File Structure

```
benchmarks/c-sunflow/
├── Makefile           # Build system (mirrors c-luindex/c-lusearch pattern)
├── sunflow.h          # Math types, scene structs, prototypes, alloc tracking
├── sunflow.c          # Main: CLI, size presets, thread spawn, timing, output
├── math3d.c           # Vec3 ops, ray-triangle/sphere/AABB intersection
├── scene.c            # Cornell box construction, teapot tessellation, materials
├── bvh.c              # BVH build (SAH) + traversal
├── render.c           # Tile-based rendering, Whitted shading, shadows, reflection, refraction
├── teapot_data.c      # Static arrays: Utah teapot 32 Bezier patches
├── alloc_track.c      # Allocation tracking (copy from c-luindex)
├── benchmark.sh       # C vs Java comparison runner
├── test_math3d_main.c # Unit tests for math/intersection
├── test_bvh_main.c    # Unit tests for BVH build/traverse
├── test_render_main.c # Unit tests for shading/rendering
└── scratch/           # Output images
```

## Data Structures

### Math (stack-allocated)

```c
typedef struct { float x, y, z; } Vec3;
typedef struct { Vec3 origin, dir; float tmin, tmax; } Ray;
typedef struct { Vec3 min, max; } AABB;
```

### Scene Geometry (heap-allocated)

```c
typedef struct {
    Vec3 v0, v1, v2;         /* vertices */
    Vec3 n0, n1, n2;         /* per-vertex normals */
} Triangle;

typedef struct {
    Vec3 center;
    float radius;
    int material_id;
} Sphere;

typedef struct {
    Vec3 diffuse;
    Vec3 specular;
    float shininess;
    float reflectivity;       /* 0=matte, 1=mirror */
    float transparency;       /* 0=opaque, 1=glass */
    float ior;                /* index of refraction */
} Material;
```

### BVH

```c
typedef struct {
    AABB bbox;
    int left, right;          /* child indices (-1 for leaf) */
    int tri_start, tri_count; /* leaf: triangle range */
} BVHNode;
```

### Scene

```c
typedef struct {
    Triangle *triangles;
    int       num_triangles;
    int      *tri_materials;
    Sphere   *spheres;
    int       num_spheres;
    BVHNode  *nodes;
    int       num_nodes;
    Material *materials;
    int       num_materials;
    Vec3      light_pos;
    Vec3      light_emission;
    float     light_size;
} Scene;
```

### Rendering

```c
typedef struct { int x, y, w, h; } Tile;

typedef struct {
    const Scene *scene;
    uint8_t     *framebuffer;     /* RGB, width*height*3 */
    int          width, height;
    Tile        *tiles;
    int          num_tiles;
    _Atomic int  tile_cursor;     /* work-stealing */
    int          max_depth;
    Vec3         cam_pos, cam_dir, cam_up, cam_right;
    float        fov;
} RenderCtx;
```

## Shading Model

Whitted ray tracing:
- **Diffuse**: Lambertian (N dot L * diffuse_color)
- **Specular**: Blinn-Phong highlights
- **Shadows**: Shadow rays to area light (multiple samples for soft shadows)
- **Reflection**: Recursive ray for reflective surfaces
- **Refraction**: Snell's law through glass spheres, Fresnel mixing
- **Max depth**: 5 bounces (configurable)

## Threading Model

Work-stealing via atomic tile cursor. Tiles are 32x32 pixels.

```c
void *render_worker(void *arg) {
    RenderCtx *ctx = arg;
    while (1) {
        int idx = atomic_fetch_add(&ctx->tile_cursor, 1);
        if (idx >= ctx->num_tiles) break;
        render_tile(ctx, &ctx->tiles[idx]);
    }
}
```

No locks needed — framebuffer writes are non-overlapping per tile.

## CLI

```
./sunflow -s {small|default|large} [-n iters] [-t threads] [--output file.ppm] [--alloc-stats]
./sunflow <width> <height> [-t threads] [--output file.ppm] [--alloc-stats]
```

## Size Presets

| Size | Resolution | Default threads |
|------|-----------|-----------------|
| `small` | 32x32 | 1 |
| `default` | 1024x1024 | nproc |
| `large` | 4096x4096 | nproc |

## Teapot Geometry

Utah teapot defined as 32 Bezier patches (static control point arrays in `teapot_data.c`). Tessellated into triangles at scene build time with configurable resolution. Per-vertex normals computed from Bezier surface derivatives.

## Output

- **PPM**: Written on final iteration only (`P6` binary format)
- **Checksum**: FNV-1a hash of framebuffer, always printed for validation

## Allocation Pattern

- **One-time heap**: Triangle arrays, BVH nodes, materials, framebuffer, tile array
- **Per-iteration**: BVH rebuild, framebuffer clear
- **Stack (hot path)**: Vec3, Ray — idiomatic C, no heap pressure during rendering

Key contrast with Java: Ray/IntersectionState objects must be heap-allocated in Java but live on the stack in C. This demonstrates the benefit of explicit memory management for short-lived objects.
