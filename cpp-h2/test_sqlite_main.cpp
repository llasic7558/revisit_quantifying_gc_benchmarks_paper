#include "Sqlite.hpp"
#include <cstdio>
#include <string>

using namespace cpp_h2;
static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}

int main() {
    Db db(":memory:");
    db.exec("CREATE TABLE t(id INTEGER PRIMARY KEY, name TEXT, amt REAL)");
    {
        Stmt ins = db.prepare("INSERT INTO t VALUES(?,?,?)");
        for (int i = 1; i <= 3; i++) {
            char nm[8]; std::snprintf(nm, sizeof(nm), "n%d", i);
            ins.bind_int(1, i); ins.bind_text(2, nm); ins.bind_double(3, i * 1.5);
            ins.step_done();
        }
    }
    check(db.scalar_i64("SELECT COUNT(*) FROM t") == 3, "row count");

    Stmt q = db.prepare("SELECT id, name, amt FROM t ORDER BY id");
    int seen = 0; double sum = 0;
    while (q.step_row()) {
        seen++; sum += q.col_double(2);
        check(std::string(q.col_text(1)).size() == 2, "text col");
    }
    check(seen == 3, "iterate rows");
    check(sum == 1.5 + 3.0 + 4.5, "double col sum");

    // error path: bad SQL throws
    bool threw = false;
    try { db.exec("NOT SQL"); } catch (const std::exception&) { threw = true; }
    check(threw, "exec throws on bad sql");

    std::printf(failures ? "SQLITE TEST FAILED (%d)\n" : "SQLITE TEST PASSED\n", failures);
    return failures ? 1 : 0;
}
