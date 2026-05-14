#include "graphchi.h"
#include "alloc_track.h"
#include "sharder.h"
#include "chi_binary.h"
#include "shard.h"
#include "engine.h"
#include "als.h"
#include "thread_pool.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <getopt.h>

static void print_help(void) {
    fputs(
        "Usage: graphchi [options]\n"
        "  -s, --size {small|default|large}   DaCapo size preset (default: small)\n"
        "  -t, --threads N                    worker threads (default: nproc)\n"
        "  -n, --iterations N                 DaCapo iteration count (default: 1)\n"
        "      --seed N                       RNG seed (default: 42)\n"
        "      --alloc-stats                  enable allocation tracking\n"
        "      --write-factors PREFIX         write factor matrices to PREFIX_U.mm and PREFIX_M.mm\n"
        "      --dump-rmse FILE               write per-iter RMSE TSV to FILE\n"
        "      --dataset PATH                 override dataset path\n"
        "      --nshards N                    override shard count\n"
        "  -h, --help                         this message\n",
        stderr);
}

static int parse_size(const char *s, RunSize *out) {
    if (!strcmp(s, "small"))   { *out = SIZE_SMALL;   return 0; }
    if (!strcmp(s, "default")) { *out = SIZE_DEFAULT; return 0; }
    if (!strcmp(s, "large"))   { *out = SIZE_LARGE;   return 0; }
    return -1;
}

int main(int argc, char **argv) {
    Options opts = {
        .size = SIZE_SMALL,
        .nthreads = (int)sysconf(_SC_NPROCESSORS_ONLN),
        .iters = 1,
        .seed = 42,
        .alloc_stats = 0,
        .write_factors = NULL,
        .dump_rmse = NULL,
        .dataset_path = NULL,
        .nshards = 0,
    };
    static const struct option longopts[] = {
        {"size",          required_argument, 0, 's'},
        {"threads",       required_argument, 0, 't'},
        {"iterations",    required_argument, 0, 'n'},
        {"seed",          required_argument, 0,  1 },
        {"alloc-stats",   no_argument,       0,  2 },
        {"write-factors", required_argument, 0,  3 },
        {"dump-rmse",     required_argument, 0,  4 },
        {"dataset",       required_argument, 0,  5 },
        {"nshards",       required_argument, 0,  6 },
        {"help",          no_argument,       0, 'h'},
        {0,0,0,0}
    };
    int c;
    while ((c = getopt_long(argc, argv, "s:t:n:h", longopts, NULL)) != -1) {
        switch (c) {
            case 's':
                if (parse_size(optarg, &opts.size)) {
                    fprintf(stderr, "bad --size: %s\n", optarg); return 2;
                }
                break;
            case 't': opts.nthreads = atoi(optarg); break;
            case 'n': opts.iters    = atoi(optarg); break;
            case 1:   opts.seed     = strtoll(optarg, NULL, 10); break;
            case 2:   opts.alloc_stats = 1; break;
            case 3:   opts.write_factors = optarg; break;
            case 4:   opts.dump_rmse = optarg; break;
            case 5:   opts.dataset_path = optarg; break;
            case 6:   opts.nshards = atoi(optarg); break;
            case 'h': print_help(); return 0;
            default: print_help(); return 2;
        }
    }
    return graphchi_run(&opts);
}

static const char *resolve_dataset(const Options *opts) {
    if (opts->dataset_path) return opts->dataset_path;
    switch (opts->size) {
        case SIZE_SMALL:   return "data_netflix_mm_10K";
        case SIZE_DEFAULT: return "data_netflix_mm_1M";
        case SIZE_LARGE:   return "data_netflix_mm";
    }
    return "data_netflix_mm_10K";
}

static int default_nshards(RunSize sz) {
    return (sz == SIZE_LARGE) ? 4 : 2;
}

static int write_factor_matrix(const char *path, const double *F,
                               int32_t nrows, int32_t ncols) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "%%%%MatrixMarket matrix array real general\n");
    fprintf(f, "%d %d\n", (int)ncols, (int)nrows);
    for (int32_t r = 0; r < nrows; r++)
        for (int32_t cc = 0; cc < ncols; cc++)
            fprintf(f, "%.10g\n", F[(size_t)r * ncols + cc]);
    fclose(f);
    return 0;
}

/* Detect whether DaCapo's pre-sharded binary files exist for this dataset.
   If <path>.<nshards>.intervalsjava exists, load via chi_binary. Otherwise
   run our own in-memory sharder on the .mm file. */
static int dataset_is_pre_sharded(const char *path, int nshards) {
    char p[1024];
    snprintf(p, sizeof(p), "%s.%d.intervalsjava", path, nshards);
    struct stat st;
    return stat(p, &st) == 0 && st.st_size > 0;
}

/* For pre-sharded paths, resolve to the DaCapo source file (no `data_`
   prefix), because chi_binary expects the raw base path. */
static const char *resolve_chi_base(const Options *opts) {
    if (opts->dataset_path) return opts->dataset_path;
    switch (opts->size) {
        case SIZE_SMALL:
            return "../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K";
        case SIZE_DEFAULT:
            return "../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_1M";
        case SIZE_LARGE:
            return "../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm";
    }
    return "../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K";
}

int graphchi_run(const Options *opts) {
    const char *path = resolve_dataset(opts);
    int nshards = opts->nshards > 0 ? opts->nshards : default_nshards(opts->size);

    /* Check if the DaCapo pre-sharded binary files exist next to the
       original data path (not the data_* symlink). */
    const char *chi_base = resolve_chi_base(opts);
    int pre_sharded = dataset_is_pre_sharded(chi_base, nshards);

    Shard *shards = NULL;
    int32_t NL, NR;
    int32_t num_vertices = 0;
    int64_t total_edges = 0;
    if (pre_sharded) {
        if (chi_binary_load(chi_base, nshards, &shards, &NL, &NR,
                            &num_vertices, &total_edges) != 0) {
            fprintf(stderr, "graphchi_run: chi_binary_load(%s) failed\n", chi_base); return 1;
        }
        /* Print the DaCapo-compatible pre-iteration messages in order. */
        printf("Found shards -- no need to preprocess\n");
        printf("Set latent factor dimension to: %d\n", ALS_D);
        printf("Initializing latent factors for %d vertices\n", num_vertices);
        printf("Creating 1 blocks\n");
        printf("Total edges: %lld\n", (long long)total_edges);
    } else {
        if (sharder_build(path, nshards, &shards, &NL, &NR) != 0) {
            fprintf(stderr, "graphchi_run: sharder_build(%s) failed\n", path); return 1;
        }
    }

    AlsCtx ctx;
    als_init_factors(&ctx, NL, NR, opts->seed);

    ThreadPool *pool = pool_create(opts->nthreads);

    if (opts->alloc_stats) {
        alloc_track_reset();
        alloc_track_enable(1);
    }

    FILE *rmse_fp = NULL;
    if (opts->dump_rmse) {
        rmse_fp = fopen(opts->dump_rmse, "w");
        if (!rmse_fp) { perror(opts->dump_rmse); return 1; }
        fprintf(rmse_fp, "iter\trmse\n");
    }

    EngineConfig ec = {
        .niters = ALS_NITERS,
        .chunk_size = 64,
        .target_subinterval_edges = 1000000,
    };

    if (opts->dump_rmse) {
        for (int it = 0; it < ALS_NITERS; it++) {
            uint64_t z = 0;
            atomic_store(&ctx.rmse_sq_bits, z);
            atomic_store(&ctx.edges_seen, 0);
            EngineConfig ec1 = ec; ec1.niters = 1;
            engine_run(shards, nshards, &ctx, pool, &ec1);
            double sq = als_atomic_load_double(&ctx.rmse_sq_bits);
            uint64_t en = atomic_load(&ctx.edges_seen);
            double rmse = en ? sqrt(sq / (double)en) : 0.0;
            fprintf(rmse_fp, "%d\t%.10g\n", it, rmse);
        }
    } else {
        engine_run(shards, nshards, &ctx, pool, &ec);
    }

    if (opts->alloc_stats) {
        alloc_track_enable(0);
        alloc_track_report();
    }

    if (rmse_fp) fclose(rmse_fp);

    if (opts->write_factors) {
        char buf_u[1024], buf_m[1024];
        snprintf(buf_u, sizeof(buf_u), "%s_U.mm", opts->write_factors);
        snprintf(buf_m, sizeof(buf_m), "%s_M.mm", opts->write_factors);
        if (write_factor_matrix(buf_u, ctx.factors,            NL, ALS_D)) {
            fprintf(stderr, "write %s failed\n", buf_u); return 1;
        }
        if (write_factor_matrix(buf_m, ctx.factors + (size_t)NL * ALS_D, NR, ALS_D)) {
            fprintf(stderr, "write %s failed\n", buf_m); return 1;
        }
    }

    printf("Left %d, Right %d\n", NL, NR);

    pool_destroy(pool);
    for (int k = 0; k < nshards; k++) shard_free(&shards[k]);
    free(shards);
    als_free(&ctx);
    return 0;
}
