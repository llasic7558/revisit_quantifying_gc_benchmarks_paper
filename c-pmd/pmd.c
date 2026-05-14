#define _POSIX_C_SOURCE 200809L

#include "pmd.h"

#include <errno.h>
#include <time.h>

static void usage(FILE *fp)
{
    fprintf(fp,
        "Usage: pmd -d <dir> [-t N] -f text -language java [-shortnames]\n"
        "           [-failOnViolation false] -rulesets <rules> -r <report>\n"
        "       pmd -s {small|default|large} [-t N] [-n N] [--alloc-stats]\n");
}

static const char *preset_dir(const char *size)
{
    if (strcmp(size, "small") == 0)
        return "../dacapo-23.11-MR2-chopin/dat/pmd/pmd-core/src/main/java/net/sourceforge/pmd/cli";
    if (strcmp(size, "default") == 0)
        return "../dacapo-23.11-MR2-chopin/dat/pmd/pmd-core";
    if (strcmp(size, "large") == 0)
        return "../dacapo-23.11-MR2-chopin/dat/pmd/eclipse";
    return NULL;
}

static const char *preset_rules(const char *size)
{
    if (strcmp(size, "small") == 0)
        return "java-comments";
    return "java-basic,java-braces,java-clone,java-codesize,java-comments,java-controversial,java-design,java-empty,java-finalizers,java-imports,java-naming,java-optimizations";
}

static int parse_args(int argc, char **argv, PmdOptions *opts,
                      int *iters, const char **size_name)
{
    int i;
    memset(opts, 0, sizeof(*opts));
    opts->threads = 1;
    opts->shortnames = 1;
    opts->fail_on_violation = 0;
    opts->write_report = 1;
    *iters = 1;
    *size_name = NULL;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
            opts->input_dir = argv[++i];
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            opts->threads = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            const char *fmt = argv[++i];
            if (strcmp(fmt, "text") != 0) {
                fprintf(stderr, "Only text format is supported\n");
                return 0;
            }
        } else if (strcmp(argv[i], "-language") == 0 && i + 1 < argc) {
            const char *lang = argv[++i];
            if (strcmp(lang, "java") != 0) {
                fprintf(stderr, "Only Java language is supported\n");
                return 0;
            }
        } else if (strcmp(argv[i], "-shortnames") == 0) {
            opts->shortnames = 1;
        } else if (strcmp(argv[i], "-failOnViolation") == 0 && i + 1 < argc) {
            opts->fail_on_violation = strcmp(argv[++i], "false") != 0;
        } else if (strcmp(argv[i], "-rulesets") == 0 && i + 1 < argc) {
            opts->rulesets = argv[++i];
        } else if (strcmp(argv[i], "-r") == 0 && i + 1 < argc) {
            opts->report_path = argv[++i];
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            *size_name = argv[++i];
        } else if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) {
            *iters = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            track_allocs = 1;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(stdout);
            exit(0);
        } else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            return 0;
        }
    }

    if (*size_name) {
        opts->input_dir = preset_dir(*size_name);
        opts->rulesets = preset_rules(*size_name);
        opts->report_path = "pmd-report.txt";
    }

    if (opts->threads != 1) {
        fprintf(stderr, "Multithreading is not implemented for c-pmd yet (requested -t %d)\n",
                opts->threads);
        return 0;
    }

    if (!opts->input_dir || !opts->rulesets || !opts->report_path) {
        usage(stderr);
        return 0;
    }
    return 1;
}

static void print_alloc_stats(void)
{
    static const char *labels[] = {"0-16", "17-32", "33-64", "65-128",
                                   "129-256", "257-512", "513-1024", "1025+"};
    int i;
    printf("Allocation stats:\n");
    printf("  alloc_count=%ld\n", alloc_count);
    printf("  alloc_bytes=%ld\n", alloc_bytes);
    printf("  free_count=%ld\n", free_count);
    for (i = 0; i < 8; i++)
        printf("  bucket[%s]=%ld\n", labels[i], alloc_by_bucket[i]);
}

int main(int argc, char **argv)
{
    PmdOptions opts;
    FileList files;
    ViolationList violations;
    const char *size_name;
    int iters, iter;
    long start_ms, end_ms;

    struct timespec ts;
    if (!parse_args(argc, argv, &opts, &iters, &size_name))
        return 2;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    start_ms = ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;

    for (iter = 0; iter < iters; iter++) {
        if (!scan_java_files(opts.input_dir, &files)) {
            fprintf(stderr, "Failed to scan %s\n", opts.input_dir);
            return 1;
        }
        if (!run_rules(&files, &opts, &violations)) {
            fprintf(stderr, "Rule evaluation failed\n");
            file_list_free(&files);
            return 1;
        }
        violations_sort(&violations);
        if (iter == iters - 1 && opts.write_report && !write_text_report(opts.report_path, &violations)) {
            fprintf(stderr, "Failed to write report %s: %s\n", opts.report_path, strerror(errno));
            violations_free(&violations);
            file_list_free(&files);
            return 1;
        }
        violations_free(&violations);
        file_list_free(&files);
    }

    clock_gettime(CLOCK_MONOTONIC, &ts);
    end_ms = ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;

    printf("PMD files=%ld comments=%ld violations=%ld\n",
           wl_files_scanned, wl_comments_extracted, wl_violations_reported);
    printf("PASSED in %ld msec\n", end_ms - start_ms);
    if (track_allocs)
        print_alloc_stats();
    return 0;
}
