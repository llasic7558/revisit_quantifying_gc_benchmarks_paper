#include "h2.h"

/* ── Random helpers ───────────────────────────────────────────────── */

void rng_random_string(TpccRng *rng, char *buf, int min_len, int max_len)
{
    int len = rng_uniform(rng, min_len, max_len);
    for (int i = 0; i < len; i++)
        buf[i] = 'a' + rng_next_int(rng, 26);
    buf[len] = '\0';
}

void rng_random_zip(TpccRng *rng, char *buf)
{
    for (int i = 0; i < 4; i++)
        buf[i] = '0' + rng_next_int(rng, 10);
    buf[4] = '1'; buf[5] = '1'; buf[6] = '1';
    buf[7] = '1'; buf[8] = '1'; buf[9] = '\0';
}

static void rng_random_phone(TpccRng *rng, char *buf)
{
    for (int i = 0; i < 16; i++)
        buf[i] = '0' + rng_next_int(rng, 10);
    buf[16] = '\0';
}

/* ── Customer name index ──────────────────────────────────────────── */

static int cust_name_cmp(const void *a, const void *b)
{
    const CustNameEntry *ea = (const CustNameEntry *)a;
    const CustNameEntry *eb = (const CustNameEntry *)b;
    int c = strcmp(ea->c_last, eb->c_last);
    if (c != 0) return c;
    return ea->c_id - eb->c_id; /* matches Java: ORDER BY c_id */
}

void cust_name_idx_insert(CustNameIndex *idx, const char *last, const char *first, int32_t c_id)
{
    if (idx->count >= idx->capacity) {
        idx->capacity = idx->capacity ? idx->capacity * 2 : 64;
        idx->entries = (CustNameEntry *)TRACKED_REALLOC(idx->entries,
            (size_t)idx->capacity * sizeof(CustNameEntry));
    }
    CustNameEntry *e = &idx->entries[idx->count++];
    strncpy(e->c_last, last, 16);
    e->c_last[16] = '\0';
    strncpy(e->c_first, first, 16);
    e->c_first[16] = '\0';
    e->c_id = c_id;
}

static void cust_name_idx_sort(CustNameIndex *idx)
{
    qsort(idx->entries, (size_t)idx->count, sizeof(CustNameEntry), cust_name_cmp);
}

Customer *cust_name_idx_lookup(Database *db, int32_t w_id, int32_t d_id, const char *last)
{
    CustNameIndex *idx = &db->cust_name_idx[(w_id - 1) * TPCC_DIST_PER_WAREHOUSE + (d_id - 1)];
    int lo = 0, hi = idx->count - 1, first = -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        int c = strcmp(idx->entries[mid].c_last, last);
        if (c < 0) lo = mid + 1;
        else if (c > 0) hi = mid - 1;
        else { first = mid; hi = mid - 1; }
    }
    if (first < 0) return NULL;
    int last_idx = first;
    while (last_idx + 1 < idx->count && strcmp(idx->entries[last_idx + 1].c_last, last) == 0)
        last_idx++;
    int count = last_idx - first + 1;
    int median = first + count / 2; /* matches Java: ids.get(ids.size() / 2) */
    int32_t c_id = idx->entries[median].c_id;
    return (Customer *)btree_lookup(db->customer_pk, customer_key(w_id, d_id, c_id));
}

/* ── Population ───────────────────────────────────────────────────── */

static void populate_items(Database *db, TpccRng *rng)
{
    for (int32_t i = 1; i <= TPCC_NUM_ITEMS; i++) {
        Item *item = (Item *)TRACKED_MALLOC(sizeof(Item));
        item->i_id = i;
        item->i_im_id = rng_uniform(rng, 1, 10000);
        rng_random_string(rng, item->i_name, 14, 24);
        item->i_price = (double)rng_uniform(rng, 100, 10000) / 100.0;
        rng_random_string(rng, item->i_data, 26, 50);
        if (rng_uniform(rng, 1, 10) == 1) {
            int dlen = (int)strlen(item->i_data);
            int bound = dlen - 8 > 1 ? dlen - 8 : 1; /* match Java Math.max(len-8, 1) */
            int pos = rng_next_int(rng, bound);
            memcpy(item->i_data + pos, "ORIGINAL", 8);
        }
        btree_insert(db->item_pk, (uint64_t)i, item);
    }
}

static void populate_warehouse(Database *db, TpccRng *rng, int32_t w_id)
{
    Warehouse *w = (Warehouse *)TRACKED_MALLOC(sizeof(Warehouse));
    w->w_id = w_id;
    rng_random_string(rng, w->w_name, 6, 10);
    rng_random_string(rng, w->w_street_1, 10, 20);
    rng_random_string(rng, w->w_street_2, 10, 20);
    rng_random_string(rng, w->w_city, 10, 20);
    rng_random_string(rng, w->w_state, 2, 2);
    rng_random_zip(rng, w->w_zip);
    w->w_tax = (double)rng_uniform(rng, 0, 2000) / 10000.0;
    w->w_ytd = 300000.0;
    btree_insert(db->warehouse_pk, (uint64_t)w_id, w);
}

static void populate_district(Database *db, TpccRng *rng, int32_t w_id, int32_t d_id)
{
    District *d = (District *)TRACKED_MALLOC(sizeof(District));
    d->d_id = d_id;
    d->d_w_id = w_id;
    rng_random_string(rng, d->d_name, 6, 10);
    rng_random_string(rng, d->d_street_1, 10, 20);
    rng_random_string(rng, d->d_street_2, 10, 20);
    rng_random_string(rng, d->d_city, 10, 20);
    rng_random_string(rng, d->d_state, 2, 2);
    rng_random_zip(rng, d->d_zip);
    d->d_tax = (double)rng_uniform(rng, 0, 2000) / 10000.0;
    d->d_ytd = 30000.0;
    d->d_next_o_id = TPCC_ORD_PER_DISTRICT + 1;
    btree_insert(db->district_pk, district_key(w_id, d_id), d);
}

static void populate_customer(Database *db, TpccRng *rng, int32_t w_id, int32_t d_id, int32_t c_id)
{
    Customer *c = (Customer *)TRACKED_MALLOC(sizeof(Customer));
    c->c_id = c_id;
    c->c_d_id = d_id;
    c->c_w_id = w_id;
    rng_random_string(rng, c->c_first, 8, 16);
    c->c_middle[0] = 'O'; c->c_middle[1] = 'E'; c->c_middle[2] = '\0';
    if (c_id <= 1000)
        tpcc_last_name(c_id - 1, c->c_last);
    else
        tpcc_last_name(rng_nurand(rng, 255, 0, 999), c->c_last);
    rng_random_string(rng, c->c_street_1, 10, 20);
    rng_random_string(rng, c->c_street_2, 10, 20);
    rng_random_string(rng, c->c_city, 10, 20);
    rng_random_string(rng, c->c_state, 2, 2);
    rng_random_zip(rng, c->c_zip);
    rng_random_phone(rng, c->c_phone);
    snprintf(c->c_since, sizeof(c->c_since), "2024-01-01 00:00:00");
    if (rng_uniform(rng, 1, 10) == 1)
        strcpy(c->c_credit, "BC");
    else
        strcpy(c->c_credit, "GC");
    c->c_credit_lim = 50000.0;
    c->c_discount = (double)rng_uniform(rng, 0, 5000) / 10000.0;
    c->c_balance = -10.0;
    c->c_ytd_payment = 10.0;
    c->c_payment_cnt = 1;
    c->c_delivery_cnt = 0;
    c->c_last_order_id = 0;
    rng_random_string(rng, c->c_data, 300, 500);
    btree_insert(db->customer_pk, customer_key(w_id, d_id, c_id), c);

    CustNameIndex *idx = &db->cust_name_idx[(w_id - 1) * TPCC_DIST_PER_WAREHOUSE + (d_id - 1)];
    cust_name_idx_insert(idx, c->c_last, c->c_first, c_id);
}

static void populate_stock(Database *db, TpccRng *rng, int32_t w_id, int32_t i_id)
{
    Stock *s = (Stock *)TRACKED_MALLOC(sizeof(Stock));
    s->s_i_id = i_id;
    s->s_w_id = w_id;
    s->s_quantity = rng_uniform(rng, 10, 100);
    for (int i = 0; i < 10; i++)
        rng_random_string(rng, s->s_dist[i], 24, 24);
    s->s_ytd = 0;
    s->s_order_cnt = 0;
    s->s_remote_cnt = 0;
    rng_random_string(rng, s->s_data, 26, 50);
    if (rng_uniform(rng, 1, 10) == 1) {
        int dlen = (int)strlen(s->s_data);
        int bound = dlen - 8 > 1 ? dlen - 8 : 1; /* match Java Math.max(len-8, 1) */
        int pos = rng_next_int(rng, bound);
        memcpy(s->s_data + pos, "ORIGINAL", 8);
    }
    btree_insert(db->stock_pk, stock_key(w_id, i_id), s);
}

static void populate_orders(Database *db, TpccRng *rng, int32_t w_id, int32_t d_id)
{
    int32_t perm[TPCC_CUST_PER_DISTRICT];
    for (int32_t i = 0; i < TPCC_CUST_PER_DISTRICT; i++) perm[i] = i + 1;
    for (int32_t i = TPCC_CUST_PER_DISTRICT - 1; i > 0; i--) {
        int32_t j = rng_next_int(rng, i + 1);
        int32_t tmp = perm[i]; perm[i] = perm[j]; perm[j] = tmp;
    }

    for (int32_t o = 1; o <= TPCC_ORD_PER_DISTRICT; o++) {
        int32_t c_id = perm[o - 1];

        Order *ord = (Order *)TRACKED_MALLOC(sizeof(Order));
        ord->o_id = o;
        ord->o_d_id = d_id;
        ord->o_w_id = w_id;
        ord->o_c_id = c_id;
        snprintf(ord->o_entry_d, sizeof(ord->o_entry_d), "2024-01-01 00:00:00");
        ord->o_carrier_id = (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1)
                            ? rng_uniform(rng, 1, 10) : 0;
        int32_t ol_cnt = rng_uniform(rng, 5, 15);
        ord->o_ol_cnt = ol_cnt;
        ord->o_all_local = 1;
        btree_insert(db->order_pk, order_key(w_id, d_id, o), ord);

        Customer *cust = (Customer *)btree_lookup(db->customer_pk,
                                                   customer_key(w_id, d_id, c_id));
        if (cust) cust->c_last_order_id = o;

        if (o > TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT) {
            NewOrder *no = (NewOrder *)TRACKED_MALLOC(sizeof(NewOrder));
            no->no_o_id = o;
            no->no_d_id = d_id;
            no->no_w_id = w_id;
            btree_insert(db->neworder_pk, neworder_key(w_id, d_id, o), no);
        }

        for (int32_t ol = 1; ol <= ol_cnt; ol++) {
            OrderLine *line = (OrderLine *)TRACKED_MALLOC(sizeof(OrderLine));
            line->ol_o_id = o;
            line->ol_d_id = d_id;
            line->ol_w_id = w_id;
            line->ol_number = ol;
            line->ol_i_id = rng_uniform(rng, 1, TPCC_NUM_ITEMS);
            line->ol_supply_w_id = w_id;
            memset(line->ol_delivery_d, 0, sizeof(line->ol_delivery_d));
            if (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1)
                snprintf(line->ol_delivery_d, sizeof(line->ol_delivery_d), "2024-01-01 00:00:00");
            line->ol_quantity = 5;
            line->ol_amount = (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1)
                              ? 0.0 : (double)rng_uniform(rng, 1, 999999) / 100.0;
            rng_random_string(rng, line->ol_dist_info, 24, 24);
            btree_insert(db->orderline_pk, orderline_key(w_id, d_id, o, ol), line);
        }
    }

    for (int32_t c = 1; c <= TPCC_CUST_PER_DISTRICT; c++) {
        if (db->history_count >= db->history_capacity) {
            db->history_capacity = db->history_capacity ? db->history_capacity * 2 : 1024;
            db->history = (History *)TRACKED_REALLOC(db->history,
                (size_t)db->history_capacity * sizeof(History));
        }
        History *h = &db->history[db->history_count++];
        h->h_c_id = c;
        h->h_c_d_id = d_id;
        h->h_c_w_id = w_id;
        h->h_d_id = d_id;
        h->h_w_id = w_id;
        snprintf(h->h_date, sizeof(h->h_date), "2024-01-01 00:00:00");
        h->h_amount = 10.0;
        snprintf(h->h_data, sizeof(h->h_data), "init");
    }
}

/* ── Create / Destroy ─────────────────────────────────────────────── */

Database *db_create(int32_t num_warehouses, TpccRng *rng)
{
    Database *db = (Database *)TRACKED_CALLOC(1, sizeof(Database));
    db->num_warehouses = num_warehouses;
    db->warehouse_pk = btree_create();
    db->district_pk = btree_create();
    db->customer_pk = btree_create();
    db->order_pk = btree_create();
    db->neworder_pk = btree_create();
    db->orderline_pk = btree_create();
    db->item_pk = btree_create();
    db->stock_pk = btree_create();
    db->history = NULL;
    db->history_count = 0;
    db->history_capacity = 0;
    pthread_mutex_init(&db->txn_lock, NULL);

    int total_districts = num_warehouses * TPCC_DIST_PER_WAREHOUSE;
    db->cust_name_idx = (CustNameIndex *)TRACKED_CALLOC((size_t)total_districts,
                                                         sizeof(CustNameIndex));

    populate_items(db, rng);
    for (int32_t w = 1; w <= num_warehouses; w++) {
        populate_warehouse(db, rng, w);
        for (int32_t d = 1; d <= TPCC_DIST_PER_WAREHOUSE; d++) {
            populate_district(db, rng, w, d);
            for (int32_t c = 1; c <= TPCC_CUST_PER_DISTRICT; c++)
                populate_customer(db, rng, w, d, c);
            CustNameIndex *idx = &db->cust_name_idx[(w - 1) * TPCC_DIST_PER_WAREHOUSE + (d - 1)];
            cust_name_idx_sort(idx);
        }
        for (int32_t i = 1; i <= TPCC_NUM_ITEMS; i++)
            populate_stock(db, rng, w, i);
        for (int32_t d = 1; d <= TPCC_DIST_PER_WAREHOUSE; d++)
            populate_orders(db, rng, w, d);
    }

    return db;
}

static int free_value_cb(uint64_t key, void *value, void *ctx)
{
    (void)key; (void)ctx;
    TRACKED_FREE(value);
    return 0;
}

void db_destroy(Database *db)
{
    if (!db) return;
    btree_range_scan(db->item_pk, 0, UINT64_MAX, free_value_cb, NULL);
    btree_range_scan(db->warehouse_pk, 0, UINT64_MAX, free_value_cb, NULL);
    btree_range_scan(db->district_pk, 0, UINT64_MAX, free_value_cb, NULL);
    btree_range_scan(db->customer_pk, 0, UINT64_MAX, free_value_cb, NULL);
    btree_range_scan(db->order_pk, 0, UINT64_MAX, free_value_cb, NULL);
    btree_range_scan(db->neworder_pk, 0, UINT64_MAX, free_value_cb, NULL);
    btree_range_scan(db->orderline_pk, 0, UINT64_MAX, free_value_cb, NULL);
    btree_range_scan(db->stock_pk, 0, UINT64_MAX, free_value_cb, NULL);

    btree_destroy(db->item_pk);
    btree_destroy(db->warehouse_pk);
    btree_destroy(db->district_pk);
    btree_destroy(db->customer_pk);
    btree_destroy(db->order_pk);
    btree_destroy(db->neworder_pk);
    btree_destroy(db->orderline_pk);
    btree_destroy(db->stock_pk);

    int total_districts = db->num_warehouses * TPCC_DIST_PER_WAREHOUSE;
    for (int i = 0; i < total_districts; i++)
        TRACKED_FREE(db->cust_name_idx[i].entries);
    TRACKED_FREE(db->cust_name_idx);

    TRACKED_FREE(db->history);
    pthread_mutex_destroy(&db->txn_lock);
    TRACKED_FREE(db);
}
