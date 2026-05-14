#include "sunflow.h"
#include <time.h>
#include <pthread.h>

#define NUM_SIZE_BUCKETS 8
static const char *bucket_labels[NUM_SIZE_BUCKETS] = {
    "0-16", "17-32", "33-64", "65-128", "129-256", "257-512", "513-1024", "1025+"
};

static long counter_load(const _Atomic long *value)
{
    return atomic_load_explicit(value, memory_order_relaxed);
}

static void usage(const char *prog)
{
    fprintf(stderr, "Usage: %s (-s <size> | <width> <height>) [options]\n", prog);
    fprintf(stderr, "\nPreset mode:\n");
    fprintf(stderr, "  -s <size>          Use preset: small, default, large\n");
    fprintf(stderr, "\nManual mode:\n");
    fprintf(stderr, "  <width> <height>   Image dimensions\n");
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -n <N>             Number of iterations (default: 1)\n");
    fprintf(stderr, "  -t <N>             Number of threads (default: 1)\n");
    fprintf(stderr, "  --output <f.ppm>   Write PPM image on final iteration\n");
    fprintf(stderr, "  --shadow-samples <N> Shadow rays per light sample (default: 4)\n");
    fprintf(stderr, "  --max-depth <N>    Max ray recursion depth (default: 5)\n");
    fprintf(stderr, "  --alloc-stats      Print allocation statistics (accurate with -t 1)\n");
}

static uint32_t fnv1a_hash(const uint8_t *data, size_t len)
{
    uint32_t hash = 0x811c9dc5u;
    for (size_t i = 0; i < len; i++) {
        hash ^= data[i];
        hash *= 0x01000193u;
    }
    return hash;
}

static int write_ppm(const char *path, const uint8_t *fb, int width, int height)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "ERROR: cannot open %s for writing\n", path);
        return -1;
    }
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    fwrite(fb, 1, (size_t)(width * height * 3), f);
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    const char *size_name = NULL;
    const char *output_path = NULL;
    const char *workload_stats_path = NULL;
    int width = 0, height = 0;
    int num_iterations = 1;
    int num_threads = 1;
    int shadow_samples = 4;
    int max_depth = 5;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]); return 0;
        } else if (strcmp(argv[i], "-s") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -s requires a size\n"); return 1; }
            size_name = argv[i];
        } else if (strcmp(argv[i], "-n") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -n requires a number\n"); return 1; }
            num_iterations = atoi(argv[i]);
        } else if (strcmp(argv[i], "-t") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -t requires a number\n"); return 1; }
            num_threads = atoi(argv[i]);
        } else if (strcmp(argv[i], "--output") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --output requires a path\n"); return 1; }
            output_path = argv[i];
        } else if (strcmp(argv[i], "--shadow-samples") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --shadow-samples requires a number\n"); return 1; }
            shadow_samples = atoi(argv[i]);
        } else if (strcmp(argv[i], "--max-depth") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --max-depth requires a number\n"); return 1; }
            max_depth = atoi(argv[i]);
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            track_allocs = 1;
        } else if (strcmp(argv[i], "--workload-stats") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --workload-stats requires a path\n"); return 1; }
            workload_stats_path = argv[i];
            track_allocs = 1;
        } else if (argv[i][0] != '-' && width == 0) {
            width = atoi(argv[i]);
        } else if (argv[i][0] != '-' && height == 0) {
            height = atoi(argv[i]);
        } else {
            fprintf(stderr, "ERROR: unknown argument '%s'\n", argv[i]);
            usage(argv[0]); return 1;
        }
    }

    /* Resolve size presets */
    if (size_name) {
        if (width > 0) {
            fprintf(stderr, "ERROR: -s and explicit dimensions are mutually exclusive\n");
            return 1;
        }
        if (strcmp(size_name, "small") == 0) {
            width = 32; height = 32;
        } else if (strcmp(size_name, "default") == 0) {
            width = 1024; height = 1024;
        } else if (strcmp(size_name, "large") == 0) {
            width = 4096; height = 4096;
        } else {
            fprintf(stderr, "ERROR: unknown size '%s'\n", size_name);
            return 1;
        }
    }

    if (width <= 0 || height <= 0) {
        fprintf(stderr, "ERROR: specify -s <size> or <width> <height>\n");
        usage(argv[0]); return 1;
    }

    const char *display_name = size_name ? size_name : "custom";
    printf("===== C sunflow %s starting =====\n", display_name);
    printf("  Resolution: %dx%d, Threads: %d, Iterations: %d\n",
           width, height, num_threads, num_iterations);
    printf("  Max depth: %d, Shadow samples: %d\n", max_depth, shadow_samples);

    /* Build scene */
    printf("Building scene...\n");
    Scene *scene = scene_create_cornell_box();
    printf("  %d triangles, %d spheres, %d BVH nodes\n",
           scene->num_triangles, scene->num_spheres, scene->num_nodes);

    /* Allocate framebuffer */
    size_t fb_size = (size_t)(width * height * 3);
    uint8_t *framebuffer = TRACKED_MALLOC(fb_size);

    /* Camera setup: looking into the Cornell box from z=10 */
    Vec3 cam_pos = vec3(2.5f, 2.5f, 9.5f);
    Vec3 cam_target = vec3(2.5f, 2.0f, 2.5f);
    Vec3 cam_dir = vec3_normalize(vec3_sub(cam_target, cam_pos));
    Vec3 world_up = vec3(0, 1, 0);
    Vec3 cam_right = vec3_normalize(vec3_cross(cam_dir, world_up));
    Vec3 cam_up = vec3_cross(cam_right, cam_dir);

    struct timespec t_total_start, t_total_end;
    clock_gettime(CLOCK_MONOTONIC, &t_total_start);

    for (int iter = 0; iter < num_iterations; iter++) {
        struct timespec t_start, t_end;
        clock_gettime(CLOCK_MONOTONIC, &t_start);

        memset(framebuffer, 0, fb_size);

        RenderCtx ctx = {
            .scene = scene,
            .framebuffer = framebuffer,
            .width = width, .height = height,
            .tiles = NULL, .num_tiles = 0,
            .max_depth = max_depth,
            .shadow_samples = shadow_samples,
            .cam_pos = cam_pos, .cam_dir = cam_dir,
            .cam_up = cam_up, .cam_right = cam_right,
            .fov = 45.0f
        };
        atomic_init(&ctx.tile_cursor, 0);

        render_image(&ctx, num_threads);

        clock_gettime(CLOCK_MONOTONIC, &t_end);
        double elapsed = (double)(t_end.tv_sec - t_start.tv_sec) +
                          (double)(t_end.tv_nsec - t_start.tv_nsec) / 1e9;

        uint32_t checksum = fnv1a_hash(framebuffer, fb_size);
        printf("Iteration %d/%d: %.3fs [checksum: %08x]\n",
               iter + 1, num_iterations, elapsed, checksum);

        /* Write image on final iteration */
        if (output_path && iter == num_iterations - 1) {
            write_ppm(output_path, framebuffer, width, height);
            printf("Wrote %s\n", output_path);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &t_total_end);
    double total_elapsed = (double)(t_total_end.tv_sec - t_total_start.tv_sec) +
                           (double)(t_total_end.tv_nsec - t_total_start.tv_nsec) / 1e9;
    long total_msec = (long)(total_elapsed * 1000);

    printf("===== C sunflow %s PASSED in %ld msec =====\n", display_name, total_msec);

    printf("\nSummary:\n");
    printf("  Size:       %s (%dx%d)\n", display_name, width, height);
    printf("  Iterations: %d\n", num_iterations);
    printf("  Threads:    %d\n", num_threads);
    printf("  Triangles:  %d\n", scene->num_triangles);
    printf("  BVH nodes:  %d\n", scene->num_nodes);
    printf("  Total time: %.3f seconds\n", total_elapsed);
    if (num_iterations > 1)
        printf("  Average:    %.3f seconds/iteration\n", total_elapsed / num_iterations);

    if (track_allocs) {
        long total_allocs = counter_load(&alloc_count);
        long total_frees = counter_load(&free_count);
        long total_bytes = counter_load(&alloc_bytes);
        printf("\nAllocation Statistics:\n");
        printf("  malloc calls: %ld\n", total_allocs);
        printf("  free calls:   %ld\n", total_frees);
        printf("  total bytes:  %ld (%.2f MB)\n",
               total_bytes, (double)total_bytes / (1024 * 1024));
        printf("  Size distribution:\n");
        for (int i = 0; i < NUM_SIZE_BUCKETS; i++) {
            long bucket = counter_load(&alloc_by_bucket[i]);
            if (bucket > 0)
                printf("    %8s bytes: %ld allocations\n",
                       bucket_labels[i], bucket);
        }
    }

    if (workload_stats_path) {
        FILE *jf = fopen(workload_stats_path, "w");
        if (jf) {
            long total_allocs = counter_load(&alloc_count);
            long total_frees = counter_load(&free_count);
            long total_bytes = counter_load(&alloc_bytes);
            long bucket0 = counter_load(&alloc_by_bucket[0]);
            long bucket1 = counter_load(&alloc_by_bucket[1]);
            long bucket2 = counter_load(&alloc_by_bucket[2]);
            long bucket3 = counter_load(&alloc_by_bucket[3]);
            long bucket4 = counter_load(&alloc_by_bucket[4]);
            long bucket5 = counter_load(&alloc_by_bucket[5]);
            long bucket6 = counter_load(&alloc_by_bucket[6]);
            long bucket7 = counter_load(&alloc_by_bucket[7]);
            fprintf(jf, "{\n");
            fprintf(jf, "  \"benchmark\": \"sunflow\",\n");
            fprintf(jf, "  \"language\": \"c\",\n");
            fprintf(jf, "  \"counters\": {\n");
            fprintf(jf, "    \"rays_cast\": %ld,\n", counter_load(&wl_rays_cast));
            fprintf(jf, "    \"ray_triangle_tests\": %ld,\n", counter_load(&wl_ray_triangle_tests));
            fprintf(jf, "    \"ray_sphere_tests\": %ld,\n", counter_load(&wl_ray_sphere_tests));
            fprintf(jf, "    \"pixels_shaded\": %ld,\n", counter_load(&wl_pixels_shaded));
            fprintf(jf, "    \"bvh_nodes_traversed\": %ld\n", counter_load(&wl_bvh_nodes_traversed));
            fprintf(jf, "  },\n");
            fprintf(jf, "  \"allocation\": {\n");
            fprintf(jf, "    \"total_allocs\": %ld,\n", total_allocs);
            fprintf(jf, "    \"total_bytes\": %ld,\n", total_bytes);
            fprintf(jf, "    \"total_frees\": %ld,\n", total_frees);
            fprintf(jf, "    \"size_distribution\": {\n");
            fprintf(jf, "      \"0-16\": %ld,\n", bucket0);
            fprintf(jf, "      \"17-64\": %ld,\n", bucket1 + bucket2);
            fprintf(jf, "      \"65-256\": %ld,\n", bucket3 + bucket4);
            fprintf(jf, "      \"257+\": %ld\n", bucket5 + bucket6 + bucket7);
            fprintf(jf, "    }\n");
            fprintf(jf, "  }\n");
            fprintf(jf, "}\n");
            fclose(jf);
        }
    }

    TRACKED_FREE(framebuffer);
    scene_free(scene);

    return 0;
}
