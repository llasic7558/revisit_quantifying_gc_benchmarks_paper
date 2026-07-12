#include "h2.h"

/* ── Helpers ──────────────────────────────────────────────────────── */

static void current_timestamp(char *buf, size_t sz)
{
    snprintf(buf, sz, "2024-01-01 12:00:00");
}

/* ── Delivery scan helper ─────────────────────────────────────────── */

typedef struct {
    int32_t no_o_id;
    int found;
} DeliveryFirstCtx;

static int delivery_first_cb(uint64_t key, void *value, void *ctx)
{
    (void)key;
    DeliveryFirstCtx *dc = (DeliveryFirstCtx *)ctx;
    NewOrder *no = (NewOrder *)value;
    dc->no_o_id = no->no_o_id;
    dc->found = 1;
    return 1;  /* stop after first */
}

/* ── New Order ────────────────────────────────────────────────────── */

NewOrderResult txn_new_order(Database *db, TpccRng *rng, WorkloadStats *stats)
{
    return txn_new_order_forced(db, rng, stats, 0);
}

typedef struct {
    Stock *stock;
    int32_t s_quantity;
    int32_t s_ytd;
    int32_t s_order_cnt;
    int32_t s_remote_cnt;
} StockBackup;

NewOrderResult txn_new_order_forced(Database *db, TpccRng *rng, WorkloadStats *stats, int force_rollback)
{
    NewOrderResult res = {0, 0, 0.0, 0};
    int32_t w_id = rng_oe_random_int(rng, 1, db->num_warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    int32_t c_id = rng_oe_nurand1023(rng);

    District *dist = (District *)btree_lookup(db->district_pk, district_key(w_id, d_id));
    Customer *cust = (Customer *)btree_lookup(db->customer_pk, customer_key(w_id, d_id, c_id));
    Warehouse *wh = (Warehouse *)btree_lookup(db->warehouse_pk, (uint64_t)w_id);
    if (!dist || !cust || !wh) { stats->txn_new_order++; return res; }

    int32_t o_id = dist->d_next_o_id;
    dist->d_next_o_id++;
    stats->rows_updated++;

    int32_t ol_cnt = rng_oe_random_int(rng, 5, 15);
    res.ol_count = ol_cnt;
    res.o_id = o_id;
    double total = 0.0;
    int rollback = 0;
    uint64_t inserted_line_keys[15];
    int inserted_line_count = 0;
    StockBackup stock_backups[15];
    int stock_backup_count = 0;

    for (int32_t ol = 1; ol <= ol_cnt; ol++) {
        int32_t i_id = rng_oe_nurand8191(rng);
        if (ol == ol_cnt && force_rollback) {
            i_id = 2334432; /* DaCapo/Derby OE rollback sentinel */
            rollback = 1;
        }
        int32_t supply_w_id = w_id;
        if (db->num_warehouses > 1 && rng_oe_random_int(rng, 1, 100) == 1) {
            do { supply_w_id = rng_oe_random_int(rng, 1, db->num_warehouses); }
            while (supply_w_id == w_id);
        }
        int32_t qty = rng_oe_random_int(rng, 1, 10);

        Item *item = (Item *)btree_lookup(db->item_pk, (uint64_t)i_id);
        if (!item) { rollback = 1; break; }

        Stock *stock = (Stock *)btree_lookup(db->stock_pk, stock_key(supply_w_id, i_id));
        if (!stock) continue;

        if (stock_backup_count < 15) {
            stock_backups[stock_backup_count].stock = stock;
            stock_backups[stock_backup_count].s_quantity = stock->s_quantity;
            stock_backups[stock_backup_count].s_ytd = stock->s_ytd;
            stock_backups[stock_backup_count].s_order_cnt = stock->s_order_cnt;
            stock_backups[stock_backup_count].s_remote_cnt = stock->s_remote_cnt;
            stock_backup_count++;
        }

        stock->s_quantity -= qty;
        if (stock->s_quantity < 10) stock->s_quantity += 91;
        stock->s_ytd += qty;
        stock->s_order_cnt++;
        if (supply_w_id != w_id) stock->s_remote_cnt++;
        stats->rows_updated++;

        double ol_amount = (double)qty * item->i_price;
        total += ol_amount;

        OrderLine *line = (OrderLine *)TRACKED_MALLOC(sizeof(OrderLine));
        line->ol_o_id = o_id;
        line->ol_d_id = d_id;
        line->ol_w_id = w_id;
        line->ol_number = ol;
        line->ol_i_id = i_id;
        line->ol_supply_w_id = supply_w_id;
        memset(line->ol_delivery_d, 0, sizeof(line->ol_delivery_d));
        line->ol_quantity = qty;
        line->ol_amount = ol_amount;
        strncpy(line->ol_dist_info, stock->s_dist[d_id - 1], 24);
        line->ol_dist_info[24] = '\0';
        uint64_t line_key = orderline_key(w_id, d_id, o_id, ol);
        btree_insert(db->orderline_pk, line_key, line);
        if (inserted_line_count < 15)
            inserted_line_keys[inserted_line_count++] = line_key;
        stats->rows_inserted++;
    }

    if (rollback) {
        dist->d_next_o_id = o_id;
        for (int i = 0; i < inserted_line_count; i++) {
            OrderLine *line = (OrderLine *)btree_lookup(db->orderline_pk, inserted_line_keys[i]);
            if (line) {
                btree_delete(db->orderline_pk, inserted_line_keys[i]);
                TRACKED_FREE(line);
            }
        }
        for (int i = 0; i < stock_backup_count; i++) {
            Stock *stock = stock_backups[i].stock;
            stock->s_quantity = stock_backups[i].s_quantity;
            stock->s_ytd = stock_backups[i].s_ytd;
            stock->s_order_cnt = stock_backups[i].s_order_cnt;
            stock->s_remote_cnt = stock_backups[i].s_remote_cnt;
        }
        res.rollback = 1;
        res.total_amount = 0.0;
        stats->new_order_rollbacks++;
        stats->txn_new_order++;
        stats->txn_new_order_rollback++;
        return res;
    }

    total *= (1.0 - cust->c_discount) * (1.0 + wh->w_tax + dist->d_tax);
    res.total_amount = total;

    Order *ord = (Order *)TRACKED_MALLOC(sizeof(Order));
    ord->o_id = o_id;
    ord->o_d_id = d_id;
    ord->o_w_id = w_id;
    ord->o_c_id = c_id;
    current_timestamp(ord->o_entry_d, sizeof(ord->o_entry_d));
    ord->o_carrier_id = 0;
    ord->o_ol_cnt = ol_cnt;
    ord->o_all_local = 1;
    btree_insert(db->order_pk, order_key(w_id, d_id, o_id), ord);
    stats->rows_inserted++;

    NewOrder *no = (NewOrder *)TRACKED_MALLOC(sizeof(NewOrder));
    no->no_o_id = o_id;
    no->no_d_id = d_id;
    no->no_w_id = w_id;
    btree_insert(db->neworder_pk, neworder_key(w_id, d_id, o_id), no);
    stats->rows_inserted++;

    cust->c_last_order_id = o_id;

    stats->txn_new_order++;
    stats->txn_new_order_normal++;
    return res;
}

/* ── Payment ──────────────────────────────────────────────────────── */

PaymentResult txn_payment(Database *db, TpccRng *rng, WorkloadStats *stats)
{
    return txn_payment_mode(db, rng, stats, rng_oe_random_int(rng, 1, 100) <= 60);
}

PaymentResult txn_payment_mode(Database *db, TpccRng *rng, WorkloadStats *stats, int by_name)
{
    PaymentResult res = {0, 0.0};
    int32_t w_id = rng_oe_random_int(rng, 1, db->num_warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    double h_amount = (double)rng_oe_random_int(rng, 1, 500000) / 100.0;

    Warehouse *wh = (Warehouse *)btree_lookup(db->warehouse_pk, (uint64_t)w_id);
    District *dist = (District *)btree_lookup(db->district_pk, district_key(w_id, d_id));
    if (!wh || !dist) { stats->txn_payment++; return res; }

    wh->w_ytd += h_amount;
    dist->d_ytd += h_amount;
    stats->rows_updated += 2;

    Customer *cust = NULL;
    if (by_name) {
        char last[17];
        tpcc_last_name(rng_oe_nurand255(rng), last);
        cust = cust_name_idx_lookup(db, w_id, d_id, last);
    } else {
        int32_t c_id = rng_oe_nurand1023(rng);
        cust = (Customer *)btree_lookup(db->customer_pk, customer_key(w_id, d_id, c_id));
    }
    if (!cust) { stats->txn_payment++; return res; }

    cust->c_balance -= h_amount;
    cust->c_ytd_payment += h_amount;
    cust->c_payment_cnt++;
    stats->rows_updated++;

    if (strcmp(cust->c_credit, "BC") == 0) {
        char new_data[64];
        snprintf(new_data, sizeof(new_data), "%d %d %d %d %d %.2f",
                 cust->c_id, cust->c_d_id, cust->c_w_id, d_id, w_id, h_amount);
        size_t nlen = strlen(new_data);
        memmove(cust->c_data + nlen, cust->c_data, 500 - nlen);
        memcpy(cust->c_data, new_data, nlen);
        cust->c_data[500] = '\0';
    }

    if (db->history_count >= db->history_capacity) {
        db->history_capacity = db->history_capacity ? db->history_capacity * 2 : 1024;
        db->history = (History *)TRACKED_REALLOC(db->history,
            (size_t)db->history_capacity * sizeof(History));
    }
    History *h = &db->history[db->history_count++];
    h->h_c_id = cust->c_id;
    h->h_c_d_id = cust->c_d_id;
    h->h_c_w_id = cust->c_w_id;
    h->h_d_id = d_id;
    h->h_w_id = w_id;
    current_timestamp(h->h_date, sizeof(h->h_date));
    h->h_amount = h_amount;
    snprintf(h->h_data, sizeof(h->h_data), "%.4s %.4s", wh->w_name, dist->d_name);
    stats->rows_inserted++;

    res.c_id = cust->c_id;
    res.new_balance = cust->c_balance;
    stats->txn_payment++;
    if (by_name) stats->txn_payment_by_name++;
    else stats->txn_payment_by_id++;
    return res;
}

/* ── Order Status ─────────────────────────────────────────────────── */

OrderStatusResult txn_order_status(Database *db, TpccRng *rng, WorkloadStats *stats)
{
    return txn_order_status_mode(db, rng, stats, rng_oe_random_int(rng, 1, 100) <= 60);
}

OrderStatusResult txn_order_status_mode(Database *db, TpccRng *rng, WorkloadStats *stats, int by_name)
{
    OrderStatusResult res = {0, 0, 0};
    int32_t w_id = rng_oe_random_int(rng, 1, db->num_warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);

    Customer *cust = NULL;
    if (by_name) {
        char last[17];
        tpcc_last_name(rng_oe_nurand255(rng), last);
        cust = cust_name_idx_lookup(db, w_id, d_id, last);
    } else {
        int32_t c_id = rng_oe_nurand1023(rng);
        cust = (Customer *)btree_lookup(db->customer_pk, customer_key(w_id, d_id, c_id));
    }
    if (!cust) { stats->txn_order_status++; return res; }

    res.c_id = cust->c_id;
    int32_t o_id = cust->c_last_order_id;
    if (o_id <= 0) { stats->txn_order_status++; return res; }

    Order *ord = (Order *)btree_lookup(db->order_pk, order_key(w_id, d_id, o_id));
    if (!ord) { stats->txn_order_status++; return res; }

    res.o_id = o_id;
    res.ol_count = ord->o_ol_cnt;

    stats->txn_order_status++;
    if (by_name) stats->txn_order_status_by_name++;
    else stats->txn_order_status_by_id++;
    return res;
}

/* ── Delivery ─────────────────────────────────────────────────────── */

DeliveryResult txn_delivery(Database *db, TpccRng *rng, WorkloadStats *stats)
{
    DeliveryResult res = {0};
    int32_t w_id = rng_oe_random_int(rng, 1, db->num_warehouses);
    int32_t carrier_id = rng_oe_random_int(rng, 1, 10);

    for (int32_t d_id = 1; d_id <= TPCC_DIST_PER_WAREHOUSE; d_id++) {
        uint64_t lo = neworder_key(w_id, d_id, 0);
        uint64_t hi = neworder_key(w_id, d_id, 0x7FFF);

        DeliveryFirstCtx scan_ctx = {0, 0};
        btree_range_scan(db->neworder_pk, lo, hi, delivery_first_cb, &scan_ctx);
        if (!scan_ctx.found) continue;

        int32_t o_id = scan_ctx.no_o_id;

        NewOrder *no = (NewOrder *)btree_lookup(db->neworder_pk, neworder_key(w_id, d_id, o_id));
        if (no) {
            btree_delete(db->neworder_pk, neworder_key(w_id, d_id, o_id));
            TRACKED_FREE(no);
            stats->rows_deleted++;
        }

        Order *ord = (Order *)btree_lookup(db->order_pk, order_key(w_id, d_id, o_id));
        if (!ord) continue;
        ord->o_carrier_id = carrier_id;
        stats->rows_updated++;

        double total = 0.0;
        for (int32_t ol = 1; ol <= ord->o_ol_cnt; ol++) {
            OrderLine *line = (OrderLine *)btree_lookup(db->orderline_pk,
                orderline_key(w_id, d_id, o_id, ol));
            if (line) {
                total += line->ol_amount;
                current_timestamp(line->ol_delivery_d, sizeof(line->ol_delivery_d));
                stats->rows_updated++;
            }
        }

        Customer *cust = (Customer *)btree_lookup(db->customer_pk,
            customer_key(w_id, d_id, ord->o_c_id));
        if (cust) {
            cust->c_balance += total;
            cust->c_delivery_cnt++;
            stats->rows_updated++;
        }

        res.delivered_count++;
    }

    stats->txn_delivery++;
    return res;
}

DeliveryResult txn_delivery_schedule(Database *db, TpccRng *rng, WorkloadStats *stats)
{
    (void)db;
    (void)rng;
    DeliveryResult res = {0};
    stats->txn_delivery++;
    stats->txn_delivery_schedule++;
    return res;
}

/* ── Stock Level ──────────────────────────────────────────────────── */

StockLevelResult txn_stock_level(Database *db, TpccRng *rng, WorkloadStats *stats)
{
    StockLevelResult res = {0};
    int32_t w_id = rng_oe_random_int(rng, 1, db->num_warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    int32_t threshold = rng_oe_random_int(rng, 10, 20);

    District *dist = (District *)btree_lookup(db->district_pk, district_key(w_id, d_id));
    if (!dist) { stats->txn_stock_level++; return res; }

    int32_t o_id_hi = dist->d_next_o_id - 1;
    int32_t o_id_lo = o_id_hi - 20;
    if (o_id_lo < 1) o_id_lo = 1;

    int32_t seen_items[512];
    int seen_count = 0;

    for (int32_t o = o_id_lo; o <= o_id_hi; o++) {
        Order *ord = (Order *)btree_lookup(db->order_pk, order_key(w_id, d_id, o));
        if (!ord) continue;
        for (int32_t ol = 1; ol <= ord->o_ol_cnt; ol++) {
            OrderLine *line = (OrderLine *)btree_lookup(db->orderline_pk,
                orderline_key(w_id, d_id, o, ol));
            if (!line) continue;
            int dup = 0;
            for (int i = 0; i < seen_count; i++) {
                if (seen_items[i] == line->ol_i_id) { dup = 1; break; }
            }
            if (!dup && seen_count < 512) {
                seen_items[seen_count++] = line->ol_i_id;
            }
        }
    }

    int32_t low = 0;
    for (int i = 0; i < seen_count; i++) {
        Stock *s = (Stock *)btree_lookup(db->stock_pk, stock_key(w_id, seen_items[i]));
        if (s && s->s_quantity < threshold) low++;
    }

    res.low_stock_count = low;
    stats->txn_stock_level++;
    return res;
}
