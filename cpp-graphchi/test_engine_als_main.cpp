#include "als_matrix_factorization.hpp"
#include "graph_chi_engine.hpp"
#include "huge_double_matrix.hpp"
#include "java_random.hpp"
#include "memory_shard.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

int main() {
    using namespace cpp_graphchi;

    // Bipartite graph over vids [0,6): left = 3 users (0,1,2), right = 3
    // movies (3,4,5), 9 ratings, edges stored as (src=movie, dst=user).
    //
    // Two shards, split at the user/movie boundary, mirroring how c-graphchi
    // partitions edges by destination:
    //   shard0 [0,3): holds ALL 9 edges (every dst=user falls in [0,3)) — its
    //                 home fill gives each user its full incident-edge list.
    //   shard1 [3,6): holds ZERO edges (no dst=movie ever occurs) — movies
    //                 are instead filled entirely via cross-shard lookup into
    //                 shard0's src_range (src=movie falls in [3,6)).
    // This is required for both sides to actually update: a single shard
    // spanning [0,6) would let movies (src-only vertices) never receive any
    // edges, since load_window()'s cross-shard step always skips k==interval
    // and there is no other shard to supply them.
    MemoryShard shard0(0, 3);
    shard0.alloc_arrays(9);
    // Ascending by src (movie id), as build_src_offsets() requires.
    int64_t e = 0;
    for (int32_t movie = 3; movie < 6; movie++)
        for (int32_t user = 0; user < 3; user++) {
            shard0.src[e] = movie; shard0.dst[e] = user;
            shard0.weight[e] = static_cast<float>(1 + ((user + movie) % 5));
            e++;
        }
    shard0.build_src_offsets();

    MemoryShard shard1(3, 6);
    shard1.alloc_arrays(0);
    shard1.build_src_offsets();

    std::vector<MemoryShard> shards;
    shards.push_back(std::move(shard0));
    shards.push_back(std::move(shard1));

    HugeDoubleMatrix factors(6, ALSMatrixFactorization::kD);
    JavaRandom rng(42);
    factors.randomize(rng);

    ALSMatrixFactorization program(factors);
    EngineConfig cfg;  // 5 iters
    GraphChiEngine engine(shards, cfg);

    std::vector<double> rmses;
    for (int it = 0; it < cfg.num_iterations; it++) {
        GraphChiContext ctx{it, cfg.num_iterations, /*measure=*/true};
        program.begin_iteration();
        engine.run_iteration(program, ctx);
        rmses.push_back(program.rmse());
    }

    for (double r : rmses)
        if (!std::isfinite(r)) { std::fprintf(stderr, "non-finite RMSE\n"); return 1; }
    if (!(rmses.back() < rmses.front())) {
        std::fprintf(stderr, "RMSE did not decrease: first=%.6g last=%.6g\n", rmses.front(), rmses.back());
        return 1;
    }
    std::printf("engine_als: 5-iter ALS on tiny graph, RMSE %.4g -> %.4g\n", rmses.front(), rmses.back());
    return 0;
}
