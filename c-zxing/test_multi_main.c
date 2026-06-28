/*
 * Integration tests for the multi-barcode reader
 * (multi_format_decode_multiple → GenericMultipleBarcodeReader / QRCodeMultiReader).
 *
 * The benchmark/multi-qrcode-1 image carries four QR codes; the benchmark/multi-1
 * image carries one QR_CODE and one UPC_A. Java's GenericMultipleBarcodeReader
 * extracts every code. C must do the same.
 */
#include "zxing.h"
#include <assert.h>

static int tests_run = 0, tests_passed = 0, tests_failed = 0;
#define TEST(name) do { tests_run++; printf("  %-50s ", #name); } while(0)
#define PASS() do { tests_passed++; printf("PASS\n"); } while(0)
#define FAIL(msg) do { tests_failed++; printf("FAIL: %s\n", msg); } while(0)
#define SKIP(msg) do { printf("SKIP: %s\n", msg); } while(0)

static DecodeHints all_formats_try_harder(void) {
    DecodeHints hints;
    memset(&hints, 0, sizeof(hints));
    hints.try_harder = true;
    memset(hints.formats, 1, sizeof(hints.formats));
    return hints;
}

/* multi-qrcode-1/1.png: four QR codes (QRCodeMultiReader path). */
static void test_multi_qrcode_count(void) {
    TEST(multi_qrcode_1_yields_4_results);
    LuminanceSource *src = image_load(
        "../dacapo-23.11-MR2-chopin/dat/zxing/blackbox/multi-qrcode-1/1.png");
    if (!src) { SKIP("image not found"); return; }

    DecodeHints hints = all_formats_try_harder();
    DecodeResultList *list = multi_format_decode_multiple(src, &hints);
    image_free(src);

    if (!list) { FAIL("returned NULL"); return; }
    if (list->count >= 4) {
        printf("[count=%d] ", list->count);
        PASS();
    } else {
        printf("FAIL: count=%d (expected >= 4)\n", list->count);
        tests_failed++;
    }
    decode_result_list_free(list);
}

/* multi-1/1.png: one QR_CODE + one UPC_A (GenericMultipleBarcodeReader path). */
static void test_multi_1_count(void) {
    TEST(multi_1_yields_2_results);
    LuminanceSource *src = image_load(
        "../dacapo-23.11-MR2-chopin/dat/zxing/blackbox/multi-1/1.png");
    if (!src) { SKIP("image not found"); return; }

    DecodeHints hints = all_formats_try_harder();
    DecodeResultList *list = multi_format_decode_multiple(src, &hints);
    image_free(src);

    if (!list) { FAIL("returned NULL"); return; }
    if (list->count >= 2) {
        printf("[count=%d] ", list->count);
        PASS();
    } else {
        printf("FAIL: count=%d (expected >= 2)\n", list->count);
        tests_failed++;
    }
    decode_result_list_free(list);
}

int main(void) {
    printf("=== Multi-Barcode Reader Tests ===\n\n");

    test_multi_qrcode_count();
    test_multi_1_count();

    printf("\n=== Results: %d/%d passed", tests_passed, tests_run);
    if (tests_failed > 0) printf(", %d FAILED", tests_failed);
    printf(" ===\n");

    return tests_failed > 0 ? 1 : 0;
}
