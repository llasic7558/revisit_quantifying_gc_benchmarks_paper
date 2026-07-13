// Transactions.cpp — verbatim translation of c-h2/h2_sqlite.c:313-608
// (find_customer_by_name, sql_txn_new_order, sql_txn_payment,
// sql_txn_order_status, sql_txn_delivery_schedule, sql_txn_stock_level)
// into the cpp_h2 Db/Stmt wrappers.
//
// Fidelity requirement: same SQL strings, same BEGIN/COMMIT/ROLLBACK
// boundaries, and the EXACT SAME SEQUENCE of rng_* calls (with the exact
// rng_oe_* variant used at each call site) as the reference. Do not
// reorder/add/remove any rng_* call or stats->* increment.
//
// The reference uses `goto done`/`goto done_rollback` for early-exit control
// flow. C++ forbids a goto that jumps over the initialization of a non-POD
// (or initialized) local — every `Stmt` here is such a local — so early
// exits are translated to equivalent nested-if / lambda-with-early-return
// structures that preserve the exact same execution order and side effects.
#include "Transactions.hpp"

namespace cpp_h2 {

// h2_sqlite.c:313-327
int32_t find_customer_by_name(Db& db, int32_t w_id, int32_t d_id, const char* last) {
    Stmt stmt = db.prepare(
        "SELECT c_id FROM customer WHERE c_w_id=? AND c_d_id=? AND c_last=? ORDER BY c_id");
    stmt.bind_int(1, w_id);
    stmt.bind_int(2, d_id);
    stmt.bind_text(3, last);
    int32_t ids[128];
    int count = 0;
    while (stmt.step_row()) {
        if (count < static_cast<int>(sizeof(ids) / sizeof(ids[0])))
            ids[count++] = stmt.col_int(0);
    }
    return count ? ids[count / 2] : 0;
}

// h2_sqlite.c:329-483 (sql_txn_new_order)
NewOrderResult txn_new_order(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats, int force_rollback) {
    NewOrderResult res{0, 0, 0.0, 0};
    int32_t w_id = rng_oe_random_int(rng, 1, warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    int32_t c_id = rng_oe_nurand1023(rng);
    int32_t o_id = 0;
    int32_t ol_cnt = rng_oe_random_int(rng, 5, 15);
    double w_tax = 0.0, d_tax = 0.0, c_discount = 0.0, total = 0.0;
    int rollback = 0;

    db.exec("BEGIN");

    // Returns true on the commit path, false when the transaction must be
    // rolled back (mirrors the reference's `goto done_rollback` targets).
    bool ok = [&]() -> bool {
        Stmt stmt = db.prepare("SELECT d_tax,d_next_o_id FROM district WHERE d_w_id=? AND d_id=?");
        stmt.bind_int(1, w_id);
        stmt.bind_int(2, d_id);
        if (!stmt.step_row()) return false;
        d_tax = stmt.col_double(0);
        o_id = stmt.col_int(1);

        Stmt wstmt = db.prepare("SELECT w_tax FROM warehouse WHERE w_id=?");
        wstmt.bind_int(1, w_id);
        if (!wstmt.step_row()) return false;
        w_tax = wstmt.col_double(0);

        Stmt cstmt = db.prepare("SELECT c_discount FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        cstmt.bind_int(1, w_id);
        cstmt.bind_int(2, d_id);
        cstmt.bind_int(3, c_id);
        if (!cstmt.step_row()) return false;
        c_discount = cstmt.col_double(0);

        Stmt updd = db.prepare("UPDATE district SET d_next_o_id=d_next_o_id+1 WHERE d_w_id=? AND d_id=?");
        updd.bind_int(1, w_id);
        updd.bind_int(2, d_id);
        updd.step_done();
        stats.rows_updated++;

        res.o_id = o_id;
        res.ol_count = ol_cnt;

        Stmt item = db.prepare("SELECT i_price FROM item WHERE i_id=?");
        Stmt stock = db.prepare(
            "SELECT s_quantity,s_dist_01,s_dist_02,s_dist_03,s_dist_04,s_dist_05,s_dist_06,s_dist_07,s_dist_08,s_dist_09,s_dist_10 "
            "FROM stock WHERE s_w_id=? AND s_i_id=?");
        Stmt upd_stock = db.prepare(
            "UPDATE stock SET s_quantity=?, s_ytd=s_ytd+?, s_order_cnt=s_order_cnt+1, s_remote_cnt=s_remote_cnt+? "
            "WHERE s_w_id=? AND s_i_id=?");
        Stmt ins_line = db.prepare("INSERT INTO order_line VALUES(?,?,?,?,?,?,?,?,?,?)");
        for (int32_t ol = 1; ol <= ol_cnt; ol++) {
            int32_t i_id = rng_oe_nurand8191(rng);
            if (ol == ol_cnt && force_rollback) {
                i_id = 2334432;
                rollback = 1;
            }
            int32_t supply_w_id = w_id;
            if (warehouses > 1 && rng_oe_random_int(rng, 1, 100) == 1) {
                do {
                    supply_w_id = rng_oe_random_int(rng, 1, warehouses);
                } while (supply_w_id == w_id);
            }
            int32_t qty = rng_oe_random_int(rng, 1, 10);

            item.bind_int(1, i_id);
            if (!item.step_row()) {
                rollback = 1;
                break;
            }
            double price = item.col_double(0);
            item.reset();

            stock.bind_int(1, supply_w_id);
            stock.bind_int(2, i_id);
            if (!stock.step_row()) {
                stock.reset();
                continue;
            }
            int32_t s_qty = stock.col_int(0);
            const char* dist_info = stock.col_text(d_id);
            int32_t new_qty = s_qty - qty;
            if (new_qty < 10) new_qty += 91;

            upd_stock.bind_int(1, new_qty);
            upd_stock.bind_int(2, qty);
            upd_stock.bind_int(3, supply_w_id != w_id ? 1 : 0);
            upd_stock.bind_int(4, supply_w_id);
            upd_stock.bind_int(5, i_id);
            upd_stock.step_done();
            stats.rows_updated++;

            double amount = price * static_cast<double>(qty);
            total += amount;
            ins_line.bind_int(1, o_id);
            ins_line.bind_int(2, d_id);
            ins_line.bind_int(3, w_id);
            ins_line.bind_int(4, ol);
            ins_line.bind_int(5, i_id);
            ins_line.bind_int(6, supply_w_id);
            ins_line.bind_text(7, "");
            ins_line.bind_int(8, qty);
            ins_line.bind_double(9, amount);
            ins_line.bind_text(10, dist_info ? dist_info : "");
            ins_line.step_done();
            stats.rows_inserted++;
            stock.reset();
        }

        if (rollback) return false;

        total *= (1.0 - c_discount) * (1.0 + w_tax + d_tax);
        Stmt ins_ord = db.prepare("INSERT INTO orders VALUES(?,?,?,?,?,?,?,?)");
        ins_ord.bind_int(1, o_id);
        ins_ord.bind_int(2, d_id);
        ins_ord.bind_int(3, w_id);
        ins_ord.bind_int(4, c_id);
        ins_ord.bind_text(5, "2024-01-01 12:00:00");
        ins_ord.bind_int(6, 0);
        ins_ord.bind_int(7, ol_cnt);
        ins_ord.bind_int(8, 1);
        ins_ord.step_done();
        stats.rows_inserted++;

        Stmt ins_no = db.prepare("INSERT INTO new_order VALUES(?,?,?)");
        ins_no.bind_int(1, o_id);
        ins_no.bind_int(2, d_id);
        ins_no.bind_int(3, w_id);
        ins_no.step_done();
        stats.rows_inserted++;

        Stmt upd_cust = db.prepare("UPDATE customer SET c_last_order_id=? WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        upd_cust.bind_int(1, o_id);
        upd_cust.bind_int(2, w_id);
        upd_cust.bind_int(3, d_id);
        upd_cust.bind_int(4, c_id);
        upd_cust.step_done();

        res.total_amount = total;
        return true;
    }();

    if (ok) {
        stats.txn_new_order++;
        stats.txn_new_order_normal++;
        db.exec("COMMIT");
        return res;
    }

    res.o_id = o_id;
    res.ol_count = ol_cnt;
    res.rollback = 1;
    res.total_amount = 0.0;
    stats.new_order_rollbacks++;
    stats.txn_new_order++;
    stats.txn_new_order_rollback++;
    db.exec("ROLLBACK");
    return res;
}

// h2_sqlite.c:485-542 (sql_txn_payment)
PaymentResult txn_payment(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats, int by_name) {
    PaymentResult res{0, 0.0};
    int32_t w_id = rng_oe_random_int(rng, 1, warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    double amount = static_cast<double>(rng_oe_random_int(rng, 1, 500000)) / 100.0;
    int32_t c_id;
    char last[17];

    if (by_name) {
        tpcc_last_name(rng_oe_nurand255(rng), last);
        c_id = find_customer_by_name(db, w_id, d_id, last);
    } else {
        c_id = rng_oe_nurand1023(rng);
    }

    if (c_id != 0) {
        db.exec("BEGIN");
        Stmt stmt = db.prepare("UPDATE warehouse SET w_ytd=w_ytd+? WHERE w_id=?");
        stmt.bind_double(1, amount);
        stmt.bind_int(2, w_id);
        stmt.step_done();

        Stmt dstmt = db.prepare("UPDATE district SET d_ytd=d_ytd+? WHERE d_w_id=? AND d_id=?");
        dstmt.bind_double(1, amount);
        dstmt.bind_int(2, w_id);
        dstmt.bind_int(3, d_id);
        dstmt.step_done();
        stats.rows_updated += 2;

        Stmt cstmt = db.prepare(
            "UPDATE customer SET c_balance=c_balance-?, c_ytd_payment=c_ytd_payment+?, c_payment_cnt=c_payment_cnt+1 "
            "WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        cstmt.bind_double(1, amount);
        cstmt.bind_double(2, amount);
        cstmt.bind_int(3, w_id);
        cstmt.bind_int(4, d_id);
        cstmt.bind_int(5, c_id);
        cstmt.step_done();
        stats.rows_updated++;

        Stmt hstmt = db.prepare(
            "INSERT INTO history(h_c_id,h_c_d_id,h_c_w_id,h_d_id,h_w_id,h_date,h_amount,h_data) VALUES(?,?,?,?,?,?,?,?)");
        hstmt.bind_int(1, c_id);
        hstmt.bind_int(2, d_id);
        hstmt.bind_int(3, w_id);
        hstmt.bind_int(4, d_id);
        hstmt.bind_int(5, w_id);
        hstmt.bind_text(6, "2024-01-01 12:00:00");
        hstmt.bind_double(7, amount);
        hstmt.bind_text(8, "payment");
        hstmt.step_done();
        stats.rows_inserted++;

        Stmt bstmt = db.prepare("SELECT c_balance FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        bstmt.bind_int(1, w_id);
        bstmt.bind_int(2, d_id);
        bstmt.bind_int(3, c_id);
        if (bstmt.step_row()) res.new_balance = bstmt.col_double(0);
        db.exec("COMMIT");
        res.c_id = c_id;
    }

    stats.txn_payment++;
    if (by_name) stats.txn_payment_by_name++;
    else stats.txn_payment_by_id++;
    return res;
}

// h2_sqlite.c:544-574 (sql_txn_order_status)
OrderStatusResult txn_order_status(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats, int by_name) {
    OrderStatusResult res{0, 0, 0};
    int32_t w_id = rng_oe_random_int(rng, 1, warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    char last[17];
    int32_t c_id;
    if (by_name) {
        tpcc_last_name(rng_oe_nurand255(rng), last);
        c_id = find_customer_by_name(db, w_id, d_id, last);
    } else {
        c_id = rng_oe_nurand1023(rng);
    }

    if (c_id != 0) {
        Stmt stmt = db.prepare("SELECT c_last_order_id FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        stmt.bind_int(1, w_id);
        stmt.bind_int(2, d_id);
        stmt.bind_int(3, c_id);
        if (stmt.step_row()) {
            int32_t o_id = stmt.col_int(0);

            Stmt ostmt = db.prepare("SELECT o_ol_cnt FROM orders WHERE o_w_id=? AND o_d_id=? AND o_id=?");
            ostmt.bind_int(1, w_id);
            ostmt.bind_int(2, d_id);
            ostmt.bind_int(3, o_id);
            if (ostmt.step_row()) {
                res.c_id = c_id;
                res.o_id = o_id;
                res.ol_count = ostmt.col_int(0);
            }
        }
    }

    stats.txn_order_status++;
    if (by_name) stats.txn_order_status_by_name++;
    else stats.txn_order_status_by_id++;
    return res;
}

// h2_sqlite.c:576-584 (sql_txn_delivery_schedule)
DeliveryResult txn_delivery_schedule(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats) {
    (void)db;
    (void)warehouses;
    (void)rng;
    DeliveryResult res{0};
    stats.txn_delivery++;
    stats.txn_delivery_schedule++;
    return res;
}

// h2_sqlite.c:586-607 (sql_txn_stock_level)
StockLevelResult txn_stock_level(Db& db, int32_t warehouses, Rng& rng, WorkloadStats& stats) {
    StockLevelResult res{0};
    int32_t w_id = rng_oe_random_int(rng, 1, warehouses);
    int32_t d_id = rng_oe_random_int(rng, 1, TPCC_DIST_PER_WAREHOUSE);
    int32_t threshold = rng_oe_random_int(rng, 10, 20);
    Stmt stmt = db.prepare(
        "SELECT COUNT(DISTINCT ol.ol_i_id) "
        "FROM district d "
        "JOIN order_line ol ON ol.ol_w_id=d.d_w_id AND ol.ol_d_id=d.d_id "
        "JOIN stock s ON s.s_w_id=d.d_w_id AND s.s_i_id=ol.ol_i_id "
        "WHERE d.d_w_id=? AND d.d_id=? "
        "AND ol.ol_o_id>=d.d_next_o_id-20 AND ol.ol_o_id<d.d_next_o_id "
        "AND s.s_quantity<?");
    stmt.bind_int(1, w_id);
    stmt.bind_int(2, d_id);
    stmt.bind_int(3, threshold);
    if (stmt.step_row()) res.low_stock_count = stmt.col_int(0);
    stats.txn_stock_level++;
    return res;
}

}  // namespace cpp_h2
