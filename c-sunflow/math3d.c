#include "sunflow.h"

/* Möller–Trumbore ray-triangle intersection */
int ray_triangle(const Ray *ray, const Triangle *tri, float *t_out,
                 float *u_out, float *v_out)
{
    Vec3 e1 = vec3_sub(tri->v1, tri->v0);
    Vec3 e2 = vec3_sub(tri->v2, tri->v0);
    Vec3 h = vec3_cross(ray->dir, e2);
    float a = vec3_dot(e1, h);
    if (fabsf(a) < 1e-8f) return 0;

    float f = 1.0f / a;
    Vec3 s = vec3_sub(ray->origin, tri->v0);
    float u = f * vec3_dot(s, h);
    if (u < 0.0f || u > 1.0f) return 0;

    Vec3 q = vec3_cross(s, e1);
    float v = f * vec3_dot(ray->dir, q);
    if (v < 0.0f || u + v > 1.0f) return 0;

    float t = f * vec3_dot(e2, q);
    if (t < ray->tmin || t > ray->tmax) return 0;

    *t_out = t;
    *u_out = u;
    *v_out = v;
    return 1;
}

/* Ray-sphere intersection (analytic) */
int ray_sphere(const Ray *ray, const Sphere *sph, float *t_out, Vec3 *normal_out)
{
    Vec3 oc = vec3_sub(ray->origin, sph->center);
    float b = vec3_dot(oc, ray->dir);
    float c = vec3_dot(oc, oc) - sph->radius * sph->radius;
    float disc = b * b - c;
    if (disc < 0.0f) return 0;

    float sq = sqrtf(disc);
    float t = -b - sq;
    if (t < ray->tmin || t > ray->tmax) {
        t = -b + sq;
        if (t < ray->tmin || t > ray->tmax) return 0;
    }

    *t_out = t;
    Vec3 p = vec3_add(ray->origin, vec3_scale(ray->dir, t));
    *normal_out = vec3_normalize(vec3_sub(p, sph->center));
    return 1;
}

/* Ray-AABB slab test */
int ray_aabb(const Ray *ray, const AABB *box)
{
    float tmin = ray->tmin, tmax = ray->tmax;

    float inv;
    float t1, t2, tlo, thi;

    inv = 1.0f / (fabsf(ray->dir.x) > 1e-8f ? ray->dir.x : 1e-8f);
    t1 = (box->min.x - ray->origin.x) * inv;
    t2 = (box->max.x - ray->origin.x) * inv;
    tlo = fminf(t1, t2); thi = fmaxf(t1, t2);
    tmin = fmaxf(tmin, tlo); tmax = fminf(tmax, thi);
    if (tmin > tmax) return 0;

    inv = 1.0f / (fabsf(ray->dir.y) > 1e-8f ? ray->dir.y : 1e-8f);
    t1 = (box->min.y - ray->origin.y) * inv;
    t2 = (box->max.y - ray->origin.y) * inv;
    tlo = fminf(t1, t2); thi = fmaxf(t1, t2);
    tmin = fmaxf(tmin, tlo); tmax = fminf(tmax, thi);
    if (tmin > tmax) return 0;

    inv = 1.0f / (fabsf(ray->dir.z) > 1e-8f ? ray->dir.z : 1e-8f);
    t1 = (box->min.z - ray->origin.z) * inv;
    t2 = (box->max.z - ray->origin.z) * inv;
    tlo = fminf(t1, t2); thi = fmaxf(t1, t2);
    tmin = fmaxf(tmin, tlo); tmax = fminf(tmax, thi);

    return tmin <= tmax;
}

AABB aabb_union(AABB a, AABB b)
{
    return (AABB){vec3_min(a.min, b.min), vec3_max(a.max, b.max)};
}

AABB triangle_aabb(const Triangle *tri)
{
    Vec3 lo = vec3_min(vec3_min(tri->v0, tri->v1), tri->v2);
    Vec3 hi = vec3_max(vec3_max(tri->v0, tri->v1), tri->v2);
    return (AABB){lo, hi};
}

Vec3 triangle_centroid(const Triangle *tri)
{
    return vec3_scale(vec3_add(vec3_add(tri->v0, tri->v1), tri->v2), 1.0f / 3.0f);
}
