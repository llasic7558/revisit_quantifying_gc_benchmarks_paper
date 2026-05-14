#ifndef CPP_COMMON_BENCH_DRIVER_HPP
#define CPP_COMMON_BENCH_DRIVER_HPP

#include <cstdio>
#include <cstdlib>
#include <cstring>

// Shared argv parsing for cpp-* benchmark ports.
//
// Recognised flags:
//   -s small|default|large  — resolved via preset_fn(size) -> path
//   -i <path>               — raw input path (bypasses preset)
//   -o <path>               — output path (overrides default_output)
//   -n N                    — iteration count (N >= 1)
//   -t N                    — thread count (N >= 1); benchmark decides what it means
//   --alloc-stats           — enable T1 tracking and print T1+T3 summary at shutdown
//   -h, --help              — print usage, return 1
//
// Each benchmark is responsible for:
//   - defining its own preset_fn (maps size token to an input path)
//   - passing its default output path
//   - using args.threads if the benchmark is multi-threaded (biojava ignores it)
//   - calling track_allocs / print_alloc_stats / print_t1_t3_agreement itself

namespace bench {

struct Args {
    const char* input       = nullptr;
    const char* output      = nullptr;
    int         iterations  = 1;
    int         threads     = 1;
    bool        alloc_stats = false;
};

using PresetFn = const char* (*)(const char* size);

// Returns:
//   0 = success (args populated, args.input non-null; caller proceeds)
//   1 = --help requested (usage printed to stderr; caller returns 1)
//   2 = parse error or missing -s/-i (usage printed to stderr; caller returns 2)
//
// The idiomatic caller is:
//   int rc = bench::parse_args(...);
//   if (rc != 0) return rc;
inline int parse_args(int argc, char** argv, Args& args,
                      PresetFn preset_fn,
                      const char* default_output) {
    args.output = default_output;

    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "-s") && i + 1 < argc) {
            const char* p = preset_fn(argv[++i]);
            if (!p) { std::fprintf(stderr, "bad size: %s\n", argv[i]); return 2; }
            args.input = p;
        } else if (!std::strcmp(argv[i], "-i") && i + 1 < argc) {
            args.input = argv[++i];
        } else if (!std::strcmp(argv[i], "-o") && i + 1 < argc) {
            args.output = argv[++i];
        } else if (!std::strcmp(argv[i], "-n") && i + 1 < argc) {
            args.iterations = std::atoi(argv[++i]);
            if (args.iterations < 1) args.iterations = 1;
        } else if (!std::strcmp(argv[i], "-t") && i + 1 < argc) {
            args.threads = std::atoi(argv[++i]);
            if (args.threads < 1) args.threads = 1;
        } else if (!std::strcmp(argv[i], "--alloc-stats")) {
            args.alloc_stats = true;
        } else if (!std::strcmp(argv[i], "-h") || !std::strcmp(argv[i], "--help")) {
            std::fprintf(stderr,
                "Usage: %s (-s small|default|large | -i <path>) "
                "[-o <out>] [-n N] [-t N] [--alloc-stats]\n", argv[0]);
            return 1;
        } else {
            std::fprintf(stderr, "unknown arg: %s\n", argv[i]);
            std::fprintf(stderr,
                "Usage: %s (-s small|default|large | -i <path>) "
                "[-o <out>] [-n N] [-t N] [--alloc-stats]\n", argv[0]);
            return 2;
        }
    }
    if (!args.input) {
        std::fprintf(stderr,
            "Usage: %s (-s small|default|large | -i <path>) "
            "[-o <out>] [-n N] [-t N] [--alloc-stats]\n", argv[0]);
        return 2;
    }
    return 0;
}

}  // namespace bench
#endif
