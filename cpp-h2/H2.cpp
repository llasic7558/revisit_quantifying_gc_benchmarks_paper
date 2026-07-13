// H2.cpp — translation of h2_sqlite_run (c-h2/h2_sqlite.c:739-867): create
// the schema, populate it, then dispatch cfg.transactions TPC-C transactions
// per iteration, writing per-txn result rows to h2.out0 and a final
// state-stats snapshot. Output row formats (h2.c:71-120, h2_sqlite.c:799-838)
// are matched exactly (%.6f for payment balances, %.2f for new_order
// amounts, %d elsewhere) so downstream equivalence checks against c-h2's
// output are byte-comparable.
#include "H2.hpp"
#include "Sqlite.hpp"
#include "Schema.hpp"
#include "Transactions.hpp"
#include "StateStats.hpp"
#include "Tpcc.hpp"
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

namespace cpp_h2 {

int run(const RunConfig& cfg) {
    Db db(":memory:");
    std::printf("Preparing the SQLite-backed H2 database...\n");
    create_schema(db);
    { Rng pop; rng_init(pop, cfg.seed); populate(db, cfg.warehouses, pop); }
    std::printf("scale: %d\n", cfg.warehouses);
    std::printf("transactions: %d\n", cfg.transactions);

    for (int iter = 0; iter < cfg.iterations; iter++) {
        if (!cfg.output_dir.empty()) fs::create_directories(cfg.output_dir);
        std::FILE* out = nullptr;
        if (!cfg.output_dir.empty()) {
            std::string p = cfg.output_dir + "/h2.out0";
            out = std::fopen(p.c_str(), "w");
            if (out) std::fprintf(out, "txn_id\ttxn_type\tresult\n");
        }
        WorkloadStats stats;
        for (int32_t txn_id = 0; txn_id < cfg.transactions; txn_id++) {
            Rng rng;
            rng_init(rng, cfg.seed + (static_cast<int64_t>(iter) * cfg.transactions + txn_id) * TPCC_DACAPO_SEED_STEP);
            switch (select_txn_type(rng)) {
            case TxnType::StockLevel: {
                auto r = txn_stock_level(db, cfg.warehouses, rng, stats);
                if (out) std::fprintf(out, "%d\tstock_level\t%d\n", txn_id, r.low_stock_count);
                break; }
            case TxnType::OrderStatusByName: {
                auto r = txn_order_status(db, cfg.warehouses, rng, stats, 1);
                if (out) std::fprintf(out, "%d\torder_status_by_name\t%d,%d,%d\n", txn_id, r.c_id, r.o_id, r.ol_count);
                break; }
            case TxnType::OrderStatusById: {
                auto r = txn_order_status(db, cfg.warehouses, rng, stats, 0);
                if (out) std::fprintf(out, "%d\torder_status_by_id\t%d,%d,%d\n", txn_id, r.c_id, r.o_id, r.ol_count);
                break; }
            case TxnType::PaymentByName: {
                auto r = txn_payment(db, cfg.warehouses, rng, stats, 1);
                if (out) std::fprintf(out, "%d\tpayment_by_name\t%d,%.6f\n", txn_id, r.c_id, r.new_balance);
                break; }
            case TxnType::PaymentById: {
                auto r = txn_payment(db, cfg.warehouses, rng, stats, 0);
                if (out) std::fprintf(out, "%d\tpayment_by_id\t%d,%.6f\n", txn_id, r.c_id, r.new_balance);
                break; }
            case TxnType::DeliverySchedule: {
                auto r = txn_delivery_schedule(db, cfg.warehouses, rng, stats);
                if (out) std::fprintf(out, "%d\tdelivery_schedule\t%d\n", txn_id, r.delivered_count);
                break; }
            case TxnType::NewOrder: {
                auto r = txn_new_order(db, cfg.warehouses, rng, stats, 0);
                if (out) std::fprintf(out, "%d\tnew_order\t%d,%d,%.2f,%d\n", txn_id, r.o_id, r.ol_count, r.total_amount, r.rollback);
                break; }
            case TxnType::NewOrderRollback: {
                auto r = txn_new_order(db, cfg.warehouses, rng, stats, 1);
                if (out) std::fprintf(out, "%d\tnew_order_rollback\t%d,%d,%.2f,%d\n", txn_id, r.o_id, r.ol_count, r.total_amount, r.rollback);
                break; }
            }
        }
        if (out) std::fclose(out);
        write_state_stats(db, cfg.state_stats_path);
    }
    return 0;
}

}  // namespace cpp_h2
