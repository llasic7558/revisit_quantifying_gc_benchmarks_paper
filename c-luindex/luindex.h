#ifndef LUINDEX_H
#define LUINDEX_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

/* ── Data Structures ─────────────────────────────────────────────── */

typedef struct {
    char *title;
    char *date;
    char *body;
    int   doc_id;
} Document;

typedef struct {
    int doc_id;
    int term_freq;
} Posting;

typedef struct {
    char    *term;
    Posting *postings;   /* dynamic array */
    int      count;
    int      capacity;
} PostingList;

typedef struct HashEntry {
    char             *key;
    PostingList      *list;
    struct HashEntry *next;   /* chaining */
} HashEntry;

typedef struct {
    HashEntry **buckets;
    int         num_buckets;
    int         num_entries;
} InvertedIndex;

/* ── Function Prototypes ─────────────────────────────────────────── */

/* tokenizer.c removed — see std_analyzer.h, token_stream.h */

/* index.c */
struct TokenStream;   /* forward decl, see token_stream.h */
InvertedIndex *index_create(int num_buckets);
/* Consume a TokenStream incrementally; returns number of tokens emitted
   (used for per-doc norm encoding). Caller invokes ts->reset before and
   ts->end / ts->close after; this function only pumps increment_token(). */
int            index_add_document_stream(InvertedIndex *idx, int doc_id,
                                         struct TokenStream *ts);
void           index_free(InvertedIndex *idx);
int            index_num_terms(const InvertedIndex *idx);
int            index_num_postings(const InvertedIndex *idx);

/* writer.c */
int index_write(const InvertedIndex *idx, const char *output_dir,
                int num_docs, const int *doc_token_counts);
int index_dump_terms(const InvertedIndex *idx, const char *path);

/* input.c */
Document *parse_linedoc_line(const char *line, int doc_id);
void      document_free(Document *doc);

/* norms.c — SmallFloat encoding (matches Lucene intToByte4/byte4ToInt) */
uint8_t encode_norm(int32_t doc_length);
int32_t decode_norm(uint8_t encoded);
extern float LENGTH_TABLE[256];
void init_length_table(void);

/* ── Allocation tracking (luindex.c) ─────────────────────────────── */

extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[];
int size_to_bucket(size_t sz);

/* Workload counters */
extern long wl_tokens_generated;
extern long wl_posting_entries;

static inline void *tracked_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long)sz;
        alloc_by_bucket[size_to_bucket(sz)]++;
    }
    return p;
}

static inline void *tracked_calloc(size_t n, size_t sz)
{
    void *p = calloc(n, sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long)(n * sz);
        alloc_by_bucket[size_to_bucket(n * sz)]++;
    }
    return p;
}

static inline void *tracked_realloc(void *ptr, size_t sz)
{
    void *p = realloc(ptr, sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long)sz;
        alloc_by_bucket[size_to_bucket(sz)]++;
    }
    return p;
}

static inline char *tracked_strdup(const char *s)
{
    char *p = strdup(s);
    if (track_allocs && p) {
        size_t sz = strlen(s) + 1;
        alloc_count++;
        alloc_bytes += (long)sz;
        alloc_by_bucket[size_to_bucket(sz)]++;
    }
    return p;
}

static inline void tracked_free(void *ptr)
{
    if (track_allocs && ptr)
        free_count++;
    free(ptr);
}

/* When --alloc-stats is active, redirect allocation calls */
#define TRACKED_MALLOC(sz)       (track_allocs ? tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)    (track_allocs ? tracked_calloc(n, sz) : calloc(n, sz))
#define TRACKED_REALLOC(p, sz)   (track_allocs ? tracked_realloc(p, sz) : realloc(p, sz))
#define TRACKED_STRDUP(s)        (track_allocs ? tracked_strdup(s) : strdup(s))
#define TRACKED_FREE(p)          (track_allocs ? tracked_free(p) : free(p))

#endif /* LUINDEX_H */
