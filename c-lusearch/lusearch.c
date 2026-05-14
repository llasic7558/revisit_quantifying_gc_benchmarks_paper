#include "lusearch.h"
#include <time.h>
#include <pthread.h>
#include <sys/stat.h>
#include <errno.h>

#define NUM_SIZE_BUCKETS 8
static const char *bucket_labels[NUM_SIZE_BUCKETS] = {
    "0-16", "17-32", "33-64", "65-128", "129-256", "257-512", "513-1024", "1025+"
};

static void usage(const char *prog)
{
    fprintf(stderr, "Usage: %s (-s <size> | --index <dir> --queries <dir> -q <N>) [options]\n", prog);
    fprintf(stderr, "\nPreset mode:\n");
    fprintf(stderr, "  -s <size>          Use preset: small, default, large\n");
    fprintf(stderr, "\nManual mode:\n");
    fprintf(stderr, "  --index <dir>      Directory containing c-luindex index.bin\n");
    fprintf(stderr, "  --queries <dir>    Directory containing query*.txt files\n");
    fprintf(stderr, "  -q <N>             Number of query sets to process\n");
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -n <N>             Number of iterations (default: 1)\n");
    fprintf(stderr, "  -t <N>             Number of threads (default: 1)\n");
    fprintf(stderr, "  --top <N>          Top-N results per query (default: 10)\n");
    fprintf(stderr, "  --output <dir>     Output directory (default: scratch)\n");
    fprintf(stderr, "  --alloc-stats      Print allocation statistics (accurate with -t 1)\n");
}

/* ── Result writing ──────────────────────────────────────────────── */

static void write_results(FILE *out, const char *query_file,
                          const char *term, TopNCollector *col)
{
    if (col->count == 0) {
        fprintf(out, "%s\t%s\t0\t\t\n", query_file, term);
        return;
    }
    /* Sort hits by score descending for output */
    ScoredDoc *sorted = TRACKED_MALLOC((size_t)col->count * sizeof(ScoredDoc));
    memcpy(sorted, col->hits, (size_t)col->count * sizeof(ScoredDoc));
    /* Selection sort by score desc, tie-break by doc_id asc (matching Lucene) */
    for (int i = 0; i < col->count; i++) {
        int best = i;
        for (int j = i + 1; j < col->count; j++)
            if (sorted[j].score > sorted[best].score ||
                (sorted[j].score == sorted[best].score &&
                 sorted[j].doc_id < sorted[best].doc_id))
                best = j;
        if (best != i) {
            ScoredDoc tmp = sorted[i];
            sorted[i] = sorted[best];
            sorted[best] = tmp;
        }
    }
    for (int i = 0; i < col->count; i++)
        fprintf(out, "%s\t%s\t%d\t%u\t%.6f\n",
                query_file, term, i + 1, sorted[i].doc_id, sorted[i].score);
    TRACKED_FREE(sorted);
}

/* ── Worker thread ───────────────────────────────────────────────── */

static void *search_worker(void *arg)
{
    ThreadCtx *ctx = (ThreadCtx *)arg;

    /* Build BM25 norm cache once for this thread */
    float bm25_cache[256];
    build_bm25_cache(bm25_cache, ctx->index->avg_doc_length);

    char outpath[1024];
    snprintf(outpath, sizeof(outpath), "%s/lusearch.out%d",
             ctx->output_dir, ctx->thread_id);
    FILE *out = fopen(outpath, "w");
    if (!out) {
        fprintf(stderr, "ERROR: cannot open %s: %s\n", outpath, strerror(errno));
        return NULL;
    }

    for (int i = 0; i < ctx->num_sets; i++) {
        QuerySet *qs = &ctx->query_sets[i];
        for (int j = 0; j < qs->count; j++) {
            TopNCollector *col = search_term(ctx->index, qs->terms[j],
                                             ctx->top_n, bm25_cache);
            wl_results_collected += col->count;
            write_results(out, qs->filename ? qs->filename : "unknown",
                          qs->terms[j], col);
            collector_free(col);
        }
    }

    fclose(out);
    return NULL;
}

int main(int argc, char **argv)
{
    const char *size_name = NULL;
    const char *index_dir = NULL;
    const char *query_dir = NULL;
    const char *output_dir = "scratch";
    const char *workload_stats_path = NULL;
    int num_query_sets = 0;
    int num_iterations = 1;
    int num_threads = 1;
    int top_n = 10;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]); return 0;
        } else if (strcmp(argv[i], "-s") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -s requires a size\n"); return 1; }
            size_name = argv[i];
        } else if (strcmp(argv[i], "--index") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --index requires a path\n"); return 1; }
            index_dir = argv[i];
        } else if (strcmp(argv[i], "--queries") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --queries requires a path\n"); return 1; }
            query_dir = argv[i];
        } else if (strcmp(argv[i], "-q") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -q requires a number\n"); return 1; }
            num_query_sets = atoi(argv[i]);
        } else if (strcmp(argv[i], "-n") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -n requires a number\n"); return 1; }
            num_iterations = atoi(argv[i]);
        } else if (strcmp(argv[i], "-t") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -t requires a number\n"); return 1; }
            num_threads = atoi(argv[i]);
        } else if (strcmp(argv[i], "--top") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --top requires a number\n"); return 1; }
            top_n = atoi(argv[i]);
        } else if (strcmp(argv[i], "--output") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --output requires a path\n"); return 1; }
            output_dir = argv[i];
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            track_allocs = 1;
        } else if (strcmp(argv[i], "--workload-stats") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --workload-stats requires a path\n"); return 1; }
            workload_stats_path = argv[i];
            track_allocs = 1;
        } else {
            fprintf(stderr, "ERROR: unknown argument '%s'\n", argv[i]);
            usage(argv[0]); return 1;
        }
    }

    /* Resolve size presets */
    if (size_name) {
        if (index_dir || query_dir) {
            fprintf(stderr, "ERROR: -s and --index/--queries are mutually exclusive\n");
            return 1;
        }
        query_dir = "data/queries";
        if (strcmp(size_name, "small") == 0) {
            /* DaCapo uses index-default for all sizes; only query count varies */
            index_dir = "../c-luindex/index-default";
            num_query_sets = 8;
        } else if (strcmp(size_name, "default") == 0) {
            index_dir = "../c-luindex/index-default";
            num_query_sets = 2048;
        } else if (strcmp(size_name, "large") == 0) {
            index_dir = "../c-luindex/index-default";
            num_query_sets = 2048;
        } else {
            fprintf(stderr, "ERROR: unknown size '%s'\n", size_name);
            return 1;
        }
    }

    if (!index_dir || !query_dir) {
        fprintf(stderr, "ERROR: specify -s <size> or --index + --queries\n");
        usage(argv[0]); return 1;
    }
    if (num_query_sets <= 0) {
        fprintf(stderr, "ERROR: specify -q <N> or use -s preset\n");
        return 1;
    }

    const char *display_name = size_name ? size_name : "custom";
    printf("===== C lusearch %s starting =====\n", display_name);
    printf("  Threads: %d, Query sets: %d, Top-N: %d, Iterations: %d\n",
           num_threads, num_query_sets, top_n, num_iterations);

    /* Load index (once, shared across iterations and threads) */
    printf("Loading index from %s...\n", index_dir);
    SearchIndex *idx = index_load(index_dir);
    if (!idx) { fprintf(stderr, "ERROR: failed to load index\n"); return 1; }
    printf("  %u terms, %u docs, avg doc length %.1f\n",
           idx->num_terms, idx->num_docs, idx->avg_doc_length);

    /* Load queries */
    printf("Loading queries from %s...\n", query_dir);
    int total_sets = 0;
    QuerySet *all_sets = query_load_sets(query_dir, num_query_sets, &total_sets);
    if (!all_sets || total_sets == 0) {
        fprintf(stderr, "ERROR: no query files found in %s\n", query_dir);
        return 1;
    }
    printf("  Loaded %d query sets\n", total_sets);

    /* Create output directory */
    mkdir(output_dir, 0755);

    struct timespec t_total_start, t_total_end;
    clock_gettime(CLOCK_MONOTONIC, &t_total_start);

    for (int iter = 0; iter < num_iterations; iter++) {
        struct timespec t_start, t_end;
        clock_gettime(CLOCK_MONOTONIC, &t_start);

        if (num_threads == 1) {
            /* Single-threaded: avoid pthread overhead */
            ThreadCtx ctx = {
                .index = idx, .query_sets = all_sets, .num_sets = total_sets,
                .thread_id = 0, .output_dir = output_dir, .top_n = top_n
            };
            search_worker(&ctx);
        } else {
            /* Multi-threaded: divide query sets across threads */
            pthread_t *threads = malloc((size_t)num_threads * sizeof(pthread_t));
            ThreadCtx *ctxs = malloc((size_t)num_threads * sizeof(ThreadCtx));

            int sets_per_thread = total_sets / num_threads;
            int remainder = total_sets % num_threads;
            int offset = 0;

            for (int t = 0; t < num_threads; t++) {
                int n = sets_per_thread + (t < remainder ? 1 : 0);
                ctxs[t] = (ThreadCtx){
                    .index = idx, .query_sets = &all_sets[offset], .num_sets = n,
                    .thread_id = t, .output_dir = output_dir, .top_n = top_n
                };
                offset += n;
                pthread_create(&threads[t], NULL, search_worker, &ctxs[t]);
            }

            for (int t = 0; t < num_threads; t++)
                pthread_join(threads[t], NULL);

            free(threads);
            free(ctxs);
        }

        clock_gettime(CLOCK_MONOTONIC, &t_end);
        double elapsed = (double)(t_end.tv_sec - t_start.tv_sec) +
                          (double)(t_end.tv_nsec - t_start.tv_nsec) / 1e9;
        printf("Iteration %d/%d: %.3fs\n", iter + 1, num_iterations, elapsed);
    }

    clock_gettime(CLOCK_MONOTONIC, &t_total_end);
    double total_elapsed = (double)(t_total_end.tv_sec - t_total_start.tv_sec) +
                           (double)(t_total_end.tv_nsec - t_total_start.tv_nsec) / 1e9;
    long total_msec = (long)(total_elapsed * 1000);

    printf("===== C lusearch %s PASSED in %ld msec =====\n", display_name, total_msec);

    int total_queries = 0;
    for (int i = 0; i < total_sets; i++)
        total_queries += all_sets[i].count;

    printf("\nSummary:\n");
    printf("  Size:          %s\n", display_name);
    printf("  Iterations:    %d\n", num_iterations);
    printf("  Threads:       %d\n", num_threads);
    printf("  Query sets:    %d\n", total_sets);
    printf("  Total queries: %d\n", total_queries);
    printf("  Index terms:   %u\n", idx->num_terms);
    printf("  Index docs:    %u\n", idx->num_docs);
    printf("  Total time:    %.3f seconds\n", total_elapsed);
    if (num_iterations > 1)
        printf("  Average:       %.3f seconds/iteration\n", total_elapsed / num_iterations);

    query_sets_free(all_sets, total_sets);
    index_free_search(idx);

    if (track_allocs) {
        printf("\nAllocation Statistics:\n");
        printf("  malloc calls: %ld\n", alloc_count);
        printf("  free calls:   %ld\n", free_count);
        printf("  total bytes:  %ld (%.2f MB)\n",
               alloc_bytes, (double)alloc_bytes / (1024 * 1024));
        printf("  Size distribution:\n");
        for (int i = 0; i < NUM_SIZE_BUCKETS; i++) {
            if (alloc_by_bucket[i] > 0)
                printf("    %8s bytes: %ld allocations\n",
                       bucket_labels[i], alloc_by_bucket[i]);
        }
    }

    if (workload_stats_path) {
        FILE *jf = fopen(workload_stats_path, "w");
        if (jf) {
            fprintf(jf, "{\n");
            fprintf(jf, "  \"benchmark\": \"lusearch\",\n");
            fprintf(jf, "  \"language\": \"c\",\n");
            fprintf(jf, "  \"counters\": {\n");
            fprintf(jf, "    \"queries_executed\": %d,\n", total_queries);
            fprintf(jf, "    \"terms_looked_up\": %d,\n", total_queries);
            fprintf(jf, "    \"documents_scored\": %ld,\n", wl_documents_scored);
            fprintf(jf, "    \"results_collected\": %ld\n", wl_results_collected);
            fprintf(jf, "  },\n");
            fprintf(jf, "  \"allocation\": {\n");
            fprintf(jf, "    \"total_allocs\": %ld,\n", alloc_count);
            fprintf(jf, "    \"total_bytes\": %ld,\n", alloc_bytes);
            fprintf(jf, "    \"total_frees\": %ld,\n", free_count);
            fprintf(jf, "    \"size_distribution\": {\n");
            fprintf(jf, "      \"0-16\": %ld,\n", alloc_by_bucket[0]);
            fprintf(jf, "      \"17-64\": %ld,\n", alloc_by_bucket[1] + alloc_by_bucket[2]);
            fprintf(jf, "      \"65-256\": %ld,\n", alloc_by_bucket[3] + alloc_by_bucket[4]);
            fprintf(jf, "      \"257+\": %ld\n", alloc_by_bucket[5] + alloc_by_bucket[6] + alloc_by_bucket[7]);
            fprintf(jf, "    }\n");
            fprintf(jf, "  }\n");
            fprintf(jf, "}\n");
            fclose(jf);
        }
    }

    return 0;
}
