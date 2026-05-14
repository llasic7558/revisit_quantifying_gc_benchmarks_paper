#ifndef BIOJAVA_H
#define BIOJAVA_H

#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>

/* ── Shared types ──────────────────────────────────────────────── */

typedef struct {
    char  *name;
    char  *residues;   /* cleaned, uppercase 1-letter codes (NOT nul-terminated) */
    size_t length;
    size_t name_cap;
    size_t residues_cap;
} ProteinSeq;

typedef struct {
    const char *name;
    double mol_weight;
    double absorbance_true, absorbance_false;
    double extinction_true, extinction_false;
    double instability, aliphatic, hydropathy, pi, net_charge_7;
    double composition[20];  /* order matches CANONICAL_AA */
} PropertyRow;

/* Composition column order == BioJava LinkedHashMap insertion order. */
extern const char CANONICAL_AA[21];   /* 20 letters + NUL */

/* ── Module APIs ───────────────────────────────────────────────── */

/* fasta.c */
typedef struct FastaReader FastaReader;

FastaReader *fasta_open(const char *path);
void         fasta_close(FastaReader *r);
int          fasta_read_next(FastaReader *r, ProteinSeq *out);  /* 0=ok, 1=eof, -1=err */
void         fasta_clean_sequence(char *residues, size_t *length);
void         protein_seq_init(ProteinSeq *s);
void         protein_seq_free(ProteinSeq *s);

/* properties.c */
void compute_all(const ProteinSeq *seq, PropertyRow *row);

/* formatter.c */
void   format_csv_header(FILE *out);
void   format_csv_row(const PropertyRow *row, FILE *out);
void   format_progress(int n, FILE *out);
double round_half_up(double v, int decimals);
void   format_java_double(double v, char *buf /* ≥ 48 */);

/* alloc_track.c (shared) */
extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[8];
int  size_to_bucket(size_t sz);

#define TRACKED_MALLOC(sz) \
    (track_allocs ? (alloc_count++, alloc_bytes += (sz), \
     alloc_by_bucket[size_to_bucket(sz)]++, malloc(sz)) : malloc(sz))
#define TRACKED_FREE(p) \
    (track_allocs ? (free_count++, free(p)) : free(p))

#endif /* BIOJAVA_H */
