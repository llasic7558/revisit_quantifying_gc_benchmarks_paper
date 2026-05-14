#include "zxing.h"
#include <assert.h>

static int tests_run = 0, tests_passed = 0;
#define TEST(name) do { tests_run++; printf("  %-40s ", #name); } while(0)
#define PASS() do { tests_passed++; printf("PASS\n"); } while(0)

static void test_load_png(void) {
    TEST(load_png);
    LuminanceSource *src = image_load("../dacapo-23.11-MR2-chopin/dat/zxing/benchmark/android-2/qrcode-1.png");
    assert(src != NULL);
    assert(src->width > 0 && src->height > 0);
    assert(src->data != NULL);
    int has_nonzero = 0;
    for (int i = 0; i < src->width * src->height; i++)
        if (src->data[i] != 0) has_nonzero = 1;
    assert(has_nonzero);
    printf("[%dx%d] ", src->width, src->height);
    image_free(src);
    PASS();
}

static void test_load_jpg(void) {
    TEST(load_jpg);
    LuminanceSource *src = image_load("../dacapo-23.11-MR2-chopin/dat/zxing/benchmark/android-1/qrcode-1.jpg");
    assert(src != NULL);
    assert(src->width > 0 && src->height > 0);
    printf("[%dx%d] ", src->width, src->height);
    image_free(src);
    PASS();
}

static void test_load_nonexistent(void) {
    TEST(load_nonexistent);
    LuminanceSource *src = image_load("/tmp/does_not_exist_12345.png");
    assert(src == NULL);
    PASS();
}

int main(void) {
    printf("=== Image Loader Tests ===\n");
    test_load_png();
    test_load_jpg();
    test_load_nonexistent();
    printf("Results: %d/%d passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
