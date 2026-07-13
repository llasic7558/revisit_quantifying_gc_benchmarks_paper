// H2.hpp — orchestrator entry point for cpp-h2: wires schema creation,
// population, and the transaction dispatch loop (translated from
// h2_sqlite_run, c-h2/h2_sqlite.c:739-867) into a single run() call.
#ifndef CPP_H2_H2_HPP
#define CPP_H2_H2_HPP

#include "Tpcc.hpp"
#include <cstdint>
#include <string>

namespace cpp_h2 {

struct RunConfig {
    std::string display_name;
    int32_t warehouses = 0;
    int32_t transactions = 0;
    int iterations = 1;
    int64_t seed = TPCC_DACAPO_SEED;
    std::string output_dir;
    std::string state_stats_path;
};

int run(const RunConfig& cfg);

}  // namespace cpp_h2
#endif  // CPP_H2_H2_HPP
