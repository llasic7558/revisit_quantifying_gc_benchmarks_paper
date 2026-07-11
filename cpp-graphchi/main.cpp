// cpp-graphchi — DaCapo graphchi ALS port (idiomatic C++). Orchestration.
#include "als_matrix_factorization.hpp"
#include "graph_chi_engine.hpp"
#include "huge_double_matrix.hpp"
#include "java_random.hpp"
#include "shard_loader.hpp"

#include "alloc_track.hpp"      // cpp-common T1
#include "mallinfo_check.hpp"   // cpp-common T3

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace {

using namespace cpp_graphchi;

struct Options {
    std::string size = "small";
    int         threads = 1;      // single-threaded port; accepted, ignored beyond 1
    int         iters = 1;        // DaCapo invocation count
    int64_t     seed = 42;
    bool        alloc_stats = false;
    const char* dump_rmse = nullptr;
    const char* write_factors = nullptr;
    const char* dataset = nullptr;
    int         nshards = 0;      // 0 = auto
};

void usage(const char* argv0) {
    std::fprintf(stderr,
        "Usage: %s [-s small|default] [-t 1] [-n N] [--seed N] "
        "[--alloc-stats] [--dump-rmse FILE] [--write-factors PFX] "
        "[--dataset PATH] [--nshards N]\n", argv0);
}

int default_nshards(const std::string& size) { return size == "large" ? 4 : 2; }

std::string resolve_base(const Options& o) {
    if (o.dataset) return o.dataset;
    const std::string dir = "../dacapo-23.11-MR2-chopin/dat/graphchi/";
    if (o.size == "small")   return dir + "netflix_mm_10K";
    if (o.size == "default") return dir + "netflix_mm_1M";
    if (o.size == "large")   return dir + "netflix_mm";
    return dir + "netflix_mm_10K";
}

// MatrixMarket array output identical to c-graphchi write_factor_matrix.
int write_factor_matrix(const std::string& path, const HugeDoubleMatrix& f,
                        int32_t row0, int32_t nrows) {
    std::FILE* fp = std::fopen(path.c_str(), "w");
    if (!fp) return -1;
    const int32_t ncols = f.num_cols();
    std::fprintf(fp, "%%%%MatrixMarket matrix array real general\n");
    std::fprintf(fp, "%d %d\n", static_cast<int>(ncols), static_cast<int>(nrows));
    for (int32_t r = 0; r < nrows; r++) {
        const double* row = f.row(row0 + r);
        for (int32_t c = 0; c < ncols; c++) std::fprintf(fp, "%.10g\n", row[c]);
    }
    std::fclose(fp);
    return 0;
}

int parse_args(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        auto next = [&](const char* name) -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a value\n", name); std::exit(2); }
            return argv[++i];
        };
        if (!std::strcmp(a, "-s")) o.size = next("-s");
        else if (!std::strcmp(a, "-t")) o.threads = std::atoi(next("-t"));
        else if (!std::strcmp(a, "-n")) o.iters = std::atoi(next("-n"));
        else if (!std::strcmp(a, "--seed")) o.seed = std::strtoll(next("--seed"), nullptr, 10);
        else if (!std::strcmp(a, "--alloc-stats")) o.alloc_stats = true;
        else if (!std::strcmp(a, "--dump-rmse")) o.dump_rmse = next("--dump-rmse");
        else if (!std::strcmp(a, "--write-factors")) o.write_factors = next("--write-factors");
        else if (!std::strcmp(a, "--dataset")) o.dataset = next("--dataset");
        else if (!std::strcmp(a, "--nshards")) o.nshards = std::atoi(next("--nshards"));
        else if (!std::strcmp(a, "-h") || !std::strcmp(a, "--help")) { usage(argv[0]); return 1; }
        else { std::fprintf(stderr, "unknown arg: %s\n", a); usage(argv[0]); return 2; }
    }
    return 0;
}

int run(const Options& o) {
    const std::string base = resolve_base(o);
    const int nshards = o.nshards > 0 ? o.nshards : default_nshards(o.size);

    LoadedGraph g = load_pre_sharded(base, nshards);

    // DaCapo-compatible pre-iteration stdout (digest surface).
    std::printf("Found shards -- no need to preprocess\n");
    std::printf("Set latent factor dimension to: %d\n", ALSMatrixFactorization::kD);
    std::printf("Initializing latent factors for %d vertices\n", g.num_vertices);
    std::printf("Creating 1 blocks\n");
    std::printf("Total edges: %lld\n", static_cast<long long>(g.total_edges));

    // num_vertices intentionally exceeds NL+NR by the isolated padding vertex to match
    // Java's HugeDoubleMatrix(numVertices, D). This is safer than the C port's NL+NR
    // sizing: the padding vertex is never referenced by any edge, so its trailing RNG
    // draw doesn't affect earlier factors.
    HugeDoubleMatrix factors(g.num_vertices, ALSMatrixFactorization::kD);
    JavaRandom rng(o.seed);
    factors.randomize(rng);

    ALSMatrixFactorization program(factors);
    EngineConfig cfg;  // num_iterations = 5
    GraphChiEngine engine(g.shards, cfg);

    if (o.alloc_stats) track_allocs = 1;

    if (o.dump_rmse) {
        std::FILE* rf = std::fopen(o.dump_rmse, "w");
        if (!rf) { std::perror(o.dump_rmse); return 1; }
        std::fprintf(rf, "iter\trmse\n");
        for (int it = 0; it < cfg.num_iterations; it++) {
            GraphChiContext ctx{it, cfg.num_iterations, /*measure=*/true};
            program.begin_iteration();
            engine.run_iteration(program, ctx);
            std::fprintf(rf, "%d\t%.10g\n", it, program.rmse());
        }
        std::fclose(rf);
    } else {
        for (int it = 0; it < cfg.num_iterations; it++) {
            GraphChiContext ctx{it, cfg.num_iterations, /*measure=*/false};
            ctx.measure = ctx.is_last_iteration();
            if (ctx.measure) program.begin_iteration();
            engine.run_iteration(program, ctx);
        }
    }

    if (o.alloc_stats) {
        track_allocs = 0;
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }

    if (o.write_factors) {
        const std::string pfx = o.write_factors;
        if (write_factor_matrix(pfx + "_U.mm", factors, 0, g.NL) ||
            write_factor_matrix(pfx + "_M.mm", factors, g.NL, g.NR)) {
            std::fprintf(stderr, "write factors failed\n"); return 1;
        }
    }

    std::printf("Left %d, Right %d\n", g.NL, g.NR);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    const int rc = parse_args(argc, argv, o);
    if (rc == 1) return 0;   // --help
    if (rc != 0) return rc;  // parse error
    try {
        return run(o);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "cpp-graphchi: %s\n", e.what());
        return 1;
    }
}
