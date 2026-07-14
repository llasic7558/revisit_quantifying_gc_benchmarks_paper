// cpp-zxing — decode the DaCapo zxing corpus via zxing-cpp; emit a
// filepath\tformat\ttext TSV (one row per barcode), scored against the
// c-zxing Java golden. Workload-equivalent to DaCapo zxing, NOT a GC isolation.
#include "Corpus.hpp"
#include "ImageLoad.hpp"
#include "Decode.hpp"
#include "bench_driver.hpp"
#include "alloc_track.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static const char* preset(const char* size) {
    if (!std::strcmp(size, "small"))
        return "../dacapo-23.11-MR2-chopin/dat/zxing/benchmark";
    if (!std::strcmp(size, "default"))
        return "../dacapo-23.11-MR2-chopin/dat/zxing";
    return nullptr;
}

int main(int argc, char** argv) {
    bench::Args args;
    int rc = bench::parse_args(argc, argv, args, preset, /*default_output=*/nullptr);
    if (rc != 0) return rc;

    if (args.alloc_stats) track_allocs = 1;

    auto files = cpp_zxing::enumerate_images(args.input);
    auto opts = cpp_zxing::make_options();

    std::FILE* out = stdout;
    if (args.output) {
        out = std::fopen(args.output, "w");
        if (!out) { std::fprintf(stderr, "cannot open %s\n", args.output); return 2; }
    }

    for (int iter = 0; iter < args.iterations; ++iter) {
        std::FILE* dst = (iter == args.iterations - 1) ? out : nullptr;  // only last iter writes
        if (dst) std::fprintf(dst, "filepath\tformat\ttext\n");
        for (const auto& path : files) {
            cpp_zxing::LoadedImage img = cpp_zxing::load_image(path);
            auto rows = cpp_zxing::decode_to_rows(path, img, opts);
            if (dst)
                for (const auto& r : rows) std::fprintf(dst, "%s\n", r.c_str());
        }
    }

    if (out != stdout) std::fclose(out);

    if (args.alloc_stats) {
        track_allocs = 0;
        print_alloc_stats(stderr);
    }
    std::fprintf(stderr, "cpp-zxing: %zu images\n", files.size());
    return 0;
}
