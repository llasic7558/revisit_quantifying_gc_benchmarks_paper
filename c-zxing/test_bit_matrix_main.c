#include "zxing.h"
#include <assert.h>

static int tests_run = 0, tests_passed = 0;
#define TEST(name) do { tests_run++; printf("  %-40s ", #name); } while(0)
#define PASS() do { tests_passed++; printf("PASS\n"); } while(0)

static void test_bm_create_and_get_set(void) {
    TEST(bm_create_and_get_set);
    BitMatrix *m = bm_create(10, 10);
    assert(!bm_get(m, 0, 0));
    bm_set(m, 3, 5);
    assert(bm_get(m, 3, 5));
    assert(!bm_get(m, 5, 3));
    bm_unset(m, 3, 5);
    assert(!bm_get(m, 3, 5));
    bm_free(m);
    PASS();
}

static void test_bm_flip(void) {
    TEST(bm_flip);
    BitMatrix *m = bm_create(8, 8);
    bm_set(m, 2, 3);
    bm_flip_xy(m, 2, 3);
    assert(!bm_get(m, 2, 3));
    bm_flip_xy(m, 2, 3);
    assert(bm_get(m, 2, 3));
    bm_free(m);
    PASS();
}

static void test_bm_set_region(void) {
    TEST(bm_set_region);
    BitMatrix *m = bm_create(16, 16);
    bm_set_region(m, 2, 2, 4, 4);
    for (int y = 2; y < 6; y++)
        for (int x = 2; x < 6; x++)
            assert(bm_get(m, x, y));
    assert(!bm_get(m, 1, 2));
    assert(!bm_get(m, 6, 5));
    bm_free(m);
    PASS();
}

static void test_bm_row(void) {
    TEST(bm_get_set_row);
    BitMatrix *m = bm_create(32, 4);
    bm_set(m, 0, 1);
    bm_set(m, 31, 1);
    BitArray *row = ba_create(32);
    bm_get_row(m, 1, row);
    assert(ba_get(row, 0));
    assert(ba_get(row, 31));
    assert(!ba_get(row, 15));
    ba_free(row);
    bm_free(m);
    PASS();
}

static void test_bm_rotate180(void) {
    TEST(bm_rotate180);
    BitMatrix *m = bm_create(8, 8);
    bm_set(m, 0, 0);
    bm_set(m, 1, 0);
    bm_rotate180(m);
    assert(bm_get(m, 7, 7));
    assert(bm_get(m, 6, 7));
    assert(!bm_get(m, 0, 0));
    bm_free(m);
    PASS();
}

static void test_bm_rotate90(void) {
    TEST(bm_rotate90);
    BitMatrix *m = bm_create(4, 4);
    bm_set(m, 0, 0);
    bm_rotate90(m);
    assert(bm_get(m, 3, 0));
    assert(!bm_get(m, 0, 0));
    bm_free(m);
    PASS();
}

static void test_bm_clone(void) {
    TEST(bm_clone);
    BitMatrix *m = bm_create(16, 16);
    bm_set(m, 5, 5);
    bm_set(m, 10, 10);
    BitMatrix *c = bm_clone(m);
    assert(bm_get(c, 5, 5));
    assert(bm_get(c, 10, 10));
    assert(!bm_get(c, 0, 0));
    bm_unset(c, 5, 5);
    assert(bm_get(m, 5, 5)); /* original unchanged */
    bm_free(c);
    bm_free(m);
    PASS();
}

static void test_ba_basic(void) {
    TEST(ba_basic);
    BitArray *a = ba_create(64);
    assert(!ba_get(a, 0));
    ba_set(a, 10);
    assert(ba_get(a, 10));
    ba_flip(a, 10);
    assert(!ba_get(a, 10));
    ba_free(a);
    PASS();
}

static void test_ba_next_set_unset(void) {
    TEST(ba_next_set_unset);
    BitArray *a = ba_create(32);
    ba_set(a, 5);
    ba_set(a, 6);
    ba_set(a, 20);
    assert(ba_next_set(a, 0) == 5);
    assert(ba_next_set(a, 5) == 5);
    assert(ba_next_set(a, 7) == 20);
    assert(ba_next_unset(a, 5) == 7);
    ba_free(a);
    PASS();
}

static void test_ba_append(void) {
    TEST(ba_append);
    BitArray *a = ba_create(0);
    ba_append_bit(a, true);
    ba_append_bit(a, false);
    ba_append_bit(a, true);
    assert(a->size == 3);
    assert(ba_get(a, 0));
    assert(!ba_get(a, 1));
    assert(ba_get(a, 2));
    ba_append_bits(a, 0xA, 4); /* 1010 */
    assert(a->size == 7);
    assert(ba_get(a, 3));
    assert(!ba_get(a, 4));
    assert(ba_get(a, 5));
    assert(!ba_get(a, 6));
    ba_free(a);
    PASS();
}

static void test_ba_reverse(void) {
    TEST(ba_reverse);
    BitArray *a = ba_create(8);
    ba_set(a, 0);
    ba_set(a, 2);
    ba_reverse(a);
    assert(ba_get(a, 7));
    assert(ba_get(a, 5));
    assert(!ba_get(a, 0));
    ba_free(a);
    PASS();
}

int main(void) {
    printf("=== BitMatrix / BitArray Tests ===\n");
    test_bm_create_and_get_set();
    test_bm_flip();
    test_bm_set_region();
    test_bm_row();
    test_bm_rotate180();
    test_bm_rotate90();
    test_bm_clone();
    test_ba_basic();
    test_ba_next_set_unset();
    test_ba_append();
    test_ba_reverse();
    printf("Results: %d/%d passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
