#ifndef CPP_H2_SQLITE_HPP
#define CPP_H2_SQLITE_HPP
#include <sqlite3.h>
#include <memory>
#include <string>
#include <stdexcept>

namespace cpp_h2 {

struct StmtDeleter { void operator()(sqlite3_stmt* s) const { sqlite3_finalize(s); } };
struct DbDeleter   { void operator()(sqlite3* d) const { sqlite3_close(d); } };

class Stmt {
public:
    Stmt() = default;
    explicit Stmt(sqlite3_stmt* s, sqlite3* owner) : stmt_(s), owner_(owner) {}
    void bind_int(int idx, int64_t v)  { sqlite3_bind_int64(stmt_.get(), idx, v); }
    void bind_double(int idx, double v){ sqlite3_bind_double(stmt_.get(), idx, v); }
    void bind_text(int idx, const char* v) { sqlite3_bind_text(stmt_.get(), idx, v, -1, SQLITE_TRANSIENT); }
    bool step_row();
    void step_done();
    void reset() { sqlite3_reset(stmt_.get()); sqlite3_clear_bindings(stmt_.get()); }
    int      col_int(int i)    { return sqlite3_column_int(stmt_.get(), i); }
    int64_t  col_i64(int i)    { return sqlite3_column_int64(stmt_.get(), i); }
    double   col_double(int i) { return sqlite3_column_double(stmt_.get(), i); }
    const char* col_text(int i){ return reinterpret_cast<const char*>(sqlite3_column_text(stmt_.get(), i)); }
    int      col_type(int i)   { return sqlite3_column_type(stmt_.get(), i); }
    int      col_count()       { return sqlite3_column_count(stmt_.get()); }
    sqlite3_stmt* raw() const  { return stmt_.get(); }
private:
    std::unique_ptr<sqlite3_stmt, StmtDeleter> stmt_;
    sqlite3* owner_ = nullptr;  // non-owning, for error messages
};

class Db {
public:
    explicit Db(const std::string& path);
    void exec(const char* sql);
    Stmt prepare(const char* sql);
    long long scalar_i64(const char* sql);
    sqlite3* raw() const { return db_.get(); }
private:
    std::unique_ptr<sqlite3, DbDeleter> db_;
};

}  // namespace cpp_h2
#endif
