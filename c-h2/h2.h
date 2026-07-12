#ifndef H2_H
#define H2_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <pthread.h>

/* ── Allocation Tracking ────────────────────────────────────────── */

extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[8];

int size_to_bucket(size_t sz);

#define TRACKED_MALLOC(sz) ({ \
    void *_p = malloc(sz); \
    if (track_allocs && _p) { \
        alloc_count++; \
        alloc_bytes += (long)(sz); \
        alloc_by_bucket[size_to_bucket(sz)]++; \
    } \
    _p; \
})

#define TRACKED_FREE(p) do { \
    if (track_allocs && (p)) free_count++; \
    free(p); \
} while (0)

#define TRACKED_CALLOC(n, sz) ({ \
    void *_p = calloc((n), (sz)); \
    if (track_allocs && _p) { \
        alloc_count++; \
        alloc_bytes += (long)((n) * (sz)); \
        alloc_by_bucket[size_to_bucket((n) * (sz))]++; \
    } \
    _p; \
})

#define TRACKED_REALLOC(p, sz) ({ \
    void *_p = realloc((p), (sz)); \
    if (track_allocs && _p && !(p)) { \
        alloc_count++; \
        alloc_bytes += (long)(sz); \
        alloc_by_bucket[size_to_bucket(sz)]++; \
    } \
    _p; \
})

/* ── TPC-C Schema ───────────────────────────────────────────────── */

typedef struct {
    int32_t  w_id;
    char     w_name[11];
    char     w_street_1[21], w_street_2[21];
    char     w_city[21], w_state[3], w_zip[10];
    double   w_tax;
    double   w_ytd;
} Warehouse;

typedef struct {
    int32_t  d_id, d_w_id;
    char     d_name[11];
    char     d_street_1[21], d_street_2[21];
    char     d_city[21], d_state[3], d_zip[10];
    double   d_tax;
    double   d_ytd;
    int32_t  d_next_o_id;
} District;

typedef struct {
    int32_t  c_id, c_d_id, c_w_id;
    char     c_first[17], c_middle[3], c_last[17];
    char     c_street_1[21], c_street_2[21];
    char     c_city[21], c_state[3], c_zip[10];
    char     c_phone[17];
    char     c_since[20];
    char     c_credit[3];
    double   c_credit_lim;
    double   c_discount;
    double   c_balance;
    double   c_ytd_payment;
    int32_t  c_payment_cnt;
    int32_t  c_delivery_cnt;
    int32_t  c_last_order_id;
    char     c_data[501];
} Customer;

typedef struct {
    int32_t  h_c_id, h_c_d_id, h_c_w_id;
    int32_t  h_d_id, h_w_id;
    char     h_date[20];
    double   h_amount;
    char     h_data[25];
} History;

typedef struct {
    int32_t  o_id, o_d_id, o_w_id, o_c_id;
    char     o_entry_d[20];
    int32_t  o_carrier_id;
    int32_t  o_ol_cnt;
    int32_t  o_all_local;
} Order;

typedef struct {
    int32_t  no_o_id, no_d_id, no_w_id;
} NewOrder;

typedef struct {
    int32_t  ol_o_id, ol_d_id, ol_w_id, ol_number;
    int32_t  ol_i_id, ol_supply_w_id;
    char     ol_delivery_d[20];
    int32_t  ol_quantity;
    double   ol_amount;
    char     ol_dist_info[25];
} OrderLine;

typedef struct {
    int32_t  i_id;
    int32_t  i_im_id;
    char     i_name[25];
    double   i_price;
    char     i_data[51];
} Item;

typedef struct {
    int32_t  s_i_id, s_w_id;
    int32_t  s_quantity;
    char     s_dist[10][25];
    int32_t  s_ytd;
    int32_t  s_order_cnt;
    int32_t  s_remote_cnt;
    char     s_data[51];
} Stock;

/* ── Customer Name Index Entry ──────────────────────────────────── */

typedef struct {
    char     c_last[17];
    char     c_first[17];
    int32_t  c_id;
} CustNameEntry;

typedef struct {
    CustNameEntry *entries;
    int32_t        count;
    int32_t        capacity;
} CustNameIndex;

/* ── B+ Tree ────────────────────────────────────────────────────── */

#define BTREE_ORDER 16
#define BTREE_MAX_KEYS (BTREE_ORDER - 1)
#define BTREE_MIN_KEYS (BTREE_ORDER / 2 - 1)

typedef struct BTreeNode {
    int32_t         num_keys;
    uint64_t        keys[BTREE_ORDER - 1];
    int             is_leaf;
    union {
        struct BTreeNode *children[BTREE_ORDER];
        void             *values[BTREE_ORDER - 1];
    };
    struct BTreeNode *next;  /* leaf chain for range scan */
} BTreeNode;

typedef struct {
    BTreeNode *root;
    int32_t    size;
} BTree;

BTree *btree_create(void);
void   btree_destroy(BTree *tree);
void  *btree_lookup(BTree *tree, uint64_t key);
int    btree_insert(BTree *tree, uint64_t key, void *value);
int    btree_delete(BTree *tree, uint64_t key);
void  *btree_min(BTree *tree);
uint64_t btree_min_key(BTree *tree);

typedef int (*btree_scan_fn)(uint64_t key, void *value, void *ctx);
int    btree_range_scan(BTree *tree, uint64_t lo, uint64_t hi, btree_scan_fn fn, void *ctx);

/* ── Key Packing ────────────────────────────────────────────────── */

static inline uint64_t district_key(int32_t w_id, int32_t d_id) {
    return ((uint64_t)(uint32_t)w_id << 32) | (uint32_t)d_id;
}

static inline uint64_t customer_key(int32_t w_id, int32_t d_id, int32_t c_id) {
    return ((uint64_t)(uint32_t)w_id << 32) | ((uint32_t)d_id << 16) | (uint32_t)c_id;
}

static inline uint64_t order_key(int32_t w_id, int32_t d_id, int32_t o_id) {
    return ((uint64_t)(uint32_t)w_id << 32) | ((uint32_t)d_id << 16) | (uint32_t)o_id;
}

static inline uint64_t neworder_key(int32_t w_id, int32_t d_id, int32_t o_id) {
    return order_key(w_id, d_id, o_id);
}

static inline uint64_t orderline_key(int32_t w_id, int32_t d_id, int32_t o_id, int32_t ol_num) {
    return ((uint64_t)(uint32_t)w_id << 48) | ((uint64_t)(uint32_t)d_id << 40) |
           ((uint64_t)(uint32_t)o_id << 8) | (uint32_t)ol_num;
}

static inline uint64_t stock_key(int32_t w_id, int32_t i_id) {
    return ((uint64_t)(uint32_t)w_id << 32) | (uint32_t)i_id;
}

/* ── TPC-C RNG (matches java.util.Random exactly) ──────────────── */

#define LCG_A 0x5DEECE66DULL
#define LCG_C 0xBULL
#define LCG_M ((1ULL << 48) - 1)

typedef struct {
    uint64_t state;
} TpccRng;

static inline void rng_init(TpccRng *rng, int64_t seed) {
    rng->state = ((uint64_t)seed ^ LCG_A) & LCG_M;
}

static inline int32_t rng_next(TpccRng *rng, int32_t bits) {
    rng->state = (LCG_A * rng->state + LCG_C) & LCG_M;
    return (int32_t)(rng->state >> (48 - bits));
}

static inline int32_t rng_next_int(TpccRng *rng, int32_t bound) {
    if ((bound & (bound - 1)) == 0)
        return (int32_t)(((int64_t)bound * (int64_t)rng_next(rng, 31)) >> 31);
    int32_t bits, val;
    do {
        bits = rng_next(rng, 31);
        val = bits % bound;
    } while (bits - val + (bound - 1) < 0);
    return val;
}

static inline double rng_next_double(TpccRng *rng) {
    int64_t hi = (int64_t)rng_next(rng, 26);
    int64_t lo = (int64_t)rng_next(rng, 27);
    return (double)((hi << 27) + lo) / 9007199254740992.0;
}

static inline int32_t rng_uniform(TpccRng *rng, int32_t lo, int32_t hi) {
    return lo + rng_next_int(rng, hi - lo + 1);
}

static inline int32_t rng_oe_random_int(TpccRng *rng, int32_t lo, int32_t hi) {
    double scaled = rng_next_double(rng) * (double)(hi - lo) + 0.5;
    return lo + (int32_t)scaled;
}

static inline int32_t rng_nurand(TpccRng *rng, int32_t A, int32_t x, int32_t y) {
    return (((rng_uniform(rng, 0, A) | rng_uniform(rng, x, y)) + 42) % (y - x + 1)) + x;
}

static inline int32_t rng_oe_nurand8191(TpccRng *rng) {
    return ((rng_oe_random_int(rng, 0, 8191) |
             rng_oe_random_int(rng, 1, 10000)) +
             rng_oe_random_int(rng, 0, 8191)) % 10000 + 1;
}

static inline int32_t rng_oe_nurand1023(TpccRng *rng) {
    return ((rng_oe_random_int(rng, 0, 1023) |
             rng_oe_random_int(rng, 1, 1000)) +
             rng_oe_random_int(rng, 0, 1023)) % 1000 + 1;
}

static inline int32_t rng_oe_nurand255(TpccRng *rng) {
    return ((rng_oe_random_int(rng, 0, 255) |
             rng_oe_random_int(rng, 0, 999)) +
             rng_oe_random_int(rng, 0, 255)) % 1000;
}

/* ── TPC-C Constants ────────────────────────────────────────────── */

#define TPCC_DIST_PER_WAREHOUSE 10
#define TPCC_CUST_PER_DISTRICT  3000
#define TPCC_NUM_ITEMS          100000
#define TPCC_ORD_PER_DISTRICT   3000
#define TPCC_NEWORD_PER_DISTRICT 900
#define TPCC_DACAPO_SEED        897523978813691LL
#define TPCC_DACAPO_SEED_STEP   100000LL

static const char *TPCC_SYLLABLES[10] = {
    "BAR", "OUGHT", "ABLE", "PRI", "PRES",
    "ESE", "ANTI", "CALLY", "ATION", "EING"
};

static inline void tpcc_last_name(int num, char *buf) {
    buf[0] = '\0';
    strcat(buf, TPCC_SYLLABLES[num / 100]);
    strcat(buf, TPCC_SYLLABLES[(num / 10) % 10]);
    strcat(buf, TPCC_SYLLABLES[num % 10]);
}

/* ── Database ───────────────────────────────────────────────────── */

typedef struct {
    BTree *warehouse_pk;
    BTree *district_pk;
    BTree *customer_pk;
    BTree *order_pk;
    BTree *neworder_pk;
    BTree *orderline_pk;
    BTree *item_pk;
    BTree *stock_pk;

    CustNameIndex *cust_name_idx;  /* [w_id * 10 + d_id] */

    History *history;
    int32_t  history_count;
    int32_t  history_capacity;

    int32_t  num_warehouses;

    pthread_mutex_t txn_lock;   /* protects all B-tree + history mutations */
} Database;

/* ── Transaction Result Structs ─────────────────────────────────── */

typedef struct {
    int32_t o_id;
    int32_t ol_count;
    double  total_amount;
    int     rollback;
} NewOrderResult;

typedef struct {
    int32_t c_id;
    double  new_balance;
} PaymentResult;

typedef struct {
    int32_t c_id;
    int32_t o_id;
    int32_t ol_count;
} OrderStatusResult;

typedef struct {
    int32_t delivered_count;
} DeliveryResult;

typedef struct {
    int32_t low_stock_count;
} StockLevelResult;

/* ── Workload Stats ─────────────────────────────────────────────── */

typedef struct {
    long txn_new_order, txn_payment, txn_order_status;
    long txn_delivery, txn_stock_level;
    long txn_order_status_by_name, txn_order_status_by_id;
    long txn_payment_by_name, txn_payment_by_id;
    long txn_delivery_schedule;
    long txn_new_order_normal, txn_new_order_rollback;
    long rows_inserted, rows_updated, rows_deleted;
    long new_order_rollbacks;
} WorkloadStats;

/* ── Schema Functions ───────────────────────────────────────────── */

Database *db_create(int32_t num_warehouses, TpccRng *rng);
void      db_destroy(Database *db);

/* ── Transaction Functions ──────────────────────────────────────── */

NewOrderResult    txn_new_order(Database *db, TpccRng *rng, WorkloadStats *stats);
NewOrderResult    txn_new_order_forced(Database *db, TpccRng *rng, WorkloadStats *stats, int force_rollback);
PaymentResult     txn_payment(Database *db, TpccRng *rng, WorkloadStats *stats);
PaymentResult     txn_payment_mode(Database *db, TpccRng *rng, WorkloadStats *stats, int by_name);
OrderStatusResult txn_order_status(Database *db, TpccRng *rng, WorkloadStats *stats);
OrderStatusResult txn_order_status_mode(Database *db, TpccRng *rng, WorkloadStats *stats, int by_name);
DeliveryResult    txn_delivery(Database *db, TpccRng *rng, WorkloadStats *stats);
DeliveryResult    txn_delivery_schedule(Database *db, TpccRng *rng, WorkloadStats *stats);
StockLevelResult  txn_stock_level(Database *db, TpccRng *rng, WorkloadStats *stats);

/* ── Helpers ────────────────────────────────────────────────────── */

void rng_random_string(TpccRng *rng, char *buf, int min_len, int max_len);
void rng_random_zip(TpccRng *rng, char *buf);

void      cust_name_idx_insert(CustNameIndex *idx, const char *last, const char *first, int32_t c_id);
Customer *cust_name_idx_lookup(Database *db, int32_t w_id, int32_t d_id, const char *last);

#endif /* H2_H */
