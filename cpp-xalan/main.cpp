// main.cpp — cpp_xalan CLI: mirrors c-xalan/xalan.c's main(), minus the
// pthread rep-split (-t is parsed but ignored -- this port is always
// single-threaded, i.e. always behaves like c-xalan's `-t 1` path) and the
// libxslt engine backend (--engine / XALAN_ENGINE are not ported).
//
// Counter accumulation matches c-xalan exactly: nodes_visited /
// templates_matched / output_chars mirror c-xalan's wl_xml_nodes_visited /
// wl_templates_matched / wl_output_chars_written globals, which are
// initialized once and NEVER reset between -n iterations -- so this driver
// sums RunResult's per-call counters across all iterations. "Transforms",
// by contrast, mirrors c-xalan's `printf("  Transforms: %d\n", num_reps *
// num_files)` -- a SINGLE iteration's count, not multiplied by -n.
#include "Xalan.hpp"

#include "alloc_track.hpp"
#include "mallinfo_check.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace cpp_xalan;

namespace {

void usage(const char* prog) {
    std::fprintf(stderr, "Usage: %s (-s <size> | --data <dir> -r <N>) [options]\n", prog);
    std::fprintf(stderr, "\nPreset mode:\n");
    std::fprintf(stderr, "  -s <size>          Use preset: small, default, large\n");
    std::fprintf(stderr, "\nManual mode:\n");
    std::fprintf(stderr, "  --data <dir>       Directory with XML files and .xsl stylesheet\n");
    std::fprintf(stderr, "  -r <N>             Number of repetitions\n");
    std::fprintf(stderr, "\nOptions:\n");
    std::fprintf(stderr, "  -n <N>             Number of benchmark iterations (default: 1)\n");
    std::fprintf(stderr, "  -t <N>             Number of threads (parsed, IGNORED -- always single-threaded)\n");
    std::fprintf(stderr, "  --output <dir>     Write HTML output on the final iteration\n");
    std::fprintf(stderr, "  --alloc-stats      Print allocation statistics\n");
    std::fprintf(stderr, "  -h, --help         Show this help message\n");
}

} // namespace

int main(int argc, char** argv) {
    std::string size_name;
    std::string data_dir;
    std::string output_dir;
    int num_reps = 0;
    int num_iterations = 1;
    bool alloc_stats = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            usage(argv[0]);
            return 0;
        } else if (arg == "-s") {
            if (++i >= argc) { std::fprintf(stderr, "ERROR: -s requires a size\n"); return 1; }
            size_name = argv[i];
        } else if (arg == "--data") {
            if (++i >= argc) { std::fprintf(stderr, "ERROR: --data requires a path\n"); return 1; }
            data_dir = argv[i];
        } else if (arg == "-r") {
            if (++i >= argc) { std::fprintf(stderr, "ERROR: -r requires a number\n"); return 1; }
            num_reps = std::atoi(argv[i]);
        } else if (arg == "-n") {
            if (++i >= argc) { std::fprintf(stderr, "ERROR: -n requires a number\n"); return 1; }
            num_iterations = std::atoi(argv[i]);
        } else if (arg == "-t") {
            // Parsed, intentionally ignored: this port is always single-threaded.
            if (++i >= argc) { std::fprintf(stderr, "ERROR: -t requires a number\n"); return 1; }
        } else if (arg == "--output") {
            if (++i >= argc) { std::fprintf(stderr, "ERROR: --output requires a path\n"); return 1; }
            output_dir = argv[i];
        } else if (arg == "--alloc-stats") {
            alloc_stats = true;
        } else {
            std::fprintf(stderr, "ERROR: unknown argument '%s'\n", arg.c_str());
            usage(argv[0]);
            return 1;
        }
    }

    // Resolve presets (mirrors c-xalan: -s and --data are mutually exclusive).
    if (!size_name.empty()) {
        if (!data_dir.empty()) {
            std::fprintf(stderr, "ERROR: -s and --data are mutually exclusive\n");
            return 1;
        }
        data_dir = "data";
        if (size_name == "small") num_reps = 2;
        else if (size_name == "default") num_reps = 512;
        else if (size_name == "large") num_reps = 8192;
        else { std::fprintf(stderr, "ERROR: unknown size '%s'\n", size_name.c_str()); return 1; }
    }
    if (data_dir.empty() || num_reps <= 0) {
        std::fprintf(stderr, "ERROR: specify -s <size> or --data + -r\n");
        usage(argv[0]);
        return 1;
    }

    if (alloc_stats) {
        track_allocs = 1;
    }

    const std::string display_name = size_name.empty() ? "custom" : size_name;
    std::printf("===== C++ xalan %s starting =====\n", display_name.c_str());
    std::printf("  Reps: %d, Iterations: %d\n", num_reps, num_iterations);

    // Cumulative workload counters, summed across every -n iteration --
    // mirrors c-xalan's wl_xml_nodes_visited / wl_templates_matched /
    // wl_output_chars_written globals, which are never reset between
    // iterations (see file header comment).
    long total_nodes_visited = 0;
    long total_templates_matched = 0;
    long total_output_chars = 0;
    long transforms_per_iter = 0;

    try {
        // Load the stylesheet + corpus ONCE, before the -n loop (matches
        // c-xalan's main(): the single xsl_parse() call and xml_texts[]
        // cache populated before its num_iterations loop). Only the
        // transform pass repeats per iteration.
        LoadedWorkload workload = load_workload(data_dir);

        for (int iter = 0; iter < num_iterations; ++iter) {
            const bool is_final = (iter == num_iterations - 1);
            RunResult r = run_prepared(workload, num_reps, is_final, output_dir);

            total_nodes_visited += r.nodes_visited;
            total_templates_matched += r.templates_matched;
            total_output_chars += r.output_chars;
            transforms_per_iter = r.transforms;

            std::printf("Iteration %d/%d [checksum: %08x]\n", iter + 1, num_iterations,
                        r.checksum);
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return 1;
    }

    std::printf("\nSummary:\n");
    std::printf("  Size:       %s\n", display_name.c_str());
    std::printf("  Iterations: %d\n", num_iterations);
    std::printf("  Reps:       %d\n", num_reps);
    std::printf("  Transforms: %ld\n", transforms_per_iter);
    // Stable, greppable "key: value" counter lines -- exact lowercase keys,
    // colon-separated, so a later regex like `KEY\D+(\d+)` can pull the
    // value out of stdout without depending on the surrounding formatting.
    std::printf("nodes_visited: %ld\n", total_nodes_visited);
    std::printf("templates_matched: %ld\n", total_templates_matched);
    std::printf("output_chars: %ld\n", total_output_chars);

    if (alloc_stats) {
        print_alloc_stats(stderr);
        print_mallinfo_summary(stderr);
        print_t1_t3_agreement(stderr);
    }

    return 0;
}
