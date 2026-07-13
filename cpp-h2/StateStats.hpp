#ifndef CPP_H2_STATE_STATS_HPP
#define CPP_H2_STATE_STATS_HPP
#include "Sqlite.hpp"
#include <string>
namespace cpp_h2 { void write_state_stats(Db& db, const std::string& path); }
#endif
