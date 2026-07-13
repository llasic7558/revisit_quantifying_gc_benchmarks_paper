#ifndef CPP_H2_SCHEMA_HPP
#define CPP_H2_SCHEMA_HPP
#include "Sqlite.hpp"
#include "Tpcc.hpp"
namespace cpp_h2 {
void create_schema(Db& db);
void populate(Db& db, int32_t warehouses, Rng& rng);
}
#endif
