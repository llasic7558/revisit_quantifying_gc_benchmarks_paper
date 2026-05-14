#include "h2.h"

static int pass_count = 0, fail_count = 0;
#define CHECK(cond, msg) do { \
    if (cond) { pass_count++; } \
    else { fail_count++; fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); } \
} while (0)

static void test_last_name_generation(void)
{
    char buf[32];
    tpcc_last_name(0, buf);
    CHECK(strcmp(buf, "BARBARBAR") == 0, "last_name(0) = BARBARBAR");
    tpcc_last_name(999, buf);
    CHECK(strcmp(buf, "EINGEINGEING") == 0, "last_name(999) = EINGEINGEING");
    tpcc_last_name(123, buf);
    CHECK(strcmp(buf, "OUGHTABLEPRI") == 0, "last_name(123) = OUGHTABLEPRI");
}

static void test_db_create_small(void)
{
    TpccRng rng;
    rng_init(&rng, 42);
    Database *db = db_create(2, &rng);
    CHECK(db != NULL, "db_create returns non-null");
    CHECK(db->num_warehouses == 2, "num_warehouses is 2");

    CHECK(db->item_pk->size == TPCC_NUM_ITEMS, "100K items loaded");
    Item *item1 = (Item *)btree_lookup(db->item_pk, 1);
    CHECK(item1 != NULL && item1->i_id == 1, "item 1 exists");
    Item *item100k = (Item *)btree_lookup(db->item_pk, TPCC_NUM_ITEMS);
    CHECK(item100k != NULL && item100k->i_id == TPCC_NUM_ITEMS, "item 100000 exists");

    Warehouse *w1 = (Warehouse *)btree_lookup(db->warehouse_pk, 1);
    CHECK(w1 != NULL && w1->w_id == 1, "warehouse 1 exists");
    Warehouse *w2 = (Warehouse *)btree_lookup(db->warehouse_pk, 2);
    CHECK(w2 != NULL && w2->w_id == 2, "warehouse 2 exists");

    for (int w = 1; w <= 2; w++) {
        for (int d = 1; d <= 10; d++) {
            District *dist = (District *)btree_lookup(db->district_pk, district_key(w, d));
            CHECK(dist != NULL && dist->d_id == d && dist->d_w_id == w,
                  "district exists with correct IDs");
            CHECK(dist->d_next_o_id == TPCC_ORD_PER_DISTRICT + 1,
                  "d_next_o_id initialized correctly");
        }
    }

    int cust_count = db->customer_pk->size;
    int expected_cust = 2 * TPCC_DIST_PER_WAREHOUSE * TPCC_CUST_PER_DISTRICT;
    CHECK(cust_count == expected_cust, "correct total customer count");

    Customer *c = (Customer *)btree_lookup(db->customer_pk, customer_key(1, 1, 1));
    CHECK(c != NULL && c->c_id == 1, "customer (1,1,1) exists");

    CHECK(db->stock_pk->size == 2 * TPCC_NUM_ITEMS, "stock count = 2 * 100K");

    CHECK(db->order_pk->size == expected_cust, "order count = customer count");

    int expected_no = 2 * TPCC_DIST_PER_WAREHOUSE * TPCC_NEWORD_PER_DISTRICT;
    CHECK(db->neworder_pk->size == expected_no, "new order count correct");

    CHECK(db->history_count == expected_cust, "one history per customer");

    db_destroy(db);
}

static void test_deterministic(void)
{
    TpccRng rng1, rng2;
    rng_init(&rng1, 42);
    rng_init(&rng2, 42);
    Database *db1 = db_create(1, &rng1);
    Database *db2 = db_create(1, &rng2);

    Warehouse *w1 = (Warehouse *)btree_lookup(db1->warehouse_pk, 1);
    Warehouse *w2 = (Warehouse *)btree_lookup(db2->warehouse_pk, 1);
    CHECK(w1->w_tax == w2->w_tax, "deterministic warehouse tax");
    CHECK(strcmp(w1->w_name, w2->w_name) == 0, "deterministic warehouse name");

    db_destroy(db1);
    db_destroy(db2);
}

static void test_customer_name_index(void)
{
    TpccRng rng;
    rng_init(&rng, 42);
    Database *db = db_create(1, &rng);

    char last[17];
    tpcc_last_name(0, last);
    Customer *c = cust_name_idx_lookup(db, 1, 1, last);
    CHECK(c != NULL, "customer found by last name");
    if (c) CHECK(strcmp(c->c_last, last) == 0, "found customer has correct last name");

    db_destroy(db);
}

int main(void)
{
    test_last_name_generation();
    printf("Running db_create (2 warehouses)...\n");
    test_db_create_small();
    printf("Running determinism test (1 warehouse x2)...\n");
    test_deterministic();
    printf("Running customer name index test...\n");
    test_customer_name_index();

    printf("schema tests: %d passed, %d failed\n", pass_count, fail_count);
    return fail_count > 0 ? 1 : 0;
}
