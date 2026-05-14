#include "biojava.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Mirror BioJava's CommandPrompt processing:
 *   1. Strip whitespace, uppercase letters.
 *   2. Apply Utils.cleanSequence(s, null): replace any char not in
 *      canonical 20 AAs with '-'. (Note: REPLACE, not strip — gap position
 *      matters because getNetCharge uses literal first/last chars.)
 * The 16S quirk: A/C/G/T are canonical AAs, so they are preserved. Other
 * letters (B/J/O/U/X/Z) and any pre-existing '-'/'.' all become '-'. */
static const char canonical_20[21] = "ARNDCEQGHILKMFPSTWYV";

static int is_canonical(char c) {
    return strchr(canonical_20, c) != NULL;
}

void fasta_clean_sequence(char *residues, size_t *length) {
    size_t read = 0, write = 0;
    while (read < *length) {
        unsigned char c = (unsigned char) residues[read++];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') continue;
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
        if (!is_canonical((char) c)) c = '-';
        residues[write++] = (char) c;
    }
    *length = write;
}

struct FastaReader {
    FILE  *fp;
    char  *line;          /* owned by getline() — standard allocator */
    size_t line_cap;
    int    peeked_header;
};

void protein_seq_init(ProteinSeq *s) { memset(s, 0, sizeof(*s)); }

void protein_seq_free(ProteinSeq *s) {
    TRACKED_FREE(s->name);
    TRACKED_FREE(s->residues);
    memset(s, 0, sizeof(*s));
}

static void ensure_cap(char **buf, size_t *cap, size_t need) {
    if (need <= *cap) return;
    size_t nc = *cap ? *cap : 64;
    while (nc < need) nc *= 2;
    char *n = TRACKED_MALLOC(nc);
    if (*buf) { memcpy(n, *buf, *cap); TRACKED_FREE(*buf); }
    *buf = n;
    *cap = nc;
}

FastaReader *fasta_open(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) return NULL;
    FastaReader *r = TRACKED_MALLOC(sizeof(*r));
    memset(r, 0, sizeof(*r));
    r->fp = fp;
    return r;
}

void fasta_close(FastaReader *r) {
    if (!r) return;
    if (r->fp) fclose(r->fp);
    free(r->line);                /* allocated by getline, not TRACKED */
    TRACKED_FREE(r);
}

/* Header name = entire line after '>' minus trailing newline.
 * BioJava's FASTA reader preserves the full header line (e.g.
 * "87220 Acinetobacter ... Gc00201_1of1"), not just the first word. */
static void set_name(ProteinSeq *out, const char *header) {
    const char *p = header + 1;
    const char *end = p;
    while (*end && *end != '\r' && *end != '\n') end++;
    size_t n = (size_t)(end - p);
    ensure_cap(&out->name, &out->name_cap, n + 1);
    memcpy(out->name, p, n);
    out->name[n] = 0;
}

int fasta_read_next(FastaReader *r, ProteinSeq *out) {
    if (!r || !r->fp) return -1;

again:
    if (!r->peeked_header) {
        ssize_t got;
        while ((got = getline(&r->line, &r->line_cap, r->fp)) != -1) {
            if (r->line[0] == '>') break;
        }
        if (got == -1) return 1;  /* EOF */
    }
    r->peeked_header = 0;

    set_name(out, r->line);
    out->length = 0;

    ssize_t got;
    while ((got = getline(&r->line, &r->line_cap, r->fp)) != -1) {
        if (r->line[0] == '>') { r->peeked_header = 1; break; }
        ensure_cap(&out->residues, &out->residues_cap, out->length + (size_t) got + 1);
        memcpy(out->residues + out->length, r->line, (size_t) got);
        out->length += (size_t) got;
    }

    fasta_clean_sequence(out->residues, &out->length);
    if (out->length == 0) goto again;
    return 0;
}
