#include "h2.h"

static int pass_count = 0, fail_count = 0;
#define CHECK(cond, msg) do { \
    if (cond) { pass_count++; } \
    else { fail_count++; fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); } \
} while (0)

static Database *test_db;
static TpccRng test_rng;
static WorkloadStats test_stats;

static void setup(void)
{
    TpccRng pop_rng;
    rng_init(&pop_rng, 42);
    test_db = db_create(1, &pop_rng);
    rng_init(&test_rng, 123);
    memset(&test_stats, 0, sizeof(test_stats));
}

static void teardown(void)
{
    db_destroy(test_db);
}

static void test_new_order(void)
{
    District *d = (District *)btree_lookup(test_db->district_pk, district_key(1, 1));
    int32_t old_next_o_id = d->d_next_o_id;

    NewOrderResult r = txn_new_order(test_db, &test_rng, &test_stats);
    CHECK(r.ol_count >= 5 && r.ol_count <= 15, "order line count in [5,15]");
    CHECK(r.total_amount > 0.0 || r.rollback, "total amount > 0 or rollback");
    CHECK(test_stats.txn_new_order == 1, "new_order counter incremented");

    /* The txn may have gone to a different district, so check broadly */
    if (!r.rollback && r.o_id == old_next_o_id) {
        Order *ord = (Order *)btree_lookup(test_db->order_pk, order_key(1, 1, r.o_id));
        CHECK(ord != NULL, "order inserted in B-tree");
    }
    (void)old_next_o_id;
}

static void test_payment(void)
{
    PaymentResult r = txn_payment(test_db, &test_rng, &test_stats);
    CHECK(r.c_id > 0, "payment returns valid customer ID");
    CHECK(test_stats.txn_payment == 1, "payment counter incremented");
}

static void test_order_status(void)
{
    OrderStatusResult r = txn_order_status(test_db, &test_rng, &test_stats);
    CHECK(r.c_id > 0, "order status returns valid customer ID");
    CHECK(r.o_id > 0, "order status returns valid order ID");
    CHECK(r.ol_count >= 0, "order status returns non-negative ol_count");
    CHECK(test_stats.txn_order_status == 1, "order_status counter incremented");
}

static void test_delivery(void)
{
    DeliveryResult r = txn_delivery(test_db, &test_rng, &test_stats);
    CHECK(r.delivered_count >= 0, "delivery returns non-negative count");
    CHECK(test_stats.txn_delivery == 1, "delivery counter incremented");
}

static void test_stock_level(void)
{
    StockLevelResult r = txn_stock_level(test_db, &test_rng, &test_stats);
    CHECK(r.low_stock_count >= 0, "stock level returns non-negative count");
    CHECK(test_stats.txn_stock_level == 1, "stock_level counter incremented");
}

static void test_multiple_transactions(void)
{
    /* Run a mix of 20 transactions */
    for (int i = 0; i < 20; i++) {
        int type = rng_uniform(&test_rng, 1, 5);
        switch (type) {
        case 1: txn_new_order(test_db, &test_rng, &test_stats); break;
        case 2: txn_payment(test_db, &test_rng, &test_stats); break;
        case 3: txn_order_status(test_db, &test_rng, &test_stats); break;
        case 4: txn_delivery(test_db, &test_rng, &test_stats); break;
        case 5: txn_stock_level(test_db, &test_rng, &test_stats); break;
        }
    }
    long total = test_stats.txn_new_order + test_stats.txn_payment +
                 test_stats.txn_order_status + test_stats.txn_delivery +
                 test_stats.txn_stock_level;
    CHECK(total == 25, "25 total transactions after 5 + 20");
}

int main(void)
{
    printf("Setting up database (1 warehouse)...\n");
    setup();

    test_new_order();
    test_payment();
    test_order_status();
    test_delivery();
    test_stock_level();
    test_multiple_transactions();

    teardown();

    printf("transaction tests: %d passed, %d failed\n", pass_count, fail_count);
    return fail_count > 0 ? 1 : 0;
}
