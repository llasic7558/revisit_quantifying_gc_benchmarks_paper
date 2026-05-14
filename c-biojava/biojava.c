#include "biojava.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *preset_to_path(const char *size) {
    if (strcmp(size, "small")   == 0) return "data/PF00104_small.fasta";
    if (strcmp(size, "default") == 0) return "data/human_assoc_gold_strains_gg16S_aligned.fasta";
    if (strcmp(size, "large")   == 0) return "data/slice_28f_519R_gg_norm_tax.fasta";
    return NULL;
}

static void usage(const char *prog) {
    fprintf(stderr, "Usage: %s (-s small|default|large | -i <fasta>) [options]\n", prog);
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  -o <path>        Output CSV path (default: scratch/biojava.out)\n");
    fprintf(stderr, "  -n <N>           Iterations (default: 1)\n");
    fprintf(stderr, "  --alloc-stats    Print malloc stats at shutdown\n");
    fprintf(stderr, "\nRun 'make setup-data' first.\n");
}

int main(int argc, char **argv) {
    const char *input = NULL;
    const char *out_path = "scratch/biojava.out";
    int iterations = 1;
    int alloc_stats = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            input = preset_to_path(argv[++i]);
            if (!input) { fprintf(stderr, "bad size: %s\n", argv[i]); return 2; }
        } else if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) {
            input = argv[++i];
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) {
            iterations = atoi(argv[++i]);
            if (iterations < 1) iterations = 1;
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            alloc_stats = 1;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "unknown arg: %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }

    if (!input) { usage(argv[0]); return 2; }

    track_allocs = alloc_stats;

    for (int iter = 0; iter < iterations; iter++) {
        FILE *out = fopen(out_path, "w");
        if (!out) { perror(out_path); return 1; }
        format_csv_header(out);

        FastaReader *r = fasta_open(input);
        if (!r) { perror(input); return 1; }

        ProteinSeq s; protein_seq_init(&s);
        PropertyRow row;

        int n = 0;
        int rc;
        while ((rc = fasta_read_next(r, &s)) == 0) {
            n++;
            row.name = s.name;
            compute_all(&s, &row);
            format_csv_row(&row, out);
            format_progress(n, stdout);
        }
        fputc('\n', stdout);

        protein_seq_free(&s);
        fasta_close(r);
        fclose(out);
    }

    if (alloc_stats) {
        fprintf(stderr, "alloc_count=%ld alloc_bytes=%ld free_count=%ld\n",
                alloc_count, alloc_bytes, free_count);
        static const char *labels[8] = { "0-16", "17-32", "33-64", "65-128",
                                         "129-256", "257-512", "513-1024", "1025+" };
        for (int i = 0; i < 8; i++)
            fprintf(stderr, "  bucket %s: %ld\n", labels[i], alloc_by_bucket[i]);
    }

    return 0;
}
