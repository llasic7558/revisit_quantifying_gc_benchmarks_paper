#include "shard_loader.hpp"
#include <sys/stat.h>
#include <cstdio>

static bool exists(const char* p) { struct stat st; return ::stat(p, &st) == 0; }

int main() {
    using namespace cpp_graphchi;
    const std::string base = "../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K";
    const std::string probe = base + ".2.intervalsjava";
    if (!exists(probe.c_str())) {
        std::fprintf(stderr, "SKIP: DaCapo graphchi data not present (%s)\n", probe.c_str());
        return 77;  // CTest SKIP_RETURN_CODE
    }
    LoadedGraph g = load_pre_sharded(base, 2);
    if (g.NL != 9789 || g.NR != 8) { std::fprintf(stderr, "NL/NR = %d/%d want 9789/8\n", g.NL, g.NR); return 1; }
    if (g.total_edges != 10000) { std::fprintf(stderr, "edges = %lld want 10000\n", static_cast<long long>(g.total_edges)); return 1; }
    if (g.num_vertices != 9798) { std::fprintf(stderr, "num_vertices = %d want 9798\n", g.num_vertices); return 1; }
    if (g.shards.size() != 2) { std::fprintf(stderr, "shards = %zu want 2\n", g.shards.size()); return 1; }
    int64_t sum = 0; for (const auto& s : g.shards) sum += s.num_edges();
    if (sum != 10000) { std::fprintf(stderr, "shard edge sum = %lld want 10000\n", static_cast<long long>(sum)); return 1; }
    std::printf("shard_loader: netflix_mm_10K NL=%d NR=%d edges=%lld OK\n",
                g.NL, g.NR, static_cast<long long>(g.total_edges));
    return 0;
}
