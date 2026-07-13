// main.cpp — cpp_h2 CLI: manual flag parsing (mirrors c-h2/h2.c's main())
// for -s/-t/-n/-o/--output/--state-stats/--alloc-stats, since bench::parse_args
// maps size directly to a data-directory string rather than the
// warehouses/transactions pair TPC-C needs. -t is required to be 1: this
// port is always single-threaded (deterministic single-worker validation),
// unlike c-h2 which supports multi-threaded runs.
#include "H2.hpp"
#include "Tpcc.hpp"

#include "alloc_track.hpp"
#include "mallinfo_check.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace cpp_h2;

namespace {

void usage(const char* prog) {
    std::fprintf(stderr,
        "Usage: %s [-s small|default|large] [-t 1] [-n N] [-o dir] "
        "[--state-stats path] [--alloc-stats]\n", prog);
}

} // namespace

int main(int argc, char** argv) {
    std::string size = "small", output_dir, state_stats;
    int threads = 1, iterations = 1;
    bool alloc_stats = false;

    for (int i = 1; i < argc; i++) {
        auto next = [&](const char* flag) -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", flag); std::exit(2); }
            return argv[++i];
        };
        if (!std::strcmp(argv[i], "-s")) size = next("-s");
        else if (!std::strcmp(argv[i], "-t")) threads = std::atoi(next("-t"));
        else if (!std::strcmp(argv[i], "-n")) iterations = std::atoi(next("-n"));
        else if (!std::strcmp(argv[i], "-o") || !std::strcmp(argv[i], "--output")) output_dir = next(argv[i]);
        else if (!std::strcmp(argv[i], "--state-stats")) state_stats = next("--state-stats");
        else if (!std::strcmp(argv[i], "--alloc-stats")) alloc_stats = true;
        else if (!std::strcmp(argv[i], "-h") || !std::strcmp(argv[i], "--help")) {
            usage(argv[0]);
            return 1;
        } else {
            std::fprintf(stderr, "unknown arg: %s\n", argv[i]);
            return 2;
        }
    }
    if (threads != 1) {
        std::fprintf(stderr, "ERROR: cpp-h2 requires -t 1 for deterministic validation\n");
        return 1;
    }
    if (iterations < 1) iterations = 1;

    RunConfig cfg;
    cfg.display_name = "cpp h2 " + size;
    cfg.seed = TPCC_DACAPO_SEED;
    cfg.iterations = iterations;
    cfg.output_dir = output_dir;
    cfg.state_stats_path = state_stats;
    if (size == "small")        { cfg.warehouses = 2;   cfg.transactions = 400; }
    else if (size == "default") { cfg.warehouses = 16;  cfg.transactions = 100000; }
    else if (size == "large")   { cfg.warehouses = 128; cfg.transactions = 2500000; }
    else { std::fprintf(stderr, "bad size: %s\n", size.c_str()); return 2; }

    if (alloc_stats) track_allocs = 1;
    try {
        int rc = run(cfg);
        if (alloc_stats) {
            print_alloc_stats(stderr);
            print_mallinfo_summary(stderr);
            print_t1_t3_agreement(stderr);
        }
        return rc;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return 1;
    }
}
