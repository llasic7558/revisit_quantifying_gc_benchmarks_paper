#include "Schema.hpp"
#include "Sqlite.hpp"
#include "Tpcc.hpp"
#include <cstdio>

using namespace cpp_h2;
static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}

int main() {
    Db db(":memory:");
    create_schema(db);
    Rng rng; rng_init(rng, TPCC_DACAPO_SEED);
    populate(db, 1, rng);
    check(db.scalar_i64("SELECT COUNT(*) FROM warehouse") == 1, "warehouse");
    check(db.scalar_i64("SELECT COUNT(*) FROM district") == 10, "district");
    check(db.scalar_i64("SELECT COUNT(*) FROM customer") == 30000, "customer");
    check(db.scalar_i64("SELECT COUNT(*) FROM item") == 100000, "item");
    check(db.scalar_i64("SELECT COUNT(*) FROM stock") == 100000, "stock");
    check(db.scalar_i64("SELECT COUNT(*) FROM orders") == 30000, "orders");
    check(db.scalar_i64("SELECT COUNT(*) FROM new_order") == 9000, "new_order");
    std::printf(failures ? "SCHEMA TEST FAILED (%d)\n" : "SCHEMA TEST PASSED\n", failures);
    return failures ? 1 : 0;
}
