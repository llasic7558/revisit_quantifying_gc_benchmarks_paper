/*
 * c-zxing main program.
 * Recursively scans directories for images, decodes barcodes, reports results.
 * Matches DaCapo ZXing benchmark behavior.
 */
#include "zxing.h"
#include <dirent.h>
#include <sys/stat.h>
#include <pthread.h>
#include <time.h>
#include <stdatomic.h>
#include <strings.h>

/* ── File collection ─────────────────────────────────────────────── */

typedef struct {
    char **paths;
    int count;
    int capacity;
} FileList;

static void filelist_add(FileList *fl, const char *path) {
    if (fl->count >= fl->capacity) {
        fl->capacity = fl->capacity ? fl->capacity * 2 : 256;
        fl->paths = (char **)realloc(fl->paths, fl->capacity * sizeof(char *));
    }
    fl->paths[fl->count++] = strdup(path);
}

static int cmp_str(const void *a, const void *b) {
    return strcmp(*(const char **)a, *(const char **)b);
}

static bool is_image_ext(const char *name) {
    const char *ext = strrchr(name, '.');
    if (!ext) return false;
    return strcasecmp(ext, ".jpg") == 0 || strcasecmp(ext, ".jpeg") == 0 ||
           strcasecmp(ext, ".png") == 0 || strcasecmp(ext, ".gif") == 0 ||
           strcasecmp(ext, ".bmp") == 0;
}

static void collect_images(const char *dir, FileList *fl) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char path[4096];
        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);
        struct stat st;
        if (stat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            collect_images(path, fl);
        } else if (S_ISREG(st.st_mode) && is_image_ext(ent->d_name)) {
            filelist_add(fl, path);
        }
    }
    closedir(d);
}

/* ── Threading ───────────────────────────────────────────────────── */

typedef struct {
    FileList *files;
    DecodeHints hints;
    bool dump_results;
} WorkerCtx;

static atomic_int file_cursor;
static atomic_int success_count;

static long counter_load(const _Atomic long *value) {
    return atomic_load_explicit(value, memory_order_relaxed);
}

/* Sort a multi-result list by (format, text) for a stable form that matches the
 * Java oracle's `rowsForFile.sort(comparing(format).thenComparing(text))`. */
static int cmp_result_fmt_text(const void *a, const void *b) {
    const DecodeResult *ra = *(const DecodeResult * const *)a;
    const DecodeResult *rb = *(const DecodeResult * const *)b;
    int c = strcmp(format_name(ra->format), format_name(rb->format));
    return c ? c : strcmp(ra->text, rb->text);
}

static void *decode_worker(void *arg) {
    WorkerCtx *ctx = (WorkerCtx *)arg;
    int idx;
    while ((idx = atomic_fetch_add(&file_cursor, 1)) < ctx->files->count) {
        const char *path = ctx->files->paths[idx];
        atomic_fetch_add_explicit(&wl_images_processed, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&wl_decode_attempts, 1, memory_order_relaxed);

        LuminanceSource *src = image_load(path);
        if (!src) continue;

        DecodeResultList *rl = multi_format_decode_multiple(src, &ctx->hints);
        image_free(src);

        if (rl && rl->count > 0) {
            /* Count one decoded file regardless of barcode count (matches Java's
             * GenericMultipleBarcodeReader-based "decoded N files" summary). */
            atomic_fetch_add(&success_count, 1);
            atomic_fetch_add_explicit(&wl_decode_successes, 1, memory_order_relaxed);

            if (ctx->dump_results) {
                /* Write decoded text next to the image file (dev aid, not
                 * digest-validated): emit each barcode's text on its own line,
                 * sorted by (format, text) for determinism. */
                qsort(rl->items, rl->count, sizeof(DecodeResult *), cmp_result_fmt_text);
                char txt_path[4096];
                snprintf(txt_path, sizeof(txt_path), "%s", path);
                char *dot = strrchr(txt_path, '.');
                if (dot) strcpy(dot, ".txt");
                else strcat(txt_path, ".txt");
                FILE *f = fopen(txt_path, "wb");
                if (f) {
                    for (int k = 0; k < rl->count; k++) {
                        if (k) fputc('\n', f);
                        fwrite(rl->items[k]->text, 1, strlen(rl->items[k]->text), f);
                    }
                    fclose(f);
                }
            }
        }
        decode_result_list_free(rl);
    }
    return NULL;
}

/* ── Oracle TSV emission ─────────────────────────────────────────── */

/* Escape special characters for TSV text field: \t, \n, \r, \\ */
static void write_escaped(FILE *f, const char *s) {
    for (const char *p = s; *p; p++) {
        switch (*p) {
            case '\\': fputs("\\\\", f); break;
            case '\t': fputs("\\t", f); break;
            case '\n': fputs("\\n", f); break;
            case '\r': fputs("\\r", f); break;
            default:   fputc((unsigned char)*p, f);
        }
    }
}

/* Return path relative to data_root (both absolute or both relative).
 * If path doesn't start with data_root, returns path unchanged. */
static const char *relativize(const char *path, const char *data_root) {
    size_t rlen = strlen(data_root);
    if (rlen > 0 && strncmp(path, data_root, rlen) == 0) {
        const char *rest = path + rlen;
        if (*rest == '/') rest++;
        return rest;
    }
    return path;
}

/* ── Main ────────────────────────────────────────────────────────── */

static void print_usage(void) {
    fprintf(stderr,
        "Usage: zxing [options]\n"
        "\n"
        "Preset mode:\n"
        "  -s <size>            small | default\n"
        "\n"
        "Manual mode:\n"
        "  --input <dir>        Input directory to scan recursively\n"
        "\n"
        "Options:\n"
        "  -n <N>               Iterations (default: 1)\n"
        "  -t <N>               Threads (default: 1)\n"
        "  --try-harder         Enable thorough scanning\n"
        "  --dump-results       Write decoded text to .txt files\n"
        "  --alloc-stats        Print allocation statistics\n"
        "  --workload-stats <p> Write JSON workload stats to file\n"
        "  --emit-oracle-tsv <p> Emit per-image decode results as TSV (forces -t 1)\n"
    );
}

int main(int argc, char **argv) {
    const char *size = NULL;
    const char *input_dir = NULL;
    int iterations = 1, num_threads = 1;
    bool try_harder = false, dump_results = false;
    bool alloc_stats = false;
    const char *workload_stats_path = NULL;
    const char *oracle_tsv_path = NULL;
    const char *data_root = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) size = argv[++i];
        else if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) input_dir = argv[++i];
        else if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) iterations = atoi(argv[++i]);
        else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) num_threads = atoi(argv[++i]);
        else if (strcmp(argv[i], "--try-harder") == 0) try_harder = true;
        else if (strcmp(argv[i], "--dump-results") == 0) dump_results = true;
        else if (strcmp(argv[i], "--alloc-stats") == 0) alloc_stats = true;
        else if (strcmp(argv[i], "--workload-stats") == 0 && i + 1 < argc)
            workload_stats_path = argv[++i];
        else if (strcmp(argv[i], "--emit-oracle-tsv") == 0 && i + 1 < argc)
            oracle_tsv_path = argv[++i];
        else if (strcmp(argv[i], "--dump-luminance") == 0 && i + 2 < argc) {
            const char *img = argv[++i];
            const char *out = argv[++i];
            LuminanceSource *src = image_load(img);
            if (!src) { fprintf(stderr, "load failed: %s\n", img); return 1; }
            FILE *f = fopen(out, "wb");
            if (!f) { perror(out); image_free(src); return 1; }
            fprintf(f, "%d %d\n", src->width, src->height);
            for (int y = 0; y < src->height; y++) {
                for (int x = 0; x < src->width; x++) {
                    if (x > 0) fputc(' ', f);
                    fprintf(f, "%d", src->data[y * src->width + x]);
                }
                fputc('\n', f);
            }
            fclose(f); image_free(src);
            return 0;
        }
        else if (strcmp(argv[i], "--dump-binarizer") == 0 && i + 2 < argc) {
            const char *img = argv[++i];
            const char *out = argv[++i];
            LuminanceSource *src = image_load(img);
            if (!src) { fprintf(stderr, "load failed: %s\n", img); return 1; }
            BitMatrix *m = hybrid_binarize(src);
            image_free(src);
            if (!m) { fprintf(stderr, "binarize failed\n"); return 1; }
            FILE *f = fopen(out, "wb");
            if (!f) { perror(out); bm_free(m); return 1; }
            int W = m->width, H = m->height;
            fprintf(f, "%d %d\n", W, H);
            for (int y = 0; y < H; y++) {
                for (int x = 0; x < W; x++) fputc(bm_get(m, x, y) ? '1' : '0', f);
                fputc('\n', f);
            }
            fclose(f); bm_free(m);
            return 0;
        }
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage();
            return 0;
        }
    }

    /* Resolve size presets */
    if (size) {
        if (strcmp(size, "small") == 0) {
            input_dir = "../dacapo-23.11-MR2-chopin/dat/zxing/benchmark";
            try_harder = true;
        } else if (strcmp(size, "default") == 0) {
            input_dir = "../dacapo-23.11-MR2-chopin/dat/zxing";
            try_harder = true;
        } else {
            fprintf(stderr, "Unknown size: %s (use small or default)\n", size);
            return 1;
        }
        /* DaCapo data root for TSV path relativization. */
        data_root = "../dacapo-23.11-MR2-chopin/dat/zxing";
    } else {
        data_root = input_dir;
    }
    if (!input_dir) {
        print_usage();
        return 1;
    }

    if (alloc_stats || workload_stats_path)
        track_allocs = 1;

    /* Setup hints — all formats enabled */
    DecodeHints hints = { .try_harder = try_harder };
    memset(hints.formats, 1, sizeof(hints.formats));

    /* Collect images */
    FileList files = {0};
    collect_images(input_dir, &files);
    /* Sort for deterministic processing order */
    if (files.count > 0)
        qsort(files.paths, files.count, sizeof(char *), cmp_str);

    for (int iter = 0; iter < iterations; iter++) {
        atomic_store(&file_cursor, 0);
        atomic_store(&success_count, 0);

        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);

        WorkerCtx ctx = { &files, hints, dump_results };

        FILE *tsv = NULL;
        if (oracle_tsv_path) {
            tsv = fopen(oracle_tsv_path, "wb");
            if (!tsv) { perror(oracle_tsv_path); return 1; }
            fputs("path\tstatus\tformat\ttext\n", tsv);
            /* TSV mode forces single-threaded for deterministic output. */
            num_threads = 1;
        }

        if (tsv) {
            /* Single-threaded emit-oracle-tsv path: one row per image. */
            for (int i = 0; i < files.count; i++) {
                const char *path = files.paths[i];
                atomic_fetch_add_explicit(&wl_images_processed, 1, memory_order_relaxed);
                atomic_fetch_add_explicit(&wl_decode_attempts, 1, memory_order_relaxed);

                LuminanceSource *src = image_load(path);
                DecodeResultList *rl = NULL;
                if (src) {
                    rl = multi_format_decode_multiple(src, &hints);
                    image_free(src);
                }

                const char *rel = relativize(path, data_root);
                if (rl && rl->count > 0) {
                    /* One file decoded, regardless of how many barcodes it holds
                     * (matches Java's "decoded N files" count). */
                    atomic_fetch_add(&success_count, 1);
                    atomic_fetch_add_explicit(&wl_decode_successes, 1, memory_order_relaxed);
                    /* Emit one row per result, sorted by (format, text). */
                    qsort(rl->items, rl->count, sizeof(DecodeResult *), cmp_result_fmt_text);
                    for (int k = 0; k < rl->count; k++) {
                        DecodeResult *r = rl->items[k];
                        fputs(rel, tsv);
                        fputs("\tdecoded\t", tsv);
                        fputs(format_name(r->format), tsv);
                        fputc('\t', tsv);
                        write_escaped(tsv, r->text);
                        fputc('\n', tsv);
                    }
                } else {
                    fputs(rel, tsv);
                    fputs("\tnot_found\t\t\n", tsv);
                }
                decode_result_list_free(rl);
            }
            fclose(tsv);
        } else if (num_threads <= 1) {
            decode_worker(&ctx);
        } else {
            pthread_t *threads = (pthread_t *)malloc(num_threads * sizeof(pthread_t));
            for (int t = 0; t < num_threads; t++)
                pthread_create(&threads[t], NULL, decode_worker, &ctx);
            for (int t = 0; t < num_threads; t++)
                pthread_join(threads[t], NULL);
            free(threads);
        }

        clock_gettime(CLOCK_MONOTONIC, &t1);
        double elapsed = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;

        int total = files.count;
        int decoded = atomic_load(&success_count);

        /* Preset sizes with a single iteration are digest-validated against
         * DaCapo. Emit exactly the bytes that reproduce the reference digest
         * (verified in Phase 1 Task 1: a single leading and single trailing
         * LF) and nothing else on stdout. */
        bool digest_mode = (size != NULL) && (iterations == 1);
        if (digest_mode || total > 1) {
            printf("\nDecoded %d files out of %d successfully (%d%%)\n",
                   decoded, total, total > 0 ? decoded * 100 / total : 0);
        }

        if (iterations > 1)
            printf("  iteration %d: %.3f s\n", iter + 1, elapsed);
    }

    /* Allocation stats */
    if (alloc_stats) {
        long total_allocs = counter_load(&alloc_count);
        long total_frees = counter_load(&free_count);
        long total_bytes = counter_load(&alloc_bytes);
        printf("\nAllocation Statistics:\n");
        printf("  malloc calls: %ld\n", total_allocs);
        printf("  free calls:   %ld\n", total_frees);
        printf("  total bytes:  %ld (%.1f MB)\n", total_bytes, total_bytes / 1048576.0);
        printf("  Size distribution:\n");
        const char *labels[] = {"0-16", "17-32", "33-64", "65-128",
                                "129-256", "257-512", "513-1024", "1025+"};
        for (int i = 0; i < 8; i++) {
            long bucket = counter_load(&alloc_by_bucket[i]);
            if (bucket)
                printf("    %s bytes: %ld allocations\n", labels[i], bucket);
        }
    }

    /* Workload stats JSON */
    if (workload_stats_path) {
        FILE *f = fopen(workload_stats_path, "w");
        if (f) {
            long total_allocs = counter_load(&alloc_count);
            long total_bytes = counter_load(&alloc_bytes);
            long total_frees = counter_load(&free_count);
            fprintf(f, "{\n");
            fprintf(f, "  \"benchmark\": \"zxing\",\n");
            fprintf(f, "  \"language\": \"c\",\n");
            fprintf(f, "  \"counters\": {\n");
            fprintf(f, "    \"images_processed\": %ld,\n", counter_load(&wl_images_processed));
            fprintf(f, "    \"decode_attempts\": %ld,\n", counter_load(&wl_decode_attempts));
            fprintf(f, "    \"decode_successes\": %ld\n", counter_load(&wl_decode_successes));
            fprintf(f, "  },\n");
            fprintf(f, "  \"allocation\": {\n");
            fprintf(f, "    \"total_allocs\": %ld,\n", total_allocs);
            fprintf(f, "    \"total_bytes\": %ld,\n", total_bytes);
            fprintf(f, "    \"total_frees\": %ld\n", total_frees);
            fprintf(f, "  }\n");
            fprintf(f, "}\n");
            fclose(f);
        }
    }

    /* Cleanup */
    for (int i = 0; i < files.count; i++)
        free(files.paths[i]);
    free(files.paths);

    return 0;
}
