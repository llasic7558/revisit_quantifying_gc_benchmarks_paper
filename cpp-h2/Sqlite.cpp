#include "Sqlite.hpp"
namespace cpp_h2 {

static void die(sqlite3* db, const std::string& what) {
    throw std::runtime_error("sqlite error during " + what + ": " + sqlite3_errmsg(db));
}

Db::Db(const std::string& path) {
    sqlite3* raw = nullptr;
    if (sqlite3_open(path.c_str(), &raw) != SQLITE_OK) {
        std::string msg = raw ? sqlite3_errmsg(raw) : "open failed";
        sqlite3_close(raw);
        throw std::runtime_error("cannot open sqlite db: " + msg);
    }
    db_.reset(raw);
}

void Db::exec(const char* sql) {
    char* err = nullptr;
    if (sqlite3_exec(db_.get(), sql, nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : sqlite3_errmsg(db_.get());
        sqlite3_free(err);
        throw std::runtime_error("sqlite exec failed: " + msg);
    }
}

Stmt Db::prepare(const char* sql) {
    sqlite3_stmt* s = nullptr;
    if (sqlite3_prepare_v2(db_.get(), sql, -1, &s, nullptr) != SQLITE_OK) die(db_.get(), sql);
    return Stmt(s, db_.get());
}

long long Db::scalar_i64(const char* sql) {
    Stmt st = prepare(sql);
    long long v = 0;
    if (st.step_row()) v = st.col_i64(0);
    return v;
}

bool Stmt::step_row() {
    int rc = sqlite3_step(stmt_.get());
    if (rc != SQLITE_ROW && rc != SQLITE_DONE) die(owner_, sqlite3_sql(stmt_.get()));
    return rc == SQLITE_ROW;
}

void Stmt::step_done() {
    int rc = sqlite3_step(stmt_.get());
    if (rc != SQLITE_DONE) die(owner_, sqlite3_sql(stmt_.get()));
    sqlite3_reset(stmt_.get());
    sqlite3_clear_bindings(stmt_.get());
}

}  // namespace cpp_h2
