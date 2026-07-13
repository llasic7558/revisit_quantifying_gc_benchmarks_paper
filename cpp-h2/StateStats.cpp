#include "StateStats.hpp"
#include <cstdio>
#include <cstddef>

namespace cpp_h2 {

static unsigned long long fnv1a_update(unsigned long long h, const char* s) {
    while (*s) {
        h ^= static_cast<unsigned char>(*s++);
        h *= 1099511628211ULL;
    }
    return h;
}

static unsigned long long hash_query(Db& db, const char* sql) {
    Stmt st = db.prepare(sql);
    unsigned long long h = 1469598103934665603ULL;
    char buf[128];
    while (st.step_row()) {
        int cols = st.col_count();
        for (int i = 0; i < cols; i++) {
            switch (st.col_type(i)) {
            case SQLITE_INTEGER:
                std::snprintf(buf, sizeof(buf), "%lld|", static_cast<long long>(st.col_i64(i)));
                h = fnv1a_update(h, buf);
                break;
            case SQLITE_FLOAT:
                std::snprintf(buf, sizeof(buf), "%.6f|", st.col_double(i));
                h = fnv1a_update(h, buf);
                break;
            case SQLITE_NULL:
                h = fnv1a_update(h, "NULL|");
                break;
            default:
                h = fnv1a_update(h, st.col_text(i));
                h = fnv1a_update(h, "|");
                break;
            }
        }
        h = fnv1a_update(h, "\n");
    }
    return h;
}

void write_state_stats(Db& db, const std::string& path) {
    if (path.empty()) return;
    std::FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "{\n");
    std::fprintf(f, "  \"benchmark\": \"h2\",\n");
    std::fprintf(f, "  \"engine\": \"sqlite\",\n");
    std::fprintf(f, "  \"tables\": {\n");
    const char* tables[] = {"warehouse","district","customer","history","orders","new_order","order_line","item","stock"};
    for (std::size_t i = 0; i < sizeof(tables) / sizeof(tables[0]); i++) {
        char sql[128];
        std::snprintf(sql, sizeof(sql), "SELECT COUNT(*) FROM %s", tables[i]);
        std::fprintf(f, "    \"%s\": %lld%s\n", tables[i], db.scalar_i64(sql),
                     i + 1 == sizeof(tables) / sizeof(tables[0]) ? "" : ",");
    }
    std::fprintf(f, "  },\n");
    std::fprintf(f, "  \"aggregates\": {\n");
    std::fprintf(f, "    \"warehouse_ytd_cents\": %lld,\n", db.scalar_i64("SELECT CAST(ROUND(SUM(w_ytd)*100) AS INTEGER) FROM warehouse"));
    std::fprintf(f, "    \"district_ytd_cents\": %lld,\n", db.scalar_i64("SELECT CAST(ROUND(SUM(d_ytd)*100) AS INTEGER) FROM district"));
    std::fprintf(f, "    \"district_next_o_id\": %lld,\n", db.scalar_i64("SELECT SUM(d_next_o_id) FROM district"));
    std::fprintf(f, "    \"customer_balance_cents\": %lld,\n", db.scalar_i64("SELECT CAST(ROUND(SUM(c_balance)*100) AS INTEGER) FROM customer"));
    std::fprintf(f, "    \"stock_quantity\": %lld,\n", db.scalar_i64("SELECT SUM(s_quantity) FROM stock"));
    std::fprintf(f, "    \"stock_ytd\": %lld\n", db.scalar_i64("SELECT SUM(s_ytd) FROM stock"));
    std::fprintf(f, "  },\n");
    std::fprintf(f, "  \"hashes\": {\n");
    std::fprintf(f, "    \"warehouse\": \"%016llx\",\n", hash_query(db, "SELECT w_id,w_ytd,w_tax FROM warehouse ORDER BY w_id"));
    std::fprintf(f, "    \"district\": \"%016llx\",\n", hash_query(db, "SELECT d_w_id,d_id,d_ytd,d_next_o_id FROM district ORDER BY d_w_id,d_id"));
    std::fprintf(f, "    \"customer\": \"%016llx\",\n", hash_query(db, "SELECT c_w_id,c_d_id,c_id,c_balance,c_ytd_payment,c_payment_cnt,c_delivery_cnt,c_last_order_id FROM customer ORDER BY c_w_id,c_d_id,c_id"));
    std::fprintf(f, "    \"orders\": \"%016llx\",\n", hash_query(db, "SELECT o_w_id,o_d_id,o_id,o_c_id,o_carrier_id,o_ol_cnt FROM orders ORDER BY o_w_id,o_d_id,o_id"));
    std::fprintf(f, "    \"new_order\": \"%016llx\",\n", hash_query(db, "SELECT no_w_id,no_d_id,no_o_id FROM new_order ORDER BY no_w_id,no_d_id,no_o_id"));
    std::fprintf(f, "    \"order_line\": \"%016llx\",\n", hash_query(db, "SELECT ol_w_id,ol_d_id,ol_o_id,ol_number,ol_i_id,ol_supply_w_id,ol_quantity,ol_amount FROM order_line ORDER BY ol_w_id,ol_d_id,ol_o_id,ol_number"));
    std::fprintf(f, "    \"stock\": \"%016llx\"\n", hash_query(db, "SELECT s_w_id,s_i_id,s_quantity,s_ytd,s_order_cnt,s_remote_cnt FROM stock ORDER BY s_w_id,s_i_id"));
    std::fprintf(f, "  }\n");
    std::fprintf(f, "}\n");
    std::fclose(f);
}

}  // namespace cpp_h2
