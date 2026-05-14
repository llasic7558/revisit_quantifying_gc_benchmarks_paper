#include "zxing.h"
#include <assert.h>

static int tests_run = 0, tests_passed = 0;
#define TEST(name) do { tests_run++; printf("  %-40s ", #name); } while(0)
#define PASS() do { tests_passed++; printf("PASS\n"); } while(0)

static void test_hybrid_binarize_qr(void) {
    TEST(hybrid_binarize_qr_image);
    LuminanceSource *src = image_load("../dacapo-23.11-MR2-chopin/dat/zxing/benchmark/android-2/qrcode-1.png");
    assert(src != NULL);
    BitMatrix *bm = hybrid_binarize(src);
    assert(bm != NULL);
    assert(bm->width == src->width);
    assert(bm->height == src->height);
    int blacks = 0, whites = 0;
    for (int y = 0; y < bm->height; y++)
        for (int x = 0; x < bm->width; x++)
            if (bm_get(bm, x, y)) blacks++; else whites++;
    assert(blacks > 0 && whites > 0);
    printf("[%dx%d, %d black, %d white] ", bm->width, bm->height, blacks, whites);
    bm_free(bm);
    image_free(src);
    PASS();
}

static void test_hybrid_binarize_barcode(void) {
    TEST(hybrid_binarize_ean13);
    LuminanceSource *src = image_load("../dacapo-23.11-MR2-chopin/dat/zxing/benchmark/android-2/ean13-1.png");
    assert(src != NULL);
    BitMatrix *bm = hybrid_binarize(src);
    assert(bm != NULL);
    /* Check that middle row has transitions (barcode pattern) */
    int mid = bm->height / 2;
    int transitions = 0;
    bool prev = bm_get(bm, 0, mid);
    for (int x = 1; x < bm->width; x++) {
        bool cur = bm_get(bm, x, mid);
        if (cur != prev) transitions++;
        prev = cur;
    }
    assert(transitions > 10);
    printf("[%d transitions in middle row] ", transitions);
    bm_free(bm);
    image_free(src);
    PASS();
}

static void test_global_histogram_row(void) {
    TEST(global_histogram_row);
    LuminanceSource *src = image_load("../dacapo-23.11-MR2-chopin/dat/zxing/benchmark/android-2/ean13-1.png");
    assert(src != NULL);
    BitArray *row = ba_create(src->width);
    int mid = src->height / 2;
    bool ok = global_histogram_row(src, mid, row);
    assert(ok);
    int transitions = 0;
    for (int i = 1; i < row->size; i++)
        if (ba_get(row, i) != ba_get(row, i - 1)) transitions++;
    assert(transitions > 10);
    printf("[row %d, %d transitions] ", mid, transitions);
    ba_free(row);
    image_free(src);
    PASS();
}

static void test_all_white_image(void) {
    TEST(all_white_image);
    LuminanceSource src;
    src.width = 32;
    src.height = 32;
    src.data = (uint8_t *)calloc(32 * 32, 1);
    memset(src.data, 255, 32 * 32);
    BitMatrix *bm = hybrid_binarize(&src);
    assert(bm != NULL);
    int blacks = 0;
    for (int y = 0; y < bm->height; y++)
        for (int x = 0; x < bm->width; x++)
            if (bm_get(bm, x, y)) blacks++;
    assert(blacks == 0);
    bm_free(bm);
    free(src.data);
    PASS();
}

static void test_all_black_image(void) {
    TEST(all_black_image);
    LuminanceSource src;
    src.width = 32;
    src.height = 32;
    src.data = (uint8_t *)calloc(32 * 32, 1);
    memset(src.data, 0, 32 * 32);
    BitMatrix *bm = hybrid_binarize(&src);
    assert(bm != NULL);
    int blacks = 0;
    for (int y = 0; y < bm->height; y++)
        for (int x = 0; x < bm->width; x++)
            if (bm_get(bm, x, y)) blacks++;
    /* All zero luminance → all black pixels */
    assert(blacks == 32 * 32);
    bm_free(bm);
    free(src.data);
    PASS();
}

int main(void) {
    printf("=== Binarizer Tests ===\n");
    test_hybrid_binarize_qr();
    test_hybrid_binarize_barcode();
    test_global_histogram_row();
    test_all_white_image();
    test_all_black_image();
    printf("Results: %d/%d passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
