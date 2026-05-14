#include "sunflow.h"

static int bvh_alloc_node(Scene *s)
{
    if (s->num_nodes == s->node_capacity) {
        s->node_capacity = s->node_capacity == 0 ? 256 : s->node_capacity * 2;
        s->nodes = TRACKED_REALLOC(s->nodes, (size_t)s->node_capacity * sizeof(BVHNode));
    }
    return s->num_nodes++;
}

/* Partition triangles along the longest axis using midpoint split */
static void bvh_build_recursive(Scene *s, int node_idx, int start, int count)
{
    BVHNode *node = &s->nodes[node_idx];
    node->left = -1;
    node->right = -1;
    node->tri_start = start;
    node->tri_count = count;

    /* Compute bounding box */
    AABB bbox = triangle_aabb(&s->triangles[s->tri_indices[start]]);
    for (int i = 1; i < count; i++)
        bbox = aabb_union(bbox, triangle_aabb(&s->triangles[s->tri_indices[start + i]]));
    node->bbox = bbox;

    if (count <= 4) return; /* Leaf */

    /* Find longest axis */
    Vec3 extent = vec3_sub(bbox.max, bbox.min);
    int axis = 0;
    if (extent.y > extent.x) axis = 1;
    if (extent.z > (axis == 0 ? extent.x : extent.y)) axis = 2;

    float mid;
    if (axis == 0) mid = (bbox.min.x + bbox.max.x) * 0.5f;
    else if (axis == 1) mid = (bbox.min.y + bbox.max.y) * 0.5f;
    else mid = (bbox.min.z + bbox.max.z) * 0.5f;

    /* Partition */
    int i = start, j = start + count - 1;
    while (i <= j) {
        Vec3 c = triangle_centroid(&s->triangles[s->tri_indices[i]]);
        float cv = (axis == 0) ? c.x : (axis == 1 ? c.y : c.z);
        if (cv < mid) {
            i++;
        } else {
            int tmp = s->tri_indices[i];
            s->tri_indices[i] = s->tri_indices[j];
            s->tri_indices[j] = tmp;
            j--;
        }
    }

    int left_count = i - start;
    if (left_count == 0 || left_count == count) {
        /* Degenerate midpoint split — fall back to median (split in half) */
        left_count = count / 2;
    }

    int left_idx = bvh_alloc_node(s);
    int right_idx = bvh_alloc_node(s);
    /* Re-fetch node pointer (realloc may have moved it) */
    node = &s->nodes[node_idx];
    node->left = left_idx;
    node->right = right_idx;
    node->tri_count = 0; /* Not a leaf */

    bvh_build_recursive(s, left_idx, start, left_count);
    bvh_build_recursive(s, right_idx, start + left_count, count - left_count);
}

void bvh_build(Scene *s)
{
    if (s->num_triangles == 0) return;

    /* Initialize index array */
    s->tri_indices = TRACKED_MALLOC((size_t)s->num_triangles * sizeof(int));
    for (int i = 0; i < s->num_triangles; i++)
        s->tri_indices[i] = i;

    s->num_nodes = 0;
    s->node_capacity = 0;
    int root = bvh_alloc_node(s);
    bvh_build_recursive(s, root, 0, s->num_triangles);
}

/* BVH traversal with stack */
HitRecord bvh_intersect(const Scene *s, const Ray *ray)
{
    HitRecord best = {.t = ray->tmax, .hit = 0};

    /* Also test spheres */
    for (int i = 0; i < s->num_spheres; i++) {
        atomic_fetch_add_explicit(&wl_ray_sphere_tests, 1, memory_order_relaxed);
        float t;
        Vec3 normal;
        if (ray_sphere(ray, &s->spheres[i], &t, &normal) && t < best.t) {
            best.t = t;
            best.normal = normal;
            best.point = vec3_add(ray->origin, vec3_scale(ray->dir, t));
            best.material_id = s->spheres[i].material_id;
            best.hit = 1;
        }
    }

    if (s->num_nodes == 0) return best;

    /* Iterative BVH traversal */
    int stack[64];
    int sp = 0;
    stack[sp++] = 0; /* root */

    Ray local_ray = *ray;
    local_ray.tmax = best.hit ? best.t : ray->tmax;

    while (sp > 0) {
        int ni = stack[--sp];
        const BVHNode *node = &s->nodes[ni];
        atomic_fetch_add_explicit(&wl_bvh_nodes_traversed, 1, memory_order_relaxed);

        if (!ray_aabb(&local_ray, &node->bbox))
            continue;

        if (node->tri_count > 0) {
            /* Leaf node */
            for (int i = 0; i < node->tri_count; i++) {
                int ti = s->tri_indices[node->tri_start + i];
                float t, u, v;
                atomic_fetch_add_explicit(&wl_ray_triangle_tests, 1, memory_order_relaxed);
                if (ray_triangle(&local_ray, &s->triangles[ti], &t, &u, &v) && t < best.t) {
                    best.t = t;
                    /* Interpolate normal */
                    const Triangle *tri = &s->triangles[ti];
                    float w = 1.0f - u - v;
                    best.normal = vec3_normalize(vec3_add(
                        vec3_add(vec3_scale(tri->n0, w), vec3_scale(tri->n1, u)),
                        vec3_scale(tri->n2, v)));
                    best.point = vec3_add(ray->origin, vec3_scale(ray->dir, t));
                    best.material_id = s->tri_materials[ti];
                    best.hit = 1;
                    local_ray.tmax = t;
                }
            }
        } else {
            /* Internal node */
            if (sp + 2 <= 64) {
                stack[sp++] = node->left;
                stack[sp++] = node->right;
            }
        }
    }

    return best;
}
