#include "biojava.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures = 0;

static void check_clean(const char *in, const char *expected, const char *label) {
    char buf[256];
    strncpy(buf, in, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    size_t len = strlen(buf);
    fasta_clean_sequence(buf, &len);
    buf[len] = 0;
    if (strcmp(buf, expected) != 0) {
        fprintf(stderr, "FAIL [%s]: \"%s\" -> \"%s\" (expected \"%s\")\n",
                label, in, buf, expected);
        failures++;
    }
}

int main(void) {
    check_clean("ACDEFGHIK", "ACDEFGHIK", "basic canonical");
    check_clean("AC-DE.FG", "AC-DE-FG", "gap kept; '.' replaced with '-'");
    check_clean("A C\tD\nE\r F", "ACDEF", "whitespace stripped");
    check_clean("acdefg", "ACDEFG", "lowercase folded");
    check_clean("ACGT", "ACGT", "ACGT-as-AA (16S quirk)");
    check_clean("AC.GT-", "AC-GT-", "16S + '.' replaced with '-'");
    check_clean("MKFL\nVLLF\r\nNILCLFPVLA",
                "MKFLVLLFNILCLFPVLA", "multi-line whitespace stripped");

    /* Whitespace-only collapses to length 0 */
    {
        char ws[16] = "   \t\n\r ";
        size_t wl = strlen(ws);
        fasta_clean_sequence(ws, &wl);
        if (wl != 0) { fprintf(stderr, "FAIL [whitespace-only]: length %zu\n", wl); failures++; }
    }

    /* Gap-only stays as gap-only */
    {
        char g[16] = "----...";
        size_t gl = strlen(g);
        fasta_clean_sequence(g, &gl);
        if (gl != 7) { fprintf(stderr, "FAIL [gap-only]: length %zu (expected 7)\n", gl); failures++; }
    }

    /* Non-canonical letters become '-' (BioJava cleanSequence behavior). */
    check_clean("BJOUXZ", "------", "BJOUXZ replaced with gaps");
    check_clean("UNALIGNED", "-NALIGNED", "U becomes gap, NALIGNED preserved");

    /* --- fasta_read_next: multi-record streaming --- */
    const char *tmp_path = "/tmp/biojava_test.fa";
    FILE *f = fopen(tmp_path, "w");
    fprintf(f, ">seq1 first header\nACDE\nFGHI\n");
    fprintf(f, ">seq2\nKLMN\n");
    fprintf(f, ">seq3_gap\n---ABC---\n");
    fprintf(f, ">seq4\nPQRS\n");
    fclose(f);

    FastaReader *r = fasta_open(tmp_path);
    if (!r) { fprintf(stderr, "FAIL: fasta_open returned NULL\n"); failures++; }
    else {
        ProteinSeq s; protein_seq_init(&s);
        int rc;

        rc = fasta_read_next(r, &s);
        /* Header is preserved fully (matches BioJava behavior) */
        if (rc != 0 || strcmp(s.name, "seq1 first header") != 0 || s.length != 8 || memcmp(s.residues, "ACDEFGHI", 8) != 0) {
            fprintf(stderr, "FAIL [record1]: rc=%d name=%s len=%zu\n", rc, s.name ? s.name : "(null)", s.length);
            failures++;
        }

        rc = fasta_read_next(r, &s);
        if (rc != 0 || strcmp(s.name, "seq2") != 0 || s.length != 4 || memcmp(s.residues, "KLMN", 4) != 0) {
            fprintf(stderr, "FAIL [record2]: rc=%d name=%s len=%zu\n", rc, s.name ? s.name : "(null)", s.length);
            failures++;
        }

        /* seq3 keeps gaps; A/C are canonical, B becomes '-' */
        rc = fasta_read_next(r, &s);
        if (rc != 0 || strcmp(s.name, "seq3_gap") != 0 || s.length != 9 || memcmp(s.residues, "---A-C---", 9) != 0) {
            fprintf(stderr, "FAIL [record3 gap]: rc=%d name=%s len=%zu residues=%.*s\n",
                    rc, s.name ? s.name : "(null)", s.length,
                    (int) s.length, s.residues ? s.residues : "");
            failures++;
        }

        rc = fasta_read_next(r, &s);
        if (rc != 0 || strcmp(s.name, "seq4") != 0 || s.length != 4 || memcmp(s.residues, "PQRS", 4) != 0) {
            fprintf(stderr, "FAIL [record4]: rc=%d name=%s len=%zu\n", rc, s.name ? s.name : "(null)", s.length);
            failures++;
        }

        rc = fasta_read_next(r, &s);
        if (rc != 1) { fprintf(stderr, "FAIL [eof]: rc=%d\n", rc); failures++; }

        protein_seq_free(&s);
        fasta_close(r);
    }
    unlink(tmp_path);

    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    fprintf(stderr, "All fasta tests passed\n");
    return 0;
}
