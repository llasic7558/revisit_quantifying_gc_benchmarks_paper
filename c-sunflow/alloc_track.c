#include <stddef.h>
#include <stdatomic.h>

_Atomic long alloc_count = 0;
_Atomic long alloc_bytes = 0;
_Atomic long free_count  = 0;
int  track_allocs = 0;
_Atomic long alloc_by_bucket[8];

/* Workload counters */
_Atomic long wl_rays_cast = 0;
_Atomic long wl_ray_triangle_tests = 0;
_Atomic long wl_ray_sphere_tests = 0;
_Atomic long wl_pixels_shaded = 0;
_Atomic long wl_bvh_nodes_traversed = 0;

int size_to_bucket(size_t sz)
{
    if (sz <= 16)   return 0;
    if (sz <= 32)   return 1;
    if (sz <= 64)   return 2;
    if (sz <= 128)  return 3;
    if (sz <= 256)  return 4;
    if (sz <= 512)  return 5;
    if (sz <= 1024) return 6;
    return 7;
}
