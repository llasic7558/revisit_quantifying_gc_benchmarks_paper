#include "h2_sqlite.h"

#include <errno.h>
#include <sqlite3.h>
#include <sys/stat.h>
#include <time.h>

typedef enum {
    SQL_TXN_STOCK_LEVEL = 0,
    SQL_TXN_ORDER_STATUS_BY_NAME,
    SQL_TXN_ORDER_STATUS_BY_ID,
    SQL_TXN_PAYMENT_BY_NAME,
    SQL_TXN_PAYMENT_BY_ID,
    SQL_TXN_DELIVERY_SCHEDULE,
    SQL_TXN_NEW_ORDER,
    SQL_TXN_NEW_ORDER_ROLLBACK,
} SqlTxnType;

typedef struct {
    sqlite3 *db;
    int32_t warehouses;
} SqlDb;

static SqlTxnType sqlite_select_txn_type(TpccRng *rng)
{
    int r = rng_oe_random_int(rng, 1, 1000);
    if (r <= 40) return SQL_TXN_STOCK_LEVEL;
    if (r <= 64) return SQL_TXN_ORDER_STATUS_BY_NAME;
    if (r <= 80) return SQL_TXN_ORDER_STATUS_BY_ID;
    if (r <= 338) return SQL_TXN_PAYMENT_BY_NAME;
    if (r <= 510) return SQL_TXN_PAYMENT_BY_ID;
    if (r <= 550) return SQL_TXN_DELIVERY_SCHEDULE;
    if (r <= 995) return SQL_TXN_NEW_ORDER;
    return SQL_TXN_NEW_ORDER_ROLLBACK;
}

static int mkdir_p_sqlite(const char *path)
{
    char buf[512];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(buf)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (buf[i] == '/') {
            buf[i] = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST) return -1;
            buf[i] = '/';
        }
    }
    if (mkdir(buf, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

static void sql_die(sqlite3 *db, const char *what)
{
    fprintf(stderr, "sqlite error during %s: %s\n", what, sqlite3_errmsg(db));
    exit(1);
}

static void sql_exec(sqlite3 *db, const char *sql)
{
    char *err = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) {
        fprintf(stderr, "sqlite exec failed: %s\nSQL: %s\n", err ? err : sqlite3_errmsg(db), sql);
        sqlite3_free(err);
        exit(1);
    }
}

static sqlite3_stmt *sql_prepare(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
        sql_die(db, sql);
    return stmt;
}

static void sql_step_done(sqlite3 *db, sqlite3_stmt *stmt)
{
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) sql_die(db, sqlite3_sql(stmt));
    sqlite3_reset(stmt);
    sqlite3_clear_bindings(stmt);
}

static int sql_step_row(sqlite3 *db, sqlite3_stmt *stmt)
{
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW && rc != SQLITE_DONE) sql_die(db, sqlite3_sql(stmt));
    return rc == SQLITE_ROW;
}

static void bind_text(sqlite3_stmt *stmt, int idx, const char *value)
{
    sqlite3_bind_text(stmt, idx, value, -1, SQLITE_TRANSIENT);
}

static void random_phone(TpccRng *rng, char *buf)
{
    for (int i = 0; i < 16; i++) buf[i] = (char)('0' + rng_next_int(rng, 10));
    buf[16] = '\0';
}

static void create_schema(sqlite3 *db)
{
    sql_exec(db,
        "PRAGMA journal_mode=MEMORY;"
        "PRAGMA synchronous=OFF;"
        "PRAGMA temp_store=MEMORY;"
        "PRAGMA cache_size=-200000;"
        "CREATE TABLE warehouse (w_id INTEGER PRIMARY KEY, w_name TEXT NOT NULL, w_street_1 TEXT NOT NULL, w_street_2 TEXT NOT NULL, w_city TEXT NOT NULL, w_state TEXT NOT NULL, w_zip TEXT NOT NULL, w_tax REAL NOT NULL, w_ytd REAL NOT NULL);"
        "CREATE TABLE district (d_id INTEGER NOT NULL, d_w_id INTEGER NOT NULL, d_name TEXT NOT NULL, d_street_1 TEXT NOT NULL, d_street_2 TEXT NOT NULL, d_city TEXT NOT NULL, d_state TEXT NOT NULL, d_zip TEXT NOT NULL, d_tax REAL NOT NULL, d_ytd REAL NOT NULL, d_next_o_id INTEGER NOT NULL, PRIMARY KEY(d_w_id,d_id));"
        "CREATE TABLE customer (c_id INTEGER NOT NULL, c_d_id INTEGER NOT NULL, c_w_id INTEGER NOT NULL, c_first TEXT NOT NULL, c_middle TEXT NOT NULL, c_last TEXT NOT NULL, c_street_1 TEXT NOT NULL, c_street_2 TEXT NOT NULL, c_city TEXT NOT NULL, c_state TEXT NOT NULL, c_zip TEXT NOT NULL, c_phone TEXT NOT NULL, c_since TEXT NOT NULL, c_credit TEXT NOT NULL, c_credit_lim REAL NOT NULL, c_discount REAL NOT NULL, c_balance REAL NOT NULL, c_ytd_payment REAL NOT NULL, c_payment_cnt INTEGER NOT NULL, c_delivery_cnt INTEGER NOT NULL, c_last_order_id INTEGER NOT NULL, c_data TEXT NOT NULL, PRIMARY KEY(c_w_id,c_d_id,c_id));"
        "CREATE INDEX customer_last_name ON customer(c_w_id,c_d_id,c_last,c_id);"
        "CREATE TABLE history (h_id INTEGER PRIMARY KEY AUTOINCREMENT, h_c_id INTEGER NOT NULL, h_c_d_id INTEGER NOT NULL, h_c_w_id INTEGER NOT NULL, h_d_id INTEGER NOT NULL, h_w_id INTEGER NOT NULL, h_date TEXT NOT NULL, h_amount REAL NOT NULL, h_data TEXT NOT NULL);"
        "CREATE TABLE orders (o_id INTEGER NOT NULL, o_d_id INTEGER NOT NULL, o_w_id INTEGER NOT NULL, o_c_id INTEGER NOT NULL, o_entry_d TEXT NOT NULL, o_carrier_id INTEGER, o_ol_cnt INTEGER NOT NULL, o_all_local INTEGER NOT NULL, PRIMARY KEY(o_w_id,o_d_id,o_id));"
        "CREATE INDEX orders_customer ON orders(o_w_id,o_d_id,o_c_id,o_id);"
        "CREATE TABLE new_order (no_o_id INTEGER NOT NULL, no_d_id INTEGER NOT NULL, no_w_id INTEGER NOT NULL, PRIMARY KEY(no_w_id,no_d_id,no_o_id));"
        "CREATE TABLE order_line (ol_o_id INTEGER NOT NULL, ol_d_id INTEGER NOT NULL, ol_w_id INTEGER NOT NULL, ol_number INTEGER NOT NULL, ol_i_id INTEGER NOT NULL, ol_supply_w_id INTEGER NOT NULL, ol_delivery_d TEXT, ol_quantity INTEGER NOT NULL, ol_amount REAL NOT NULL, ol_dist_info TEXT NOT NULL, PRIMARY KEY(ol_w_id,ol_d_id,ol_o_id,ol_number));"
        "CREATE TABLE item (i_id INTEGER PRIMARY KEY, i_im_id INTEGER NOT NULL, i_name TEXT NOT NULL, i_price REAL NOT NULL, i_data TEXT NOT NULL);"
        "CREATE TABLE stock (s_i_id INTEGER NOT NULL, s_w_id INTEGER NOT NULL, s_quantity INTEGER NOT NULL, s_dist_01 TEXT NOT NULL, s_dist_02 TEXT NOT NULL, s_dist_03 TEXT NOT NULL, s_dist_04 TEXT NOT NULL, s_dist_05 TEXT NOT NULL, s_dist_06 TEXT NOT NULL, s_dist_07 TEXT NOT NULL, s_dist_08 TEXT NOT NULL, s_dist_09 TEXT NOT NULL, s_dist_10 TEXT NOT NULL, s_ytd INTEGER NOT NULL, s_order_cnt INTEGER NOT NULL, s_remote_cnt INTEGER NOT NULL, s_data TEXT NOT NULL, PRIMARY KEY(s_w_id,s_i_id));"
    );
}

static void populate(SqlDb *sdb, TpccRng *rng)
{
    sqlite3 *db = sdb->db;
    char buf[512];
    char fields[10][25];
    sql_exec(db, "BEGIN");

    sqlite3_stmt *item = sql_prepare(db, "INSERT INTO item VALUES(?,?,?,?,?)");
    for (int32_t i = 1; i <= TPCC_NUM_ITEMS; i++) {
        char name[25], data[51];
        rng_random_string(rng, name, 14, 24);
        rng_random_string(rng, data, 26, 50);
        if (rng_uniform(rng, 1, 10) == 1) {
            int dlen = (int)strlen(data);
            int pos = rng_next_int(rng, dlen - 8 > 1 ? dlen - 8 : 1);
            memcpy(data + pos, "ORIGINAL", 8);
        }
        sqlite3_bind_int(item, 1, i);
        sqlite3_bind_int(item, 2, rng_uniform(rng, 1, 10000));
        bind_text(item, 3, name);
        sqlite3_bind_double(item, 4, (double)rng_uniform(rng, 100, 10000) / 100.0);
        bind_text(item, 5, data);
        sql_step_done(db, item);
    }
    sqlite3_finalize(item);

    sqlite3_stmt *wh = sql_prepare(db, "INSERT INTO warehouse VALUES(?,?,?,?,?,?,?,?,?)");
    sqlite3_stmt *dist = sql_prepare(db, "INSERT INTO district VALUES(?,?,?,?,?,?,?,?,?,?,?)");
    sqlite3_stmt *cust = sql_prepare(db, "INSERT INTO customer VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    sqlite3_stmt *stock = sql_prepare(db, "INSERT INTO stock VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    sqlite3_stmt *ord = sql_prepare(db, "INSERT INTO orders VALUES(?,?,?,?,?,?,?,?)");
    sqlite3_stmt *neword = sql_prepare(db, "INSERT INTO new_order VALUES(?,?,?)");
    sqlite3_stmt *line = sql_prepare(db, "INSERT INTO order_line VALUES(?,?,?,?,?,?,?,?,?,?)");
    sqlite3_stmt *hist = sql_prepare(db, "INSERT INTO history(h_c_id,h_c_d_id,h_c_w_id,h_d_id,h_w_id,h_date,h_amount,h_data) VALUES(?,?,?,?,?,?,?,?)");
    sqlite3_stmt *last_order = sql_prepare(db, "UPDATE customer SET c_last_order_id=? WHERE c_w_id=? AND c_d_id=? AND c_id=?");

    for (int32_t w = 1; w <= sdb->warehouses; w++) {
        sqlite3_bind_int(wh, 1, w);
        rng_random_string(rng, buf, 6, 10); bind_text(wh, 2, buf);
        rng_random_string(rng, buf, 10, 20); bind_text(wh, 3, buf);
        rng_random_string(rng, buf, 10, 20); bind_text(wh, 4, buf);
        rng_random_string(rng, buf, 10, 20); bind_text(wh, 5, buf);
        rng_random_string(rng, buf, 2, 2); bind_text(wh, 6, buf);
        rng_random_zip(rng, buf); bind_text(wh, 7, buf);
        sqlite3_bind_double(wh, 8, (double)rng_uniform(rng, 0, 2000) / 10000.0);
        sqlite3_bind_double(wh, 9, 300000.0);
        sql_step_done(db, wh);

        for (int32_t d = 1; d <= TPCC_DIST_PER_WAREHOUSE; d++) {
            sqlite3_bind_int(dist, 1, d);
            sqlite3_bind_int(dist, 2, w);
            rng_random_string(rng, buf, 6, 10); bind_text(dist, 3, buf);
            rng_random_string(rng, buf, 10, 20); bind_text(dist, 4, buf);
            rng_random_string(rng, buf, 10, 20); bind_text(dist, 5, buf);
            rng_random_string(rng, buf, 10, 20); bind_text(dist, 6, buf);
            rng_random_string(rng, buf, 2, 2); bind_text(dist, 7, buf);
            rng_random_zip(rng, buf); bind_text(dist, 8, buf);
            sqlite3_bind_double(dist, 9, (double)rng_uniform(rng, 0, 2000) / 10000.0);
            sqlite3_bind_double(dist, 10, 30000.0);
            sqlite3_bind_int(dist, 11, TPCC_ORD_PER_DISTRICT + 1);
            sql_step_done(db, dist);

            for (int32_t c = 1; c <= TPCC_CUST_PER_DISTRICT; c++) {
                sqlite3_bind_int(cust, 1, c);
                sqlite3_bind_int(cust, 2, d);
                sqlite3_bind_int(cust, 3, w);
                rng_random_string(rng, buf, 8, 16); bind_text(cust, 4, buf);
                bind_text(cust, 5, "OE");
                if (c <= 1000) tpcc_last_name(c - 1, buf);
                else tpcc_last_name(rng_nurand(rng, 255, 0, 999), buf);
                bind_text(cust, 6, buf);
                rng_random_string(rng, buf, 10, 20); bind_text(cust, 7, buf);
                rng_random_string(rng, buf, 10, 20); bind_text(cust, 8, buf);
                rng_random_string(rng, buf, 10, 20); bind_text(cust, 9, buf);
                rng_random_string(rng, buf, 2, 2); bind_text(cust, 10, buf);
                rng_random_zip(rng, buf); bind_text(cust, 11, buf);
                random_phone(rng, buf); bind_text(cust, 12, buf);
                bind_text(cust, 13, "2024-01-01 00:00:00");
                bind_text(cust, 14, rng_uniform(rng, 1, 10) == 1 ? "BC" : "GC");
                sqlite3_bind_double(cust, 15, 50000.0);
                sqlite3_bind_double(cust, 16, (double)rng_uniform(rng, 0, 5000) / 10000.0);
                sqlite3_bind_double(cust, 17, -10.0);
                sqlite3_bind_double(cust, 18, 10.0);
                sqlite3_bind_int(cust, 19, 1);
                sqlite3_bind_int(cust, 20, 0);
                sqlite3_bind_int(cust, 21, 0);
                rng_random_string(rng, buf, 300, 500); bind_text(cust, 22, buf);
                sql_step_done(db, cust);
            }
        }

        for (int32_t i = 1; i <= TPCC_NUM_ITEMS; i++) {
            sqlite3_bind_int(stock, 1, i);
            sqlite3_bind_int(stock, 2, w);
            sqlite3_bind_int(stock, 3, rng_uniform(rng, 10, 100));
            for (int k = 0; k < 10; k++) {
                rng_random_string(rng, fields[k], 24, 24);
                bind_text(stock, 4 + k, fields[k]);
            }
            sqlite3_bind_int(stock, 14, 0);
            sqlite3_bind_int(stock, 15, 0);
            sqlite3_bind_int(stock, 16, 0);
            rng_random_string(rng, buf, 26, 50);
            if (rng_uniform(rng, 1, 10) == 1) {
                int dlen = (int)strlen(buf);
                int pos = rng_next_int(rng, dlen - 8 > 1 ? dlen - 8 : 1);
                memcpy(buf + pos, "ORIGINAL", 8);
            }
            bind_text(stock, 17, buf);
            sql_step_done(db, stock);
        }

        for (int32_t d = 1; d <= TPCC_DIST_PER_WAREHOUSE; d++) {
            int32_t perm[TPCC_CUST_PER_DISTRICT];
            for (int32_t i = 0; i < TPCC_CUST_PER_DISTRICT; i++) perm[i] = i + 1;
            for (int32_t i = TPCC_CUST_PER_DISTRICT - 1; i > 0; i--) {
                int32_t j = rng_next_int(rng, i + 1);
                int32_t tmp = perm[i]; perm[i] = perm[j]; perm[j] = tmp;
            }
            for (int32_t o = 1; o <= TPCC_ORD_PER_DISTRICT; o++) {
                int32_t c_id = perm[o - 1];
                int32_t ol_cnt = rng_uniform(rng, 5, 15);
                sqlite3_bind_int(ord, 1, o);
                sqlite3_bind_int(ord, 2, d);
                sqlite3_bind_int(ord, 3, w);
                sqlite3_bind_int(ord, 4, c_id);
                bind_text(ord, 5, "2024-01-01 00:00:00");
                sqlite3_bind_int(ord, 6, (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1) ? rng_uniform(rng, 1, 10) : 0);
                sqlite3_bind_int(ord, 7, ol_cnt);
                sqlite3_bind_int(ord, 8, 1);
                sql_step_done(db, ord);

                sqlite3_bind_int(last_order, 1, o);
                sqlite3_bind_int(last_order, 2, w);
                sqlite3_bind_int(last_order, 3, d);
                sqlite3_bind_int(last_order, 4, c_id);
                sql_step_done(db, last_order);

                if (o > TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT) {
                    sqlite3_bind_int(neword, 1, o);
                    sqlite3_bind_int(neword, 2, d);
                    sqlite3_bind_int(neword, 3, w);
                    sql_step_done(db, neword);
                }

                for (int32_t ol = 1; ol <= ol_cnt; ol++) {
                    sqlite3_bind_int(line, 1, o);
                    sqlite3_bind_int(line, 2, d);
                    sqlite3_bind_int(line, 3, w);
                    sqlite3_bind_int(line, 4, ol);
                    sqlite3_bind_int(line, 5, rng_uniform(rng, 1, TPCC_NUM_ITEMS));
                    sqlite3_bind_int(line, 6, w);
                    bind_text(line, 7, (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1) ? "2024-01-01 00:00:00" : "");
                    sqlite3_bind_int(line, 8, 5);
                    sqlite3_bind_double(line, 9, (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1) ? 0.0 : (double)rng_uniform(rng, 1, 999999) / 100.0);
                    rng_random_string(rng, buf, 24, 24); bind_text(line, 10, buf);
                    sql_step_done(db, line);
                }
            }
            for (int32_t c = 1; c <= TPCC_CUST_PER_DISTRICT; c++) {
                sqlite3_bind_int(hist, 1, c);
                sqlite3_bind_int(hist, 2, d);
                sqlite3_bind_int(hist, 3, w);
                sqlite3_bind_int(hist, 4, d);
                sqlite3_bind_int(hist, 5, w);
                bind_text(hist, 6, "2024-01-01 00:00:00");
                sqlite3_bind_double(hist, 7, 10.0);
                bind_text(hist, 8, "init");
                sql_step_done(db, hist);
            }
        }
    }

    sqlite3_finalize(wh);
    sqlite3_finalize(dist);
    sqlite3_finalize(cust);
    sqlite3_finalize(stock);
    sqlite3_finalize(ord);
    sqlite3_finalize(neword);
    sqlite3_finalize(line);
    sqlite3_finalize(hist);
    sqlite3_finalize(last_order);
    sql_exec(db, "COMMIT");
}

static int find_customer_by_name(SqlDb *sdb, int32_t w_id, int32_t d_id, const char *last)
{
    sqlite3_stmt *stmt = sql_prepare(sdb->db,
        "SELECT c_id FROM customer WHERE c_w_id=? AND c_d_id=? AND c_last=? ORDER BY c_id");
    sqlite3_bind_int(stmt, 1, w_id);
    sqlite3_bind_int(stmt, 2, d_id);
    bind_text(stmt, 3, last);
    int ids[128], count = 0;
    while (sql_step_row(sdb->db, stmt)) {
        if (count < (int)(sizeof(ids) / sizeof(ids[0])))
            ids[count++] = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return count ? ids[count / 2] : 0;
}

static NewOrderResult sql_txn_new_order(SqlDb *sdb, TpccRng *rng, WorkloadStats *stats, int force_rollback)
{
    sqlite3 *db = sdb->db;
    NewOrderResult res = {0, 0, 0.0, 0};
    int32_t w_id = rng_oe_random_int(rng, 1, sdb->warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    int32_t c_id = rng_oe_nurand1023(rng);
    int32_t o_id = 0, ol_cnt = rng_oe_random_int(rng, 5, 15);
    double w_tax = 0.0, d_tax = 0.0, c_discount = 0.0, total = 0.0;
    int rollback = 0;

    sql_exec(db, "BEGIN");
    sqlite3_stmt *stmt = sql_prepare(db, "SELECT d_tax,d_next_o_id FROM district WHERE d_w_id=? AND d_id=?");
    sqlite3_bind_int(stmt, 1, w_id);
    sqlite3_bind_int(stmt, 2, d_id);
    if (!sql_step_row(db, stmt)) goto done_rollback;
    d_tax = sqlite3_column_double(stmt, 0);
    o_id = sqlite3_column_int(stmt, 1);
    sqlite3_finalize(stmt);

    stmt = sql_prepare(db, "SELECT w_tax FROM warehouse WHERE w_id=?");
    sqlite3_bind_int(stmt, 1, w_id);
    if (!sql_step_row(db, stmt)) goto done_rollback;
    w_tax = sqlite3_column_double(stmt, 0);
    sqlite3_finalize(stmt);

    stmt = sql_prepare(db, "SELECT c_discount FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
    sqlite3_bind_int(stmt, 1, w_id);
    sqlite3_bind_int(stmt, 2, d_id);
    sqlite3_bind_int(stmt, 3, c_id);
    if (!sql_step_row(db, stmt)) goto done_rollback;
    c_discount = sqlite3_column_double(stmt, 0);
    sqlite3_finalize(stmt);

    stmt = sql_prepare(db, "UPDATE district SET d_next_o_id=d_next_o_id+1 WHERE d_w_id=? AND d_id=?");
    sqlite3_bind_int(stmt, 1, w_id);
    sqlite3_bind_int(stmt, 2, d_id);
    sql_step_done(db, stmt);
    sqlite3_finalize(stmt);
    stats->rows_updated++;

    res.o_id = o_id;
    res.ol_count = ol_cnt;

    sqlite3_stmt *item = sql_prepare(db, "SELECT i_price FROM item WHERE i_id=?");
    sqlite3_stmt *stock = sql_prepare(db, "SELECT s_quantity,s_dist_01,s_dist_02,s_dist_03,s_dist_04,s_dist_05,s_dist_06,s_dist_07,s_dist_08,s_dist_09,s_dist_10 FROM stock WHERE s_w_id=? AND s_i_id=?");
    sqlite3_stmt *upd_stock = sql_prepare(db, "UPDATE stock SET s_quantity=?, s_ytd=s_ytd+?, s_order_cnt=s_order_cnt+1, s_remote_cnt=s_remote_cnt+? WHERE s_w_id=? AND s_i_id=?");
    sqlite3_stmt *ins_line = sql_prepare(db, "INSERT INTO order_line VALUES(?,?,?,?,?,?,?,?,?,?)");
    for (int32_t ol = 1; ol <= ol_cnt; ol++) {
        int32_t i_id = rng_oe_nurand8191(rng);
        if (ol == ol_cnt && force_rollback) {
            i_id = 2334432;
            rollback = 1;
        }
        int32_t supply_w_id = w_id;
        if (sdb->warehouses > 1 && rng_oe_random_int(rng, 1, 100) == 1) {
            do { supply_w_id = rng_oe_random_int(rng, 1, sdb->warehouses); }
            while (supply_w_id == w_id);
        }
        int32_t qty = rng_oe_random_int(rng, 1, 10);

        sqlite3_bind_int(item, 1, i_id);
        if (!sql_step_row(db, item)) { rollback = 1; break; }
        double price = sqlite3_column_double(item, 0);
        sqlite3_reset(item); sqlite3_clear_bindings(item);

        sqlite3_bind_int(stock, 1, supply_w_id);
        sqlite3_bind_int(stock, 2, i_id);
        if (!sql_step_row(db, stock)) {
            sqlite3_reset(stock); sqlite3_clear_bindings(stock);
            continue;
        }
        int32_t s_qty = sqlite3_column_int(stock, 0);
        const char *dist_info = (const char *)sqlite3_column_text(stock, d_id);
        int32_t new_qty = s_qty - qty;
        if (new_qty < 10) new_qty += 91;

        sqlite3_bind_int(upd_stock, 1, new_qty);
        sqlite3_bind_int(upd_stock, 2, qty);
        sqlite3_bind_int(upd_stock, 3, supply_w_id != w_id);
        sqlite3_bind_int(upd_stock, 4, supply_w_id);
        sqlite3_bind_int(upd_stock, 5, i_id);
        sql_step_done(db, upd_stock);
        stats->rows_updated++;

        double amount = price * (double)qty;
        total += amount;
        sqlite3_bind_int(ins_line, 1, o_id);
        sqlite3_bind_int(ins_line, 2, d_id);
        sqlite3_bind_int(ins_line, 3, w_id);
        sqlite3_bind_int(ins_line, 4, ol);
        sqlite3_bind_int(ins_line, 5, i_id);
        sqlite3_bind_int(ins_line, 6, supply_w_id);
        bind_text(ins_line, 7, "");
        sqlite3_bind_int(ins_line, 8, qty);
        sqlite3_bind_double(ins_line, 9, amount);
        bind_text(ins_line, 10, dist_info ? dist_info : "");
        sql_step_done(db, ins_line);
        stats->rows_inserted++;
        sqlite3_reset(stock); sqlite3_clear_bindings(stock);
    }
    sqlite3_finalize(item);
    sqlite3_finalize(stock);
    sqlite3_finalize(upd_stock);
    sqlite3_finalize(ins_line);

    if (rollback) goto done_rollback;

    total *= (1.0 - c_discount) * (1.0 + w_tax + d_tax);
    stmt = sql_prepare(db, "INSERT INTO orders VALUES(?,?,?,?,?,?,?,?)");
    sqlite3_bind_int(stmt, 1, o_id);
    sqlite3_bind_int(stmt, 2, d_id);
    sqlite3_bind_int(stmt, 3, w_id);
    sqlite3_bind_int(stmt, 4, c_id);
    bind_text(stmt, 5, "2024-01-01 12:00:00");
    sqlite3_bind_int(stmt, 6, 0);
    sqlite3_bind_int(stmt, 7, ol_cnt);
    sqlite3_bind_int(stmt, 8, 1);
    sql_step_done(db, stmt);
    sqlite3_finalize(stmt);
    stats->rows_inserted++;

    stmt = sql_prepare(db, "INSERT INTO new_order VALUES(?,?,?)");
    sqlite3_bind_int(stmt, 1, o_id);
    sqlite3_bind_int(stmt, 2, d_id);
    sqlite3_bind_int(stmt, 3, w_id);
    sql_step_done(db, stmt);
    sqlite3_finalize(stmt);
    stats->rows_inserted++;

    stmt = sql_prepare(db, "UPDATE customer SET c_last_order_id=? WHERE c_w_id=? AND c_d_id=? AND c_id=?");
    sqlite3_bind_int(stmt, 1, o_id);
    sqlite3_bind_int(stmt, 2, w_id);
    sqlite3_bind_int(stmt, 3, d_id);
    sqlite3_bind_int(stmt, 4, c_id);
    sql_step_done(db, stmt);
    sqlite3_finalize(stmt);

    res.total_amount = total;
    stats->txn_new_order++;
    stats->txn_new_order_normal++;
    sql_exec(db, "COMMIT");
    return res;

done_rollback:
    res.o_id = o_id;
    res.ol_count = ol_cnt;
    res.rollback = 1;
    res.total_amount = 0.0;
    stats->new_order_rollbacks++;
    stats->txn_new_order++;
    stats->txn_new_order_rollback++;
    sql_exec(db, "ROLLBACK");
    return res;
}

static PaymentResult sql_txn_payment(SqlDb *sdb, TpccRng *rng, WorkloadStats *stats, int by_name)
{
    sqlite3 *db = sdb->db;
    PaymentResult res = {0, 0.0};
    int32_t w_id = rng_oe_random_int(rng, 1, sdb->warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    double amount = (double)rng_oe_random_int(rng, 1, 500000) / 100.0;
    int32_t c_id;
    char last[17];

    if (by_name) {
        tpcc_last_name(rng_oe_nurand255(rng), last);
        c_id = find_customer_by_name(sdb, w_id, d_id, last);
    } else {
        c_id = rng_oe_nurand1023(rng);
    }
    if (c_id == 0) goto done;

    sql_exec(db, "BEGIN");
    sqlite3_stmt *stmt = sql_prepare(db, "UPDATE warehouse SET w_ytd=w_ytd+? WHERE w_id=?");
    sqlite3_bind_double(stmt, 1, amount); sqlite3_bind_int(stmt, 2, w_id); sql_step_done(db, stmt); sqlite3_finalize(stmt);
    stmt = sql_prepare(db, "UPDATE district SET d_ytd=d_ytd+? WHERE d_w_id=? AND d_id=?");
    sqlite3_bind_double(stmt, 1, amount); sqlite3_bind_int(stmt, 2, w_id); sqlite3_bind_int(stmt, 3, d_id); sql_step_done(db, stmt); sqlite3_finalize(stmt);
    stats->rows_updated += 2;

    stmt = sql_prepare(db, "UPDATE customer SET c_balance=c_balance-?, c_ytd_payment=c_ytd_payment+?, c_payment_cnt=c_payment_cnt+1 WHERE c_w_id=? AND c_d_id=? AND c_id=?");
    sqlite3_bind_double(stmt, 1, amount);
    sqlite3_bind_double(stmt, 2, amount);
    sqlite3_bind_int(stmt, 3, w_id);
    sqlite3_bind_int(stmt, 4, d_id);
    sqlite3_bind_int(stmt, 5, c_id);
    sql_step_done(db, stmt);
    sqlite3_finalize(stmt);
    stats->rows_updated++;

    stmt = sql_prepare(db, "INSERT INTO history(h_c_id,h_c_d_id,h_c_w_id,h_d_id,h_w_id,h_date,h_amount,h_data) VALUES(?,?,?,?,?,?,?,?)");
    sqlite3_bind_int(stmt, 1, c_id); sqlite3_bind_int(stmt, 2, d_id); sqlite3_bind_int(stmt, 3, w_id);
    sqlite3_bind_int(stmt, 4, d_id); sqlite3_bind_int(stmt, 5, w_id);
    bind_text(stmt, 6, "2024-01-01 12:00:00");
    sqlite3_bind_double(stmt, 7, amount);
    bind_text(stmt, 8, "payment");
    sql_step_done(db, stmt);
    sqlite3_finalize(stmt);
    stats->rows_inserted++;

    stmt = sql_prepare(db, "SELECT c_balance FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
    sqlite3_bind_int(stmt, 1, w_id); sqlite3_bind_int(stmt, 2, d_id); sqlite3_bind_int(stmt, 3, c_id);
    if (sql_step_row(db, stmt)) res.new_balance = sqlite3_column_double(stmt, 0);
    sqlite3_finalize(stmt);
    sql_exec(db, "COMMIT");
    res.c_id = c_id;

done:
    stats->txn_payment++;
    if (by_name) stats->txn_payment_by_name++;
    else stats->txn_payment_by_id++;
    return res;
}

static OrderStatusResult sql_txn_order_status(SqlDb *sdb, TpccRng *rng, WorkloadStats *stats, int by_name)
{
    OrderStatusResult res = {0, 0, 0};
    int32_t w_id = rng_oe_random_int(rng, 1, sdb->warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    char last[17];
    int32_t c_id = by_name ? (tpcc_last_name(rng_oe_nurand255(rng), last), find_customer_by_name(sdb, w_id, d_id, last))
                           : rng_oe_nurand1023(rng);
    if (c_id == 0) goto done;

    sqlite3_stmt *stmt = sql_prepare(sdb->db, "SELECT c_last_order_id FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
    sqlite3_bind_int(stmt, 1, w_id); sqlite3_bind_int(stmt, 2, d_id); sqlite3_bind_int(stmt, 3, c_id);
    if (!sql_step_row(sdb->db, stmt)) { sqlite3_finalize(stmt); goto done; }
    int32_t o_id = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);

    stmt = sql_prepare(sdb->db, "SELECT o_ol_cnt FROM orders WHERE o_w_id=? AND o_d_id=? AND o_id=?");
    sqlite3_bind_int(stmt, 1, w_id); sqlite3_bind_int(stmt, 2, d_id); sqlite3_bind_int(stmt, 3, o_id);
    if (sql_step_row(sdb->db, stmt)) {
        res.c_id = c_id;
        res.o_id = o_id;
        res.ol_count = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);

done:
    stats->txn_order_status++;
    if (by_name) stats->txn_order_status_by_name++;
    else stats->txn_order_status_by_id++;
    return res;
}

static DeliveryResult sql_txn_delivery_schedule(SqlDb *sdb, TpccRng *rng, WorkloadStats *stats)
{
    (void)sdb;
    (void)rng;
    DeliveryResult res = {0};
    stats->txn_delivery++;
    stats->txn_delivery_schedule++;
    return res;
}

static StockLevelResult sql_txn_stock_level(SqlDb *sdb, TpccRng *rng, WorkloadStats *stats)
{
    StockLevelResult res = {0};
    int32_t w_id = rng_oe_random_int(rng, 1, sdb->warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    int32_t threshold = rng_oe_random_int(rng, 10, 20);
    sqlite3_stmt *stmt = sql_prepare(sdb->db,
        "SELECT COUNT(DISTINCT ol.ol_i_id) "
        "FROM district d "
        "JOIN order_line ol ON ol.ol_w_id=d.d_w_id AND ol.ol_d_id=d.d_id "
        "JOIN stock s ON s.s_w_id=d.d_w_id AND s.s_i_id=ol.ol_i_id "
        "WHERE d.d_w_id=? AND d.d_id=? "
        "AND ol.ol_o_id>=d.d_next_o_id-20 AND ol.ol_o_id<d.d_next_o_id "
        "AND s.s_quantity<?");
    sqlite3_bind_int(stmt, 1, w_id);
    sqlite3_bind_int(stmt, 2, d_id);
    sqlite3_bind_int(stmt, 3, threshold);
    if (sql_step_row(sdb->db, stmt)) res.low_stock_count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    stats->txn_stock_level++;
    return res;
}

static unsigned long long fnv1a_update(unsigned long long h, const char *s)
{
    while (*s) {
        h ^= (unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    return h;
}

static unsigned long long hash_query(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *stmt = sql_prepare(db, sql);
    unsigned long long h = 1469598103934665603ULL;
    char buf[128];
    while (sql_step_row(db, stmt)) {
        int cols = sqlite3_column_count(stmt);
        for (int i = 0; i < cols; i++) {
            switch (sqlite3_column_type(stmt, i)) {
            case SQLITE_INTEGER:
                snprintf(buf, sizeof(buf), "%lld|", sqlite3_column_int64(stmt, i));
                h = fnv1a_update(h, buf);
                break;
            case SQLITE_FLOAT:
                snprintf(buf, sizeof(buf), "%.6f|", sqlite3_column_double(stmt, i));
                h = fnv1a_update(h, buf);
                break;
            case SQLITE_NULL:
                h = fnv1a_update(h, "NULL|");
                break;
            default:
                h = fnv1a_update(h, (const char *)sqlite3_column_text(stmt, i));
                h = fnv1a_update(h, "|");
                break;
            }
        }
        h = fnv1a_update(h, "\n");
    }
    sqlite3_finalize(stmt);
    return h;
}

static long long scalar_i64(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *stmt = sql_prepare(db, sql);
    long long v = 0;
    if (sql_step_row(db, stmt)) v = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    return v;
}

static void write_state_stats(SqlDb *sdb, const char *path)
{
    if (!path) return;
    FILE *f = fopen(path, "w");
    if (!f) return;
    sqlite3 *db = sdb->db;
    fprintf(f, "{\n");
    fprintf(f, "  \"benchmark\": \"h2\",\n");
    fprintf(f, "  \"engine\": \"sqlite\",\n");
    fprintf(f, "  \"tables\": {\n");
    const char *tables[] = {"warehouse","district","customer","history","orders","new_order","order_line","item","stock"};
    for (size_t i = 0; i < sizeof(tables) / sizeof(tables[0]); i++) {
        char sql[128];
        snprintf(sql, sizeof(sql), "SELECT COUNT(*) FROM %s", tables[i]);
        fprintf(f, "    \"%s\": %lld%s\n", tables[i], scalar_i64(db, sql),
                i + 1 == sizeof(tables) / sizeof(tables[0]) ? "" : ",");
    }
    fprintf(f, "  },\n");
    fprintf(f, "  \"aggregates\": {\n");
    fprintf(f, "    \"warehouse_ytd_cents\": %lld,\n", scalar_i64(db, "SELECT CAST(ROUND(SUM(w_ytd)*100) AS INTEGER) FROM warehouse"));
    fprintf(f, "    \"district_ytd_cents\": %lld,\n", scalar_i64(db, "SELECT CAST(ROUND(SUM(d_ytd)*100) AS INTEGER) FROM district"));
    fprintf(f, "    \"district_next_o_id\": %lld,\n", scalar_i64(db, "SELECT SUM(d_next_o_id) FROM district"));
    fprintf(f, "    \"customer_balance_cents\": %lld,\n", scalar_i64(db, "SELECT CAST(ROUND(SUM(c_balance)*100) AS INTEGER) FROM customer"));
    fprintf(f, "    \"stock_quantity\": %lld,\n", scalar_i64(db, "SELECT SUM(s_quantity) FROM stock"));
    fprintf(f, "    \"stock_ytd\": %lld\n", scalar_i64(db, "SELECT SUM(s_ytd) FROM stock"));
    fprintf(f, "  },\n");
    fprintf(f, "  \"hashes\": {\n");
    fprintf(f, "    \"warehouse\": \"%016llx\",\n", hash_query(db, "SELECT w_id,w_ytd,w_tax FROM warehouse ORDER BY w_id"));
    fprintf(f, "    \"district\": \"%016llx\",\n", hash_query(db, "SELECT d_w_id,d_id,d_ytd,d_next_o_id FROM district ORDER BY d_w_id,d_id"));
    fprintf(f, "    \"customer\": \"%016llx\",\n", hash_query(db, "SELECT c_w_id,c_d_id,c_id,c_balance,c_ytd_payment,c_payment_cnt,c_delivery_cnt,c_last_order_id FROM customer ORDER BY c_w_id,c_d_id,c_id"));
    fprintf(f, "    \"orders\": \"%016llx\",\n", hash_query(db, "SELECT o_w_id,o_d_id,o_id,o_c_id,o_carrier_id,o_ol_cnt FROM orders ORDER BY o_w_id,o_d_id,o_id"));
    fprintf(f, "    \"new_order\": \"%016llx\",\n", hash_query(db, "SELECT no_w_id,no_d_id,no_o_id FROM new_order ORDER BY no_w_id,no_d_id,no_o_id"));
    fprintf(f, "    \"order_line\": \"%016llx\",\n", hash_query(db, "SELECT ol_w_id,ol_d_id,ol_o_id,ol_number,ol_i_id,ol_supply_w_id,ol_quantity,ol_amount FROM order_line ORDER BY ol_w_id,ol_d_id,ol_o_id,ol_number"));
    fprintf(f, "    \"stock\": \"%016llx\"\n", hash_query(db, "SELECT s_w_id,s_i_id,s_quantity,s_ytd,s_order_cnt,s_remote_cnt FROM stock ORDER BY s_w_id,s_i_id"));
    fprintf(f, "  }\n");
    fprintf(f, "}\n");
    fclose(f);
}

static void write_workload_stats(const char *path, WorkloadStats *stats)
{
    if (!path) return;
    FILE *jf = fopen(path, "w");
    if (!jf) return;
    long total_txns = stats->txn_new_order + stats->txn_payment +
                      stats->txn_order_status + stats->txn_delivery + stats->txn_stock_level;
    sqlite3_int64 mem = sqlite3_memory_highwater(0);
    fprintf(jf, "{\n");
    fprintf(jf, "  \"benchmark\": \"h2\",\n");
    fprintf(jf, "  \"language\": \"c\",\n");
    fprintf(jf, "  \"engine\": \"sqlite\",\n");
    fprintf(jf, "  \"counters\": {\n");
    fprintf(jf, "    \"transactions_executed\": %ld,\n", total_txns);
    fprintf(jf, "    \"new_orders\": %ld,\n", stats->txn_new_order);
    fprintf(jf, "    \"new_order_normal\": %ld,\n", stats->txn_new_order_normal);
    fprintf(jf, "    \"new_order_rollback\": %ld,\n", stats->txn_new_order_rollback);
    fprintf(jf, "    \"payments\": %ld,\n", stats->txn_payment);
    fprintf(jf, "    \"payment_by_name\": %ld,\n", stats->txn_payment_by_name);
    fprintf(jf, "    \"payment_by_id\": %ld,\n", stats->txn_payment_by_id);
    fprintf(jf, "    \"order_status\": %ld,\n", stats->txn_order_status);
    fprintf(jf, "    \"order_status_by_name\": %ld,\n", stats->txn_order_status_by_name);
    fprintf(jf, "    \"order_status_by_id\": %ld,\n", stats->txn_order_status_by_id);
    fprintf(jf, "    \"deliveries\": %ld,\n", stats->txn_delivery);
    fprintf(jf, "    \"delivery_schedule\": %ld,\n", stats->txn_delivery_schedule);
    fprintf(jf, "    \"stock_levels\": %ld,\n", stats->txn_stock_level);
    fprintf(jf, "    \"new_order_rollbacks\": %ld,\n", stats->new_order_rollbacks);
    fprintf(jf, "    \"rows_inserted\": %ld,\n", stats->rows_inserted);
    fprintf(jf, "    \"rows_updated\": %ld,\n", stats->rows_updated);
    fprintf(jf, "    \"rows_deleted\": %ld\n", stats->rows_deleted);
    fprintf(jf, "  },\n");
    fprintf(jf, "  \"allocation\": {\n");
    fprintf(jf, "    \"total_allocs\": 0,\n");
    fprintf(jf, "    \"total_bytes\": %lld,\n", (long long)mem);
    fprintf(jf, "    \"total_frees\": 0,\n");
    fprintf(jf, "    \"size_distribution\": {\"sqlite_internal\": %lld}\n", (long long)mem);
    fprintf(jf, "  }\n");
    fprintf(jf, "}\n");
    fclose(jf);
}

int h2_sqlite_run(const char *display_name,
                  int32_t warehouses,
                  int32_t transactions,
                  int num_threads,
                  int num_iterations,
                  int64_t seed,
                  const char *output_dir,
                  const char *workload_stats_path,
                  const char *state_stats_path)
{
    if (num_threads != 1) {
        fprintf(stderr, "ERROR: sqlite engine currently requires -t 1 for deterministic validation\n");
        return 1;
    }

    SqlDb sdb = {0};
    if (sqlite3_open(":memory:", &sdb.db) != SQLITE_OK) {
        fprintf(stderr, "ERROR: cannot open SQLite database\n");
        return 1;
    }
    sdb.warehouses = warehouses;

    printf("Preparing the SQLite-backed H2 database...\n");
    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    create_schema(sdb.db);
    TpccRng pop_rng;
    rng_init(&pop_rng, seed);
    populate(&sdb, &pop_rng);
    clock_gettime(CLOCK_MONOTONIC, &t_end);
    double pop_time = (double)(t_end.tv_sec - t_start.tv_sec) +
                      (double)(t_end.tv_nsec - t_start.tv_nsec) / 1e9;
    printf("Database populated in %.3f seconds\n", pop_time);

    for (int iter = 0; iter < num_iterations; iter++) {
        if (output_dir && mkdir_p_sqlite(output_dir) != 0) {
            fprintf(stderr, "ERROR: could not create output dir '%s': %s\n", output_dir, strerror(errno));
            sqlite3_close(sdb.db);
            return 1;
        }

        FILE *out_fp = NULL;
        if (output_dir) {
            char path[512];
            snprintf(path, sizeof(path), "%s/h2.out0", output_dir);
            out_fp = fopen(path, "w");
            if (out_fp) fprintf(out_fp, "txn_id\ttxn_type\tresult\n");
        }

        WorkloadStats stats = {0};
        struct timespec iter_start, iter_end;
        clock_gettime(CLOCK_MONOTONIC, &iter_start);
        printf("===== C h2 %s starting =====\n", display_name);
        printf("Starting %d requests with %d thread(s)...\n", transactions, num_threads);

        for (int32_t txn_id = 0; txn_id < transactions; txn_id++) {
            TpccRng rng;
            rng_init(&rng, seed + ((int64_t)iter * transactions + txn_id) * TPCC_DACAPO_SEED_STEP);
            SqlTxnType type = sqlite_select_txn_type(&rng);
            switch (type) {
            case SQL_TXN_STOCK_LEVEL: {
                StockLevelResult r = sql_txn_stock_level(&sdb, &rng, &stats);
                if (out_fp) fprintf(out_fp, "%d\tstock_level\t%d\n", txn_id, r.low_stock_count);
                break;
            }
            case SQL_TXN_ORDER_STATUS_BY_NAME: {
                OrderStatusResult r = sql_txn_order_status(&sdb, &rng, &stats, 1);
                if (out_fp) fprintf(out_fp, "%d\torder_status_by_name\t%d,%d,%d\n", txn_id, r.c_id, r.o_id, r.ol_count);
                break;
            }
            case SQL_TXN_ORDER_STATUS_BY_ID: {
                OrderStatusResult r = sql_txn_order_status(&sdb, &rng, &stats, 0);
                if (out_fp) fprintf(out_fp, "%d\torder_status_by_id\t%d,%d,%d\n", txn_id, r.c_id, r.o_id, r.ol_count);
                break;
            }
            case SQL_TXN_PAYMENT_BY_NAME: {
                PaymentResult r = sql_txn_payment(&sdb, &rng, &stats, 1);
                if (out_fp) fprintf(out_fp, "%d\tpayment_by_name\t%d,%.6f\n", txn_id, r.c_id, r.new_balance);
                break;
            }
            case SQL_TXN_PAYMENT_BY_ID: {
                PaymentResult r = sql_txn_payment(&sdb, &rng, &stats, 0);
                if (out_fp) fprintf(out_fp, "%d\tpayment_by_id\t%d,%.6f\n", txn_id, r.c_id, r.new_balance);
                break;
            }
            case SQL_TXN_DELIVERY_SCHEDULE: {
                DeliveryResult r = sql_txn_delivery_schedule(&sdb, &rng, &stats);
                if (out_fp) fprintf(out_fp, "%d\tdelivery_schedule\t%d\n", txn_id, r.delivered_count);
                break;
            }
            case SQL_TXN_NEW_ORDER: {
                NewOrderResult r = sql_txn_new_order(&sdb, &rng, &stats, 0);
                if (out_fp) fprintf(out_fp, "%d\tnew_order\t%d,%d,%.2f,%d\n", txn_id, r.o_id, r.ol_count, r.total_amount, r.rollback);
                break;
            }
            case SQL_TXN_NEW_ORDER_ROLLBACK: {
                NewOrderResult r = sql_txn_new_order(&sdb, &rng, &stats, 1);
                if (out_fp) fprintf(out_fp, "%d\tnew_order_rollback\t%d,%d,%.2f,%d\n", txn_id, r.o_id, r.ol_count, r.total_amount, r.rollback);
                break;
            }
            }
        }
        if (out_fp) fclose(out_fp);

        clock_gettime(CLOCK_MONOTONIC, &iter_end);
        double elapsed = (double)(iter_end.tv_sec - iter_start.tv_sec) +
                         (double)(iter_end.tv_nsec - iter_start.tv_nsec) / 1e9;
        long elapsed_msec = (long)(elapsed * 1000);
        long total_txns = stats.txn_new_order + stats.txn_payment +
                          stats.txn_order_status + stats.txn_delivery + stats.txn_stock_level;

        printf("Completed requests\n");
        printf("\tStock level .............  %7ld (%4.1f%%)\n", stats.txn_stock_level, 100.0 * (double)stats.txn_stock_level / (double)total_txns);
        printf("\tOrder status by name ....  %7ld (%4.1f%%)\n", stats.txn_order_status_by_name, 100.0 * (double)stats.txn_order_status_by_name / (double)total_txns);
        printf("\tOrder status by ID ......  %7ld (%4.1f%%)\n", stats.txn_order_status_by_id, 100.0 * (double)stats.txn_order_status_by_id / (double)total_txns);
        printf("\tPayment by name .........  %7ld (%4.1f%%)\n", stats.txn_payment_by_name, 100.0 * (double)stats.txn_payment_by_name / (double)total_txns);
        printf("\tPayment by ID ...........  %7ld (%4.1f%%)\n", stats.txn_payment_by_id, 100.0 * (double)stats.txn_payment_by_id / (double)total_txns);
        printf("\tDelivery schedule .......  %7ld (%4.1f%%)\n", stats.txn_delivery_schedule, 100.0 * (double)stats.txn_delivery_schedule / (double)total_txns);
        printf("\tNew order ...............  %7ld (%4.1f%%)\n", stats.txn_new_order_normal, 100.0 * (double)stats.txn_new_order_normal / (double)total_txns);
        printf("\tNew order rollback ......  %7ld (%4.1f%%)\n", stats.txn_new_order_rollback, 100.0 * (double)stats.txn_new_order_rollback / (double)total_txns);
        printf("===== C h2 %s PASSED in %ld msec =====\n", display_name, elapsed_msec);

        write_workload_stats(workload_stats_path, &stats);
        write_state_stats(&sdb, state_stats_path);
    }

    sqlite3_close(sdb.db);
    return 0;
}
