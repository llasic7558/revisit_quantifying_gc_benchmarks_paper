#include "sunflow.h"
#include <assert.h>

static int tests_passed = 0;

static void test_render_small(void)
{
    Scene *scene = scene_create_cornell_box();
    int w = 8, h = 8;
    size_t fb_size = (size_t)(w * h * 3);
    uint8_t *fb = TRACKED_MALLOC(fb_size);
    memset(fb, 0, fb_size);

    Vec3 cam_pos = vec3(2.5f, 2.5f, 9.5f);
    Vec3 cam_target = vec3(2.5f, 2.0f, 2.5f);
    Vec3 cam_dir = vec3_normalize(vec3_sub(cam_target, cam_pos));
    Vec3 world_up = vec3(0, 1, 0);
    Vec3 cam_right = vec3_normalize(vec3_cross(cam_dir, world_up));
    Vec3 cam_up = vec3_cross(cam_right, cam_dir);

    RenderCtx ctx = {
        .scene = scene, .framebuffer = fb,
        .width = w, .height = h,
        .tiles = NULL, .num_tiles = 0,
        .max_depth = 3, .shadow_samples = 1,
        .cam_pos = cam_pos, .cam_dir = cam_dir,
        .cam_up = cam_up, .cam_right = cam_right,
        .fov = 45.0f
    };
    atomic_init(&ctx.tile_cursor, 0);

    render_image(&ctx, 1);

    /* Check that at least some pixels are non-black */
    int nonzero = 0;
    for (size_t i = 0; i < fb_size; i++)
        if (fb[i] > 0) nonzero++;
    assert(nonzero > 0);
    printf("  Rendered %dx%d, %d non-zero bytes in framebuffer\n", w, h, nonzero);

    TRACKED_FREE(fb);
    scene_free(scene);
    printf("  PASS: test_render_small\n");
    tests_passed++;
}

static void test_render_deterministic(void)
{
    Scene *scene = scene_create_cornell_box();
    int w = 16, h = 16;
    size_t fb_size = (size_t)(w * h * 3);
    uint8_t *fb1 = TRACKED_MALLOC(fb_size);
    uint8_t *fb2 = TRACKED_MALLOC(fb_size);

    Vec3 cam_pos = vec3(2.5f, 2.5f, 9.5f);
    Vec3 cam_target = vec3(2.5f, 2.0f, 2.5f);
    Vec3 cam_dir = vec3_normalize(vec3_sub(cam_target, cam_pos));
    Vec3 world_up = vec3(0, 1, 0);
    Vec3 cam_right = vec3_normalize(vec3_cross(cam_dir, world_up));
    Vec3 cam_up = vec3_cross(cam_right, cam_dir);

    for (int pass = 0; pass < 2; pass++) {
        uint8_t *fb = (pass == 0) ? fb1 : fb2;
        memset(fb, 0, fb_size);
        RenderCtx ctx = {
            .scene = scene, .framebuffer = fb,
            .width = w, .height = h,
            .tiles = NULL, .num_tiles = 0,
            .max_depth = 3, .shadow_samples = 1,
            .cam_pos = cam_pos, .cam_dir = cam_dir,
            .cam_up = cam_up, .cam_right = cam_right,
            .fov = 45.0f
        };
        atomic_init(&ctx.tile_cursor, 0);
        render_image(&ctx, 1);
    }

    assert(memcmp(fb1, fb2, fb_size) == 0);

    TRACKED_FREE(fb1);
    TRACKED_FREE(fb2);
    scene_free(scene);
    printf("  PASS: test_render_deterministic\n");
    tests_passed++;
}

int main(void)
{
    printf("=== render.c tests ===\n");
    test_render_small();
    test_render_deterministic();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
