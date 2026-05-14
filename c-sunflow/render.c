#include "sunflow.h"
#include <pthread.h>

/* Simple LCG random for shadow sampling (per-pixel seed) */
static inline float randf(uint32_t *state)
{
    *state = *state * 1103515245u + 12345u;
    return (float)(*state >> 16) / 65536.0f;
}

/* Refract a vector through a surface. Returns 0 for total internal reflection. */
static int refract(Vec3 incident, Vec3 normal, float ior_ratio, Vec3 *out)
{
    float cos_i = -vec3_dot(incident, normal);
    float sin2_t = ior_ratio * ior_ratio * (1.0f - cos_i * cos_i);
    if (sin2_t > 1.0f) return 0; /* Total internal reflection */
    float cos_t = sqrtf(1.0f - sin2_t);
    *out = vec3_add(vec3_scale(incident, ior_ratio),
                    vec3_scale(normal, ior_ratio * cos_i - cos_t));
    return 1;
}

/* Schlick's Fresnel approximation */
static float fresnel_schlick(float cos_i, float ior)
{
    float r0 = (1.0f - ior) / (1.0f + ior);
    r0 = r0 * r0;
    float x = 1.0f - fabsf(cos_i);
    return r0 + (1.0f - r0) * x * x * x * x * x;
}

Vec3 trace_ray(const RenderCtx *ctx, Ray ray, int depth)
{
    atomic_fetch_add_explicit(&wl_rays_cast, 1, memory_order_relaxed);
    if (depth <= 0)
        return vec3(0, 0, 0);

    HitRecord hit = bvh_intersect(ctx->scene, &ray);
    if (!hit.hit)
        return vec3(0.05f, 0.05f, 0.08f); /* Background / ambient */

    const Material *mat = &ctx->scene->materials[hit.material_id];
    Vec3 color = vec3(0, 0, 0);

    /* Ensure normal faces the ray */
    Vec3 N = hit.normal;
    int inside = 0;
    if (vec3_dot(N, ray.dir) > 0) {
        N = vec3_neg(N);
        inside = 1;
    }

    Vec3 hit_pt = vec3_add(hit.point, vec3_scale(N, 1e-4f)); /* Bias */

    /* ── Direct lighting (area light sampling) ───────────── */
    if (mat->transparency < 0.5f) {
        uint32_t seed = (uint32_t)((hit.point.x * 12345.6f + hit.point.y * 78901.2f +
                                     hit.point.z * 34567.8f + (float)depth) * 1000.0f);

        int num_samples = ctx->shadow_samples;
        Vec3 direct = vec3(0, 0, 0);

        for (int s = 0; s < num_samples; s++) {
            /* Random point on area light */
            float lx = ctx->scene->light_pos.x + (randf(&seed) - 0.5f) * ctx->scene->light_size;
            float lz = ctx->scene->light_pos.z + (randf(&seed) - 0.5f) * ctx->scene->light_size;
            Vec3 light_pt = vec3(lx, ctx->scene->light_pos.y, lz);

            Vec3 to_light = vec3_sub(light_pt, hit_pt);
            float dist = vec3_length(to_light);
            Vec3 L = vec3_scale(to_light, 1.0f / dist);

            /* Shadow test */
            Ray shadow_ray = {.origin = hit_pt, .dir = L, .tmin = 1e-4f, .tmax = dist - 1e-4f};
            HitRecord shadow_hit = bvh_intersect(ctx->scene, &shadow_ray);

            if (!shadow_hit.hit) {
                float NdotL = fmaxf(0.0f, vec3_dot(N, L));
                float atten = 1.0f / (dist * dist);

                /* Diffuse */
                Vec3 diff = vec3_scale(vec3_mul(mat->diffuse, ctx->scene->light_emission),
                                       NdotL * atten);
                /* Specular (Blinn-Phong) */
                Vec3 H = vec3_normalize(vec3_sub(L, ray.dir));
                float NdotH = fmaxf(0.0f, vec3_dot(N, H));
                float spec_val = powf(NdotH, mat->shininess);
                Vec3 spec = vec3_scale(vec3_mul(mat->specular, ctx->scene->light_emission),
                                       spec_val * atten);

                direct = vec3_add(direct, vec3_add(diff, spec));
            }
        }
        color = vec3_add(color, vec3_scale(direct, 1.0f / (float)num_samples));
    }

    /* ── Reflection ──────────────────────────────────────── */
    if (mat->reflectivity > 0.01f) {
        Vec3 refl_dir = vec3_reflect(ray.dir, N);
        Ray refl_ray = {.origin = hit_pt, .dir = refl_dir, .tmin = 1e-4f, .tmax = 1e6f};
        Vec3 refl_color = trace_ray(ctx, refl_ray, depth - 1);
        color = vec3_add(color, vec3_scale(refl_color, mat->reflectivity));
    }

    /* ── Refraction (glass) ──────────────────────────────── */
    if (mat->transparency > 0.01f) {
        float ior_ratio = inside ? mat->ior : (1.0f / mat->ior);
        float cos_i = vec3_dot(vec3_neg(ray.dir), N);
        float fr = fresnel_schlick(cos_i, mat->ior);

        Vec3 refr_dir;
        if (refract(ray.dir, N, ior_ratio, &refr_dir)) {
            Vec3 refr_origin = vec3_sub(hit.point, vec3_scale(N, 1e-4f));
            Ray refr_ray = {.origin = refr_origin, .dir = refr_dir, .tmin = 1e-4f, .tmax = 1e6f};
            Vec3 refr_color = trace_ray(ctx, refr_ray, depth - 1);

            /* Fresnel blend: reflect + transmit */
            Vec3 refl_dir = vec3_reflect(ray.dir, N);
            Ray refl_ray = {.origin = hit_pt, .dir = refl_dir, .tmin = 1e-4f, .tmax = 1e6f};
            Vec3 refl_color = trace_ray(ctx, refl_ray, depth - 1);

            Vec3 glass_color = vec3_add(vec3_scale(refl_color, fr),
                                        vec3_scale(refr_color, (1.0f - fr) * mat->transparency));
            color = vec3_add(color, glass_color);
        } else {
            /* Total internal reflection */
            Vec3 refl_dir = vec3_reflect(ray.dir, N);
            Ray refl_ray = {.origin = hit_pt, .dir = refl_dir, .tmin = 1e-4f, .tmax = 1e6f};
            Vec3 refl_color = trace_ray(ctx, refl_ray, depth - 1);
            color = vec3_add(color, vec3_scale(refl_color, mat->transparency));
        }
    }

    return color;
}

static void render_tile(RenderCtx *ctx, const Tile *tile)
{
    float inv_w = 1.0f / (float)ctx->width;
    float inv_h = 1.0f / (float)ctx->height;
    float aspect = (float)ctx->width / (float)ctx->height;
    float fov_scale = tanf(ctx->fov * 0.5f * 3.14159265f / 180.0f);

    for (int py = tile->y; py < tile->y + tile->h && py < ctx->height; py++) {
        for (int px = tile->x; px < tile->x + tile->w && px < ctx->width; px++) {
            /* Pixel center in [-1,1] */
            float u = (2.0f * ((float)px + 0.5f) * inv_w - 1.0f) * aspect * fov_scale;
            float v = (1.0f - 2.0f * ((float)py + 0.5f) * inv_h) * fov_scale;

            Vec3 dir = vec3_normalize(vec3_add(
                vec3_add(vec3_scale(ctx->cam_right, u), vec3_scale(ctx->cam_up, v)),
                ctx->cam_dir));

            Ray ray = {.origin = ctx->cam_pos, .dir = dir, .tmin = 1e-4f, .tmax = 1e6f};
            Vec3 color = trace_ray(ctx, ray, ctx->max_depth);
            atomic_fetch_add_explicit(&wl_pixels_shaded, 1, memory_order_relaxed);

            /* Gamma correction + clamp */
            color = vec3_clamp(color, 0.0f, 1.0f);
            int r = (int)(powf(color.x, 1.0f / 2.2f) * 255.0f + 0.5f);
            int g = (int)(powf(color.y, 1.0f / 2.2f) * 255.0f + 0.5f);
            int b = (int)(powf(color.z, 1.0f / 2.2f) * 255.0f + 0.5f);

            int idx = (py * ctx->width + px) * 3;
            ctx->framebuffer[idx + 0] = (uint8_t)(r > 255 ? 255 : r);
            ctx->framebuffer[idx + 1] = (uint8_t)(g > 255 ? 255 : g);
            ctx->framebuffer[idx + 2] = (uint8_t)(b > 255 ? 255 : b);
        }
    }
}

static void *render_worker(void *arg)
{
    RenderCtx *ctx = (RenderCtx *)arg;
    while (1) {
        int idx = atomic_fetch_add(&ctx->tile_cursor, 1);
        if (idx >= ctx->num_tiles) break;
        render_tile(ctx, &ctx->tiles[idx]);
    }
    return NULL;
}

void render_image(RenderCtx *ctx, int num_threads)
{
    /* Generate tiles */
    int tile_size = 32;
    int nx = (ctx->width + tile_size - 1) / tile_size;
    int ny = (ctx->height + tile_size - 1) / tile_size;
    ctx->num_tiles = nx * ny;
    ctx->tiles = TRACKED_MALLOC((size_t)ctx->num_tiles * sizeof(Tile));

    int ti = 0;
    for (int ty = 0; ty < ny; ty++)
        for (int tx = 0; tx < nx; tx++) {
            ctx->tiles[ti++] = (Tile){
                .x = tx * tile_size, .y = ty * tile_size,
                .w = tile_size, .h = tile_size
            };
        }

    atomic_store(&ctx->tile_cursor, 0);

    if (num_threads <= 1) {
        render_worker(ctx);
    } else {
        pthread_t *threads = malloc((size_t)num_threads * sizeof(pthread_t));
        for (int t = 0; t < num_threads; t++)
            pthread_create(&threads[t], NULL, render_worker, ctx);
        for (int t = 0; t < num_threads; t++)
            pthread_join(threads[t], NULL);
        free(threads);
    }

    TRACKED_FREE(ctx->tiles);
    ctx->tiles = NULL;
}
