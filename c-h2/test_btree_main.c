#include "h2.h"
#include <assert.h>

static int pass_count = 0, fail_count = 0;
#define CHECK(cond, msg) do { \
    if (cond) { pass_count++; } \
    else { fail_count++; fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); } \
} while (0)

static void test_create_destroy(void)
{
    BTree *t = btree_create();
    CHECK(t != NULL, "btree_create returns non-null");
    CHECK(t->size == 0, "new tree has size 0");
    btree_destroy(t);
}

static void test_insert_lookup(void)
{
    BTree *t = btree_create();
    int vals[100];
    for (int i = 0; i < 100; i++) {
        vals[i] = i * 10;
        btree_insert(t, (uint64_t)i, &vals[i]);
    }
    CHECK(t->size == 100, "size is 100 after 100 inserts");

    for (int i = 0; i < 100; i++) {
        int *found = (int *)btree_lookup(t, (uint64_t)i);
        CHECK(found != NULL, "lookup finds inserted key");
        if (found) CHECK(*found == i * 10, "lookup returns correct value");
    }
    CHECK(btree_lookup(t, 999) == NULL, "lookup returns NULL for missing key");
    btree_destroy(t);
}

static void test_insert_many_causes_splits(void)
{
    BTree *t = btree_create();
    int vals[1000];
    for (int i = 0; i < 1000; i++) {
        vals[i] = i;
        btree_insert(t, (uint64_t)i, &vals[i]);
    }
    CHECK(t->size == 1000, "size is 1000");
    for (int i = 0; i < 1000; i++) {
        int *found = (int *)btree_lookup(t, (uint64_t)i);
        CHECK(found != NULL && *found == i, "all keys found after splits");
    }
    btree_destroy(t);
}

static void test_delete(void)
{
    BTree *t = btree_create();
    int vals[50];
    for (int i = 0; i < 50; i++) {
        vals[i] = i;
        btree_insert(t, (uint64_t)i, &vals[i]);
    }
    for (int i = 0; i < 50; i += 2) {
        int ok = btree_delete(t, (uint64_t)i);
        CHECK(ok == 1, "delete returns 1 for existing key");
    }
    CHECK(t->size == 25, "size is 25 after deleting 25");
    for (int i = 0; i < 50; i++) {
        void *found = btree_lookup(t, (uint64_t)i);
        if (i % 2 == 0) CHECK(found == NULL, "deleted key not found");
        else CHECK(found != NULL, "remaining key still found");
    }
    CHECK(btree_delete(t, 9999) == 0, "delete returns 0 for missing key");
    btree_destroy(t);
}

static void test_min(void)
{
    BTree *t = btree_create();
    CHECK(btree_min(t) == NULL, "min of empty tree is NULL");
    int vals[5] = {50, 30, 70, 10, 90};
    uint64_t keys[5] = {50, 30, 70, 10, 90};
    for (int i = 0; i < 5; i++)
        btree_insert(t, keys[i], &vals[i]);
    int *m = (int *)btree_min(t);
    CHECK(m != NULL && *m == 10, "min returns value for smallest key");
    CHECK(btree_min_key(t) == 10, "min_key returns 10");
    btree_destroy(t);
}

typedef struct { int count; uint64_t last_key; } ScanCtx;
static int scan_counter(uint64_t key, void *value, void *ctx)
{
    (void)value;
    ScanCtx *sc = (ScanCtx *)ctx;
    sc->count++;
    sc->last_key = key;
    return 0;
}

static void test_range_scan(void)
{
    BTree *t = btree_create();
    int vals[100];
    for (int i = 0; i < 100; i++) {
        vals[i] = i;
        btree_insert(t, (uint64_t)i, &vals[i]);
    }
    ScanCtx ctx = {0, 0};
    btree_range_scan(t, 20, 30, scan_counter, &ctx);
    CHECK(ctx.count == 11, "range [20,30] has 11 entries");
    CHECK(ctx.last_key == 30, "last scanned key is 30");

    ctx = (ScanCtx){0, 0};
    btree_range_scan(t, 95, 200, scan_counter, &ctx);
    CHECK(ctx.count == 5, "range [95,200] has 5 entries (95-99)");

    ctx = (ScanCtx){0, 0};
    btree_range_scan(t, 200, 300, scan_counter, &ctx);
    CHECK(ctx.count == 0, "range [200,300] has 0 entries");
    btree_destroy(t);
}

static void test_reverse_insert_order(void)
{
    BTree *t = btree_create();
    int vals[500];
    for (int i = 499; i >= 0; i--) {
        vals[i] = i;
        btree_insert(t, (uint64_t)i, &vals[i]);
    }
    CHECK(t->size == 500, "500 reverse inserts");
    for (int i = 0; i < 500; i++) {
        int *found = (int *)btree_lookup(t, (uint64_t)i);
        CHECK(found != NULL && *found == i, "reverse-inserted key found");
    }
    btree_destroy(t);
}

static void test_duplicate_key(void)
{
    BTree *t = btree_create();
    int v1 = 10, v2 = 20;
    btree_insert(t, 5, &v1);
    btree_insert(t, 5, &v2);
    CHECK(t->size == 1, "duplicate insert doesn't increase size");
    int *found = (int *)btree_lookup(t, 5);
    CHECK(found != NULL && *found == 20, "duplicate insert updates value");
    btree_destroy(t);
}

int main(void)
{
    test_create_destroy();
    test_insert_lookup();
    test_insert_many_causes_splits();
    test_delete();
    test_min();
    test_range_scan();
    test_reverse_insert_order();
    test_duplicate_key();

    printf("btree tests: %d passed, %d failed\n", pass_count, fail_count);
    return fail_count > 0 ? 1 : 0;
}
