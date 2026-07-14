#include "luindex.h"
#include "std_analyzer.h"
#include "token_stream.h"
#include <time.h>
#include <stdint.h>
#include <errno.h>

#define INDEX_BUCKETS 65536

/* ── Allocation tracking ─────────────────────────────────────────── */

/* Globals defined in alloc_track.c */
#define NUM_SIZE_BUCKETS 8
static const char *bucket_labels[NUM_SIZE_BUCKETS] = {
    "0-16", "17-32", "33-64", "65-128", "129-256", "257-512", "513-1024", "1025+"
};

static void usage(const char *prog)
{
    fprintf(stderr, "Usage: %s (-s <size> | --linedoc <file> [<file2> ...]) [options]\n", prog);
    fprintf(stderr, "\nInput (choose one):\n");
    fprintf(stderr, "  -s <size>          Use DaCapo preset: small, default, large\n");
    fprintf(stderr, "  --linedoc <files>  Specify input files manually\n");
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -n <N>             Number of iterations (default: 1)\n");
    fprintf(stderr, "  --output <dir>     Output directory for index (default: index)\n");
    fprintf(stderr, "  --dump-terms <f>   Dump sorted terms to TSV file for validation\n");
    fprintf(stderr, "  --alloc-stats      Print malloc/free allocation statistics\n");
    fprintf(stderr, "\nRun 'make setup-data' first to copy DaCapo data files.\n");
}

static uint64_t fnv1a_file_hash(const char *path, long *out_size)
{
    FILE *f = fopen(path, "rb");
    uint64_t h = 14695981039346656037ULL;
    unsigned char buf[8192];
    long total = 0;

    if (!f) {
        if (out_size) *out_size = -1;
        return 0;
    }

    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n > 0) {
            total += (long)n;
            for (size_t i = 0; i < n; i++) {
                h ^= (uint64_t)buf[i];
                h *= 1099511628211ULL;
            }
        }
        if (n < sizeof(buf)) {
            if (ferror(f)) {
                fclose(f);
                if (out_size) *out_size = -1;
                return 0;
            }
            break;
        }
    }

    fclose(f);
    if (out_size) *out_size = total;
    return h;
}

static void write_json_string(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            fputc('\\', f);
            fputc(c, f);
        } else if (c == '\n') {
            fputs("\\n", f);
        } else if (c == '\r') {
            fputs("\\r", f);
        } else if (c == '\t') {
            fputs("\\t", f);
        } else if (c < 0x20) {
            fprintf(f, "\\u%04x", c);
        } else {
            fputc(c, f);
        }
    }
    fputc('"', f);
}

static void write_index_metadata(const char *output_dir, const char *size_name,
                                 const char **input_files, int num_inputs,
                                 int total_docs, int num_terms)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/index.meta.json", output_dir);
    FILE *f = fopen(path, "w");
    if (!f) {
        fprintf(stderr, "WARNING: cannot write %s: %s\n", path, strerror(errno));
        return;
    }

    fprintf(f, "{\n");
    fprintf(f, "  \"format\": \"c-luindex-index-v1\",\n");
    fprintf(f, "  \"benchmark\": \"luindex\",\n");
    fprintf(f, "  \"lucene_version\": \"9.7.0\",\n");
    fprintf(f, "  \"analyzer\": \"StandardAnalyzer\",\n");
    fprintf(f, "  \"size\": ");
    write_json_string(f, size_name ? size_name : "custom");
    fprintf(f, ",\n");
    fprintf(f, "  \"num_docs\": %d,\n", total_docs);
    fprintf(f, "  \"num_terms\": %d,\n", num_terms);
    fprintf(f, "  \"inputs\": [\n");
    for (int i = 0; i < num_inputs; i++) {
        long bytes = 0;
        uint64_t hash = fnv1a_file_hash(input_files[i], &bytes);
        fprintf(f, "    {\"path\": ");
        write_json_string(f, input_files[i]);
        fprintf(f, ", \"bytes\": %ld, \"fnv1a64\": \"%016llx\"}%s\n",
                bytes, (unsigned long long)hash,
                i + 1 == num_inputs ? "" : ",");
    }
    fprintf(f, "  ]\n");
    fprintf(f, "}\n");
    fclose(f);
    printf("Wrote index metadata -> %s\n", path);
}

int main(int argc, char **argv)
{
    const char *output_dir = "index";
    const char *dump_terms_path = NULL;
    const char *workload_stats_path = NULL;
    const char *input_files[64];
    int num_inputs = 0;
    const char *size_name = NULL;
    int num_iterations = 1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "-s") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "ERROR: -s requires a size (small, default, large)\n");
                return 1;
            }
            size_name = argv[i];
        } else if (strcmp(argv[i], "-n") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "ERROR: -n requires a number\n");
                return 1;
            }
            num_iterations = atoi(argv[i]);
            if (num_iterations < 1) {
                fprintf(stderr, "ERROR: -n must be >= 1\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--linedoc") == 0) {
            i++;
            while (i < argc && argv[i][0] != '-') {
                if (num_inputs >= 64) {
                    fprintf(stderr, "ERROR: too many input files (max 64)\n");
                    return 1;
                }
                input_files[num_inputs++] = argv[i++];
            }
            i--;
        } else if (strcmp(argv[i], "--output") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "ERROR: --output requires a directory path\n");
                return 1;
            }
            output_dir = argv[i];
        } else if (strcmp(argv[i], "--dump-terms") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "ERROR: --dump-terms requires a file path\n");
                return 1;
            }
            dump_terms_path = argv[i];
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            track_allocs = 1;
        } else if (strcmp(argv[i], "--workload-stats") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "ERROR: --workload-stats requires a file path\n");
                return 1;
            }
            workload_stats_path = argv[i];
            track_allocs = 1;
        } else {
            fprintf(stderr, "ERROR: unknown argument '%s'\n", argv[i]);
            usage(argv[0]);
            return 1;
        }
    }

    /* Resolve -s preset to file list */
    if (size_name && num_inputs > 0) {
        fprintf(stderr, "ERROR: -s and --linedoc are mutually exclusive\n");
        return 1;
    }

    if (size_name) {
        if (strcmp(size_name, "small") == 0) {
            input_files[0] = "data/enwiki-anarchism-abydos.md";
            num_inputs = 1;
        } else if (strcmp(size_name, "default") == 0) {
            input_files[0] = "data/enwiki-anarchism-abydos.md";
            input_files[1] = "data/enwiki-abydos-copleston.md";
            num_inputs = 2;
        } else if (strcmp(size_name, "large") == 0) {
            input_files[0] = "data/enwiki-1.txt";
            input_files[1] = "data/enwiki-2.txt";
            num_inputs = 2;
        } else {
            fprintf(stderr, "ERROR: unknown size '%s' (use small, default, large)\n", size_name);
            return 1;
        }

        /* Check files exist */
        for (int f = 0; f < num_inputs; f++) {
            FILE *check = fopen(input_files[f], "r");
            if (!check) {
                fprintf(stderr, "ERROR: data file not found: %s\n", input_files[f]);
                fprintf(stderr, "  Run 'make setup-data' to copy DaCapo data files.\n");
                return 1;
            }
            fclose(check);
        }
    }

    if (num_inputs == 0) {
        fprintf(stderr, "ERROR: no input files specified (use -s or --linedoc)\n");
        usage(argv[0]);
        return 1;
    }

    const char *display_name = size_name ? size_name : "custom";
    printf("===== C luindex %s starting =====\n", display_name);

    struct timespec t_total_start, t_total_end;
    clock_gettime(CLOCK_MONOTONIC, &t_total_start);

    int last_iter_docs = 0;
    int last_iter_terms = 0;

    StandardAnalyzer *analyzer = std_analyzer_new();

    for (int iter = 0; iter < num_iterations; iter++) {
        struct timespec t_start, t_end;
        clock_gettime(CLOCK_MONOTONIC, &t_start);

        InvertedIndex *idx = index_create(INDEX_BUCKETS);
        int total_docs = 0;
        long input_bytes = 0;
        int doc_token_capacity = 4096;
        int *doc_token_counts = calloc(doc_token_capacity, sizeof(int));

        for (int f = 0; f < num_inputs; f++) {
            FILE *fp = fopen(input_files[f], "r");
            if (!fp) {
                fprintf(stderr, "ERROR: cannot open '%s'\n", input_files[f]);
                return 1;
            }

            char *line = NULL;
            size_t line_cap = 0;
            ssize_t line_len;

            while ((line_len = getline(&line, &line_cap, fp)) > 0) {
                input_bytes += line_len;
                Document *doc = parse_linedoc_line(line, total_docs);
                if (!doc) continue;

                TokenStream *ts = std_analyzer_token_stream(
                    analyzer, doc->body, (int32_t)strlen(doc->body));
                ts->reset(ts);
                int tok_count = index_add_document_stream(idx, doc->doc_id, ts);
                ts->end(ts);
                ts->close(ts);

                /* Track doc token count for norm encoding */
                if (total_docs >= doc_token_capacity) {
                    int old_cap = doc_token_capacity;
                    doc_token_capacity *= 2;
                    doc_token_counts = realloc(doc_token_counts,
                                              doc_token_capacity * sizeof(int));
                    memset(doc_token_counts + old_cap, 0,
                           (doc_token_capacity - old_cap) * sizeof(int));
                }
                doc_token_counts[total_docs] = tok_count;

                total_docs++;

                document_free(doc);
            }

            free(line);
            fclose(fp);
        }

        int num_terms = index_num_terms(idx);

        /* Write index (only on last iteration to avoid I/O noise) */
        if (iter == num_iterations - 1) {
            index_write(idx, output_dir, total_docs, doc_token_counts);
            write_index_metadata(output_dir, size_name, input_files, num_inputs,
                                 total_docs, num_terms);
            if (dump_terms_path) {
                index_dump_terms(idx, dump_terms_path);
            }
        }

        index_free(idx);
        free(doc_token_counts);

        clock_gettime(CLOCK_MONOTONIC, &t_end);
        double iter_elapsed = (double)(t_end.tv_sec - t_start.tv_sec) +
                              (double)(t_end.tv_nsec - t_start.tv_nsec) / 1e9;

        printf("Iteration %d/%d: %d documents, %d terms, %.3fs\n",
               iter + 1, num_iterations, total_docs, num_terms, iter_elapsed);

        last_iter_docs = total_docs;
        last_iter_terms = num_terms;
        /* Save input_bytes from last iteration for workload stats */
        if (iter == num_iterations - 1 && workload_stats_path) {
            FILE *jf = fopen(workload_stats_path, "w");
            if (jf) {
                fprintf(jf, "{\n");
                fprintf(jf, "  \"benchmark\": \"luindex\",\n");
                fprintf(jf, "  \"language\": \"c\",\n");
                fprintf(jf, "  \"counters\": {\n");
                fprintf(jf, "    \"documents_parsed\": %d,\n", total_docs);
                fprintf(jf, "    \"tokens_generated\": %ld,\n", wl_tokens_generated);
                fprintf(jf, "    \"unique_terms\": %d,\n", num_terms);
                fprintf(jf, "    \"posting_entries\": %ld,\n", wl_posting_entries);
                fprintf(jf, "    \"input_bytes_read\": %ld\n", input_bytes);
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
    }

    clock_gettime(CLOCK_MONOTONIC, &t_total_end);
    double total_elapsed = (double)(t_total_end.tv_sec - t_total_start.tv_sec) +
                           (double)(t_total_end.tv_nsec - t_total_start.tv_nsec) / 1e9;
    long total_msec = (long)(total_elapsed * 1000);

    printf("===== C luindex %s PASSED in %ld msec =====\n", display_name, total_msec);

    printf("\nSummary:\n");
    printf("  Size:         %s\n", display_name);
    printf("  Iterations:   %d\n", num_iterations);
    printf("  Documents:    %d (per iteration)\n", last_iter_docs);
    printf("  Unique terms: %d\n", last_iter_terms);
    printf("  Total time:   %.3f seconds\n", total_elapsed);
    if (num_iterations > 1)
        printf("  Average:      %.3f seconds/iteration\n", total_elapsed / num_iterations);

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

    std_analyzer_free(analyzer);
    return 0;
}
