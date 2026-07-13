// Schema.cpp — verbatim translation of c-h2/h2_sqlite.c:107-312
// (create_schema, populate) into the cpp_h2 Db/Stmt wrappers.
//
// Fidelity requirement: same DDL string, same insert order, same prepared
// statements/bind indices, and the EXACT SAME SEQUENCE of rng_* calls as the
// reference. Do not reorder/add/remove any rng_* call.
#include "Schema.hpp"
#include <cstring>

namespace cpp_h2 {

// h2.h:259-261 — generic NURand helper used by h2_sqlite.c:197 for c_last
// generation of customers past the first 1000. This is distinct from
// rng_oe_nurand255 (which uses rng_oe_random_int, no +42 offset); the
// reference source calls rng_nurand(rng, 255, 0, 999) here specifically,
// so it is reproduced verbatim as a local helper (Tpcc.hpp does not expose
// the generic form, only the three rng_oe_nurandNNN specializations used by
// the transaction bodies).
static int32_t rng_nurand(Rng& rng, int32_t A, int32_t x, int32_t y) {
    return (((rng_uniform(rng, 0, A) | rng_uniform(rng, x, y)) + 42) % (y - x + 1)) + x;
}

// h2_sqlite.c:101-105
static void random_phone(Rng& rng, char* buf) {
    for (int i = 0; i < 16; i++) buf[i] = static_cast<char>('0' + rng_next_int(rng, 10));
    buf[16] = '\0';
}

void create_schema(Db& db) {
    db.exec(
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
        "CREATE TABLE stock (s_i_id INTEGER NOT NULL, s_w_id INTEGER NOT NULL, s_quantity INTEGER NOT NULL, s_dist_01 TEXT NOT NULL, s_dist_02 TEXT NOT NULL, s_dist_03 TEXT NOT NULL, s_dist_04 TEXT NOT NULL, s_dist_05 TEXT NOT NULL, s_dist_06 TEXT NOT NULL, s_dist_07 TEXT NOT NULL, s_dist_08 TEXT NOT NULL, s_dist_09 TEXT NOT NULL, s_dist_10 TEXT NOT NULL, s_ytd INTEGER NOT NULL, s_order_cnt INTEGER NOT NULL, s_remote_cnt INTEGER NOT NULL, s_data TEXT NOT NULL, PRIMARY KEY(s_w_id,s_i_id));");
}

void populate(Db& db, int32_t warehouses, Rng& rng) {
    char buf[512];
    char fields[10][25];
    db.exec("BEGIN");

    Stmt item = db.prepare("INSERT INTO item VALUES(?,?,?,?,?)");
    for (int32_t i = 1; i <= TPCC_NUM_ITEMS; i++) {
        char name[25], data[51];
        rng_random_string(rng, name, 14, 24);
        rng_random_string(rng, data, 26, 50);
        if (rng_uniform(rng, 1, 10) == 1) {
            int dlen = static_cast<int>(std::strlen(data));
            int pos = rng_next_int(rng, dlen - 8 > 1 ? dlen - 8 : 1);
            std::memcpy(data + pos, "ORIGINAL", 8);
        }
        item.bind_int(1, i);
        item.bind_int(2, rng_uniform(rng, 1, 10000));
        item.bind_text(3, name);
        item.bind_double(4, static_cast<double>(rng_uniform(rng, 100, 10000)) / 100.0);
        item.bind_text(5, data);
        item.step_done();
    }

    Stmt wh = db.prepare("INSERT INTO warehouse VALUES(?,?,?,?,?,?,?,?,?)");
    Stmt dist = db.prepare("INSERT INTO district VALUES(?,?,?,?,?,?,?,?,?,?,?)");
    Stmt cust = db.prepare("INSERT INTO customer VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    Stmt stock = db.prepare("INSERT INTO stock VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    Stmt ord = db.prepare("INSERT INTO orders VALUES(?,?,?,?,?,?,?,?)");
    Stmt neword = db.prepare("INSERT INTO new_order VALUES(?,?,?)");
    Stmt line = db.prepare("INSERT INTO order_line VALUES(?,?,?,?,?,?,?,?,?,?)");
    Stmt hist = db.prepare("INSERT INTO history(h_c_id,h_c_d_id,h_c_w_id,h_d_id,h_w_id,h_date,h_amount,h_data) VALUES(?,?,?,?,?,?,?,?)");
    Stmt last_order = db.prepare("UPDATE customer SET c_last_order_id=? WHERE c_w_id=? AND c_d_id=? AND c_id=?");

    for (int32_t w = 1; w <= warehouses; w++) {
        wh.bind_int(1, w);
        rng_random_string(rng, buf, 6, 10); wh.bind_text(2, buf);
        rng_random_string(rng, buf, 10, 20); wh.bind_text(3, buf);
        rng_random_string(rng, buf, 10, 20); wh.bind_text(4, buf);
        rng_random_string(rng, buf, 10, 20); wh.bind_text(5, buf);
        rng_random_string(rng, buf, 2, 2); wh.bind_text(6, buf);
        rng_random_zip(rng, buf); wh.bind_text(7, buf);
        wh.bind_double(8, static_cast<double>(rng_uniform(rng, 0, 2000)) / 10000.0);
        wh.bind_double(9, 300000.0);
        wh.step_done();

        for (int32_t d = 1; d <= TPCC_DIST_PER_WAREHOUSE; d++) {
            dist.bind_int(1, d);
            dist.bind_int(2, w);
            rng_random_string(rng, buf, 6, 10); dist.bind_text(3, buf);
            rng_random_string(rng, buf, 10, 20); dist.bind_text(4, buf);
            rng_random_string(rng, buf, 10, 20); dist.bind_text(5, buf);
            rng_random_string(rng, buf, 10, 20); dist.bind_text(6, buf);
            rng_random_string(rng, buf, 2, 2); dist.bind_text(7, buf);
            rng_random_zip(rng, buf); dist.bind_text(8, buf);
            dist.bind_double(9, static_cast<double>(rng_uniform(rng, 0, 2000)) / 10000.0);
            dist.bind_double(10, 30000.0);
            dist.bind_int(11, TPCC_ORD_PER_DISTRICT + 1);
            dist.step_done();

            for (int32_t c = 1; c <= TPCC_CUST_PER_DISTRICT; c++) {
                cust.bind_int(1, c);
                cust.bind_int(2, d);
                cust.bind_int(3, w);
                rng_random_string(rng, buf, 8, 16); cust.bind_text(4, buf);
                cust.bind_text(5, "OE");
                if (c <= 1000) tpcc_last_name(c - 1, buf);
                else tpcc_last_name(rng_nurand(rng, 255, 0, 999), buf);
                cust.bind_text(6, buf);
                rng_random_string(rng, buf, 10, 20); cust.bind_text(7, buf);
                rng_random_string(rng, buf, 10, 20); cust.bind_text(8, buf);
                rng_random_string(rng, buf, 10, 20); cust.bind_text(9, buf);
                rng_random_string(rng, buf, 2, 2); cust.bind_text(10, buf);
                rng_random_zip(rng, buf); cust.bind_text(11, buf);
                random_phone(rng, buf); cust.bind_text(12, buf);
                cust.bind_text(13, "2024-01-01 00:00:00");
                cust.bind_text(14, rng_uniform(rng, 1, 10) == 1 ? "BC" : "GC");
                cust.bind_double(15, 50000.0);
                cust.bind_double(16, static_cast<double>(rng_uniform(rng, 0, 5000)) / 10000.0);
                cust.bind_double(17, -10.0);
                cust.bind_double(18, 10.0);
                cust.bind_int(19, 1);
                cust.bind_int(20, 0);
                cust.bind_int(21, 0);
                rng_random_string(rng, buf, 300, 500); cust.bind_text(22, buf);
                cust.step_done();
            }
        }

        for (int32_t i = 1; i <= TPCC_NUM_ITEMS; i++) {
            stock.bind_int(1, i);
            stock.bind_int(2, w);
            stock.bind_int(3, rng_uniform(rng, 10, 100));
            for (int k = 0; k < 10; k++) {
                rng_random_string(rng, fields[k], 24, 24);
                stock.bind_text(4 + k, fields[k]);
            }
            stock.bind_int(14, 0);
            stock.bind_int(15, 0);
            stock.bind_int(16, 0);
            rng_random_string(rng, buf, 26, 50);
            if (rng_uniform(rng, 1, 10) == 1) {
                int dlen = static_cast<int>(std::strlen(buf));
                int pos = rng_next_int(rng, dlen - 8 > 1 ? dlen - 8 : 1);
                std::memcpy(buf + pos, "ORIGINAL", 8);
            }
            stock.bind_text(17, buf);
            stock.step_done();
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
                ord.bind_int(1, o);
                ord.bind_int(2, d);
                ord.bind_int(3, w);
                ord.bind_int(4, c_id);
                ord.bind_text(5, "2024-01-01 00:00:00");
                ord.bind_int(6, (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1) ? rng_uniform(rng, 1, 10) : 0);
                ord.bind_int(7, ol_cnt);
                ord.bind_int(8, 1);
                ord.step_done();

                last_order.bind_int(1, o);
                last_order.bind_int(2, w);
                last_order.bind_int(3, d);
                last_order.bind_int(4, c_id);
                last_order.step_done();

                if (o > TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT) {
                    neword.bind_int(1, o);
                    neword.bind_int(2, d);
                    neword.bind_int(3, w);
                    neword.step_done();
                }

                for (int32_t ol = 1; ol <= ol_cnt; ol++) {
                    line.bind_int(1, o);
                    line.bind_int(2, d);
                    line.bind_int(3, w);
                    line.bind_int(4, ol);
                    line.bind_int(5, rng_uniform(rng, 1, TPCC_NUM_ITEMS));
                    line.bind_int(6, w);
                    line.bind_text(7, (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1) ? "2024-01-01 00:00:00" : "");
                    line.bind_int(8, 5);
                    line.bind_double(9, (o < TPCC_ORD_PER_DISTRICT - TPCC_NEWORD_PER_DISTRICT + 1) ? 0.0 : static_cast<double>(rng_uniform(rng, 1, 999999)) / 100.0);
                    rng_random_string(rng, buf, 24, 24); line.bind_text(10, buf);
                    line.step_done();
                }
            }
            for (int32_t c = 1; c <= TPCC_CUST_PER_DISTRICT; c++) {
                hist.bind_int(1, c);
                hist.bind_int(2, d);
                hist.bind_int(3, w);
                hist.bind_int(4, d);
                hist.bind_int(5, w);
                hist.bind_text(6, "2024-01-01 00:00:00");
                hist.bind_double(7, 10.0);
                hist.bind_text(8, "init");
                hist.step_done();
            }
        }
    }

    db.exec("COMMIT");
}

}  // namespace cpp_h2
