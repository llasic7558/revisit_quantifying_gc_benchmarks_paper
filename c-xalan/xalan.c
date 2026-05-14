#include "xalan.h"
#include <time.h>
#include <pthread.h>
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>

#define NUM_SIZE_BUCKETS 8
static const char *bucket_labels[NUM_SIZE_BUCKETS] = {
    "0-16", "17-32", "33-64", "65-128", "129-256", "257-512", "513-1024", "1025+"
};

static void usage(const char *prog)
{
    fprintf(stderr, "Usage: %s (-s <size> | --data <dir> -r <N>) [options]\n", prog);
    fprintf(stderr, "\nPreset mode:\n");
    fprintf(stderr, "  -s <size>          Use preset: small, default, large\n");
    fprintf(stderr, "\nManual mode:\n");
    fprintf(stderr, "  --data <dir>       Directory with XML files and .xsl stylesheet\n");
    fprintf(stderr, "  -r <N>             Number of repetitions\n");
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -n <N>             Number of benchmark iterations (default: 1)\n");
    fprintf(stderr, "  -t <N>             Number of threads (default: 1)\n");
    fprintf(stderr, "  --output <dir>     Write HTML output on final iteration\n");
    fprintf(stderr, "  --alloc-stats      Print allocation statistics (accurate with -t 1)\n");
}

static uint32_t fnv1a_hash(const char *data, size_t len)
{
    uint32_t hash = 0x811c9dc5u;
    for (size_t i = 0; i < len; i++) {
        hash ^= (uint8_t)data[i];
        hash *= 0x01000193u;
    }
    return hash;
}

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = TRACKED_MALLOC((size_t)len + 1);
    fread(buf, 1, (size_t)len, f);
    buf[len] = '\0';
    fclose(f);
    return buf;
}

typedef struct {
    char **xml_texts;     /* raw XML file contents */
    char **xml_names;     /* filenames (for output) */
    int    num_files;
    const Stylesheet *stylesheet;
    int    num_reps;
    int    thread_id;
    const char *output_dir;
    int    is_final_iter;
    uint32_t checksum;
} ThreadCtx;

static void *transform_worker(void *arg)
{
    ThreadCtx *ctx = (ThreadCtx *)arg;
    ctx->checksum = 0;

    for (int rep = 0; rep < ctx->num_reps; rep++) {
        for (int f = 0; f < ctx->num_files; f++) {
            /* Parse XML -> DOM */
            DOMNode *doc = xml_parse(ctx->xml_texts[f]);

            /* No DTD processing, so id() XPath function returns empty
             * (matches Java Xalan behavior with commented-out DOCTYPE) */

            /* Apply XSLT -> result tree */
            DOMNode *result = xsl_transform(doc, ctx->stylesheet, NULL);

            /* Serialize -> string */
            char *html = xml_serialize(result);
            wl_output_chars_written += (long)strlen(html);

            /* Hash output */
            ctx->checksum ^= fnv1a_hash(html, strlen(html));

            /* Write on final iteration, first rep only */
            if (ctx->is_final_iter && rep == 0 && ctx->output_dir) {
                char path[1024];
                snprintf(path, sizeof(path), "%s/%s.t%d.html",
                         ctx->output_dir, ctx->xml_names[f], ctx->thread_id);
                FILE *out = fopen(path, "w");
                if (out) {
                    fputs(html, out);
                    fclose(out);
                }
            }

            /* Free everything */
            TRACKED_FREE(html);
            dom_free(result);
            dom_free(doc);
        }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    const char *size_name = NULL;
    const char *data_dir = NULL;
    const char *output_dir = NULL;
    const char *workload_stats_path = NULL;
    int num_reps = 0;
    int num_iterations = 1;
    int num_threads = 1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]); return 0;
        } else if (strcmp(argv[i], "-s") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -s requires a size\n"); return 1; }
            size_name = argv[i];
        } else if (strcmp(argv[i], "--data") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: --data requires a path\n"); return 1; }
            data_dir = argv[i];
        } else if (strcmp(argv[i], "-r") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -r requires a number\n"); return 1; }
            num_reps = atoi(argv[i]);
        } else if (strcmp(argv[i], "-n") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -n requires a number\n"); return 1; }
            num_iterations = atoi(argv[i]);
        } else if (strcmp(argv[i], "-t") == 0) {
            if (++i >= argc) { fprintf(stderr, "ERROR: -t requires a number\n"); return 1; }
            num_threads = atoi(argv[i]);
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

    /* Resolve presets */
    if (size_name) {
        if (data_dir) {
            fprintf(stderr, "ERROR: -s and --data are mutually exclusive\n");
            return 1;
        }
        data_dir = "data";
        if (strcmp(size_name, "small") == 0)        num_reps = 2;
        else if (strcmp(size_name, "default") == 0)  num_reps = 512;
        else if (strcmp(size_name, "large") == 0)    num_reps = 8192;
        else { fprintf(stderr, "ERROR: unknown size '%s'\n", size_name); return 1; }
    }
    if (!data_dir || num_reps <= 0) {
        fprintf(stderr, "ERROR: specify -s <size> or --data + -r\n");
        usage(argv[0]); return 1;
    }

    const char *display_name = size_name ? size_name : "custom";
    printf("===== C xalan %s starting =====\n", display_name);
    printf("  Reps: %d, Threads: %d, Iterations: %d\n",
           num_reps, num_threads, num_iterations);

    /* Load XSL stylesheet */
    char xsl_path[1024];
    snprintf(xsl_path, sizeof(xsl_path), "%s/xmlspec.xsl", data_dir);
    char *xsl_text = read_file(xsl_path);
    if (!xsl_text) {
        fprintf(stderr, "ERROR: cannot read %s\n", xsl_path);
        return 1;
    }
    printf("Parsing stylesheet...\n");
    Stylesheet *ss = xsl_parse(xsl_text);
    TRACKED_FREE(xsl_text);
    printf("  %d templates\n", ss->num_templates);

    /* Load XML files */
    char **xml_texts = NULL;
    char **xml_names = NULL;
    int num_files = 0;
    int file_cap = 0;

    DIR *d = opendir(data_dir);
    if (!d) {
        fprintf(stderr, "ERROR: cannot open %s: %s\n", data_dir, strerror(errno));
        return 1;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        size_t nlen = strlen(ent->d_name);
        if (nlen > 4 && strcmp(ent->d_name + nlen - 4, ".xml") == 0 &&
            strcmp(ent->d_name, "index.xml") != 0) {
            /* Skip index.xml -- it's a wrapper doc with entity includes */
            char path[1024];
            snprintf(path, sizeof(path), "%s/%s", data_dir, ent->d_name);
            char *text = read_file(path);
            if (!text) continue;
            if (num_files == file_cap) {
                file_cap = file_cap == 0 ? 32 : file_cap * 2;
                xml_texts = realloc(xml_texts, (size_t)file_cap * sizeof(char *));
                xml_names = realloc(xml_names, (size_t)file_cap * sizeof(char *));
            }
            xml_texts[num_files] = text;
            /* Strip .xml extension for output name */
            char *name = TRACKED_STRDUP(ent->d_name);
            name[nlen - 4] = '\0';
            xml_names[num_files] = name;
            num_files++;
        }
    }
    closedir(d);

    /* Sort filenames for deterministic order */
    for (int i = 0; i < num_files - 1; i++)
        for (int j = i + 1; j < num_files; j++)
            if (strcmp(xml_names[i], xml_names[j]) > 0) {
                char *tmp = xml_texts[i]; xml_texts[i] = xml_texts[j]; xml_texts[j] = tmp;
                tmp = xml_names[i]; xml_names[i] = xml_names[j]; xml_names[j] = tmp;
            }

    printf("  Loaded %d XML files\n", num_files);

    if (output_dir) mkdir(output_dir, 0755);

    struct timespec t_total_start, t_total_end;
    clock_gettime(CLOCK_MONOTONIC, &t_total_start);

    for (int iter = 0; iter < num_iterations; iter++) {
        struct timespec t_start, t_end;
        clock_gettime(CLOCK_MONOTONIC, &t_start);

        int is_final = (iter == num_iterations - 1);

        if (num_threads == 1) {
            ThreadCtx ctx = {
                .xml_texts = xml_texts, .xml_names = xml_names,
                .num_files = num_files, .stylesheet = ss,
                .num_reps = num_reps, .thread_id = 0,
                .output_dir = output_dir, .is_final_iter = is_final,
                .checksum = 0
            };
            transform_worker(&ctx);

            clock_gettime(CLOCK_MONOTONIC, &t_end);
            double elapsed = (double)(t_end.tv_sec - t_start.tv_sec) +
                              (double)(t_end.tv_nsec - t_start.tv_nsec) / 1e9;
            printf("Iteration %d/%d: %.3fs [checksum: %08x]\n",
                   iter + 1, num_iterations, elapsed, ctx.checksum);
        } else {
            pthread_t *threads = malloc((size_t)num_threads * sizeof(pthread_t));
            ThreadCtx *ctxs = malloc((size_t)num_threads * sizeof(ThreadCtx));

            int reps_per = num_reps / num_threads;
            int remainder = num_reps % num_threads;

            for (int t = 0; t < num_threads; t++) {
                int r = reps_per + (t < remainder ? 1 : 0);
                ctxs[t] = (ThreadCtx){
                    .xml_texts = xml_texts, .xml_names = xml_names,
                    .num_files = num_files, .stylesheet = ss,
                    .num_reps = r, .thread_id = t,
                    .output_dir = output_dir, .is_final_iter = is_final,
                    .checksum = 0
                };
                pthread_create(&threads[t], NULL, transform_worker, &ctxs[t]);
            }

            uint32_t combined = 0;
            for (int t = 0; t < num_threads; t++) {
                pthread_join(threads[t], NULL);
                combined ^= ctxs[t].checksum;
            }

            clock_gettime(CLOCK_MONOTONIC, &t_end);
            double elapsed = (double)(t_end.tv_sec - t_start.tv_sec) +
                              (double)(t_end.tv_nsec - t_start.tv_nsec) / 1e9;
            printf("Iteration %d/%d: %.3fs [checksum: %08x]\n",
                   iter + 1, num_iterations, elapsed, combined);

            free(threads);
            free(ctxs);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &t_total_end);
    double total_elapsed = (double)(t_total_end.tv_sec - t_total_start.tv_sec) +
                           (double)(t_total_end.tv_nsec - t_total_start.tv_nsec) / 1e9;
    long total_msec = (long)(total_elapsed * 1000);

    printf("===== C xalan %s PASSED in %ld msec =====\n", display_name, total_msec);

    printf("\nSummary:\n");
    printf("  Size:       %s\n", display_name);
    printf("  Iterations: %d\n", num_iterations);
    printf("  Threads:    %d\n", num_threads);
    printf("  Reps:       %d\n", num_reps);
    printf("  XML files:  %d\n", num_files);
    printf("  Transforms: %d\n", num_reps * num_files);
    printf("  Templates:  %d\n", ss->num_templates);
    printf("  Total time: %.3f seconds\n", total_elapsed);
    if (num_iterations > 1)
        printf("  Average:    %.3f seconds/iteration\n", total_elapsed / num_iterations);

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
        int total_transforms = num_reps * num_files;
        FILE *jf = fopen(workload_stats_path, "w");
        if (jf) {
            fprintf(jf, "{\n");
            fprintf(jf, "  \"benchmark\": \"xalan\",\n");
            fprintf(jf, "  \"language\": \"c\",\n");
            fprintf(jf, "  \"counters\": {\n");
            fprintf(jf, "    \"transforms_executed\": %d,\n", total_transforms);
            fprintf(jf, "    \"xml_nodes_visited\": %ld,\n", wl_xml_nodes_visited);
            fprintf(jf, "    \"templates_matched\": %ld,\n", wl_templates_matched);
            fprintf(jf, "    \"output_chars_written\": %ld\n", wl_output_chars_written);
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

    /* Cleanup */
    for (int i = 0; i < num_files; i++) {
        TRACKED_FREE(xml_texts[i]);
        TRACKED_FREE(xml_names[i]);
    }
    free(xml_texts);
    free(xml_names);
    xsl_free(ss);

    return 0;
}
