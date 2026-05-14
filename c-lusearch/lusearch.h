#ifndef LUSEARCH_H
#define LUSEARCH_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

/* ── Data Structures ─────────────────────────────────────────────── */

typedef struct {
    uint32_t doc_id;
    uint32_t term_freq;
} Posting;

typedef struct {
    char     *term;
    uint32_t  doc_count;
    Posting  *postings;
} TermEntry;

typedef struct {
    TermEntry *terms;           /* sorted by term (binary search) */
    uint32_t   num_terms;
    uint32_t   num_docs;
    uint8_t   *norms;           /* SmallFloat-encoded doc lengths (1 byte each) */
    int64_t    sum_total_term_freq; /* exact sum of all term frequencies */
    float      avg_doc_length;  /* (float)((double)sum_total_term_freq / num_docs) */
} SearchIndex;

typedef struct {
    uint32_t doc_id;
    float    score;
} ScoredDoc;

typedef struct {
    ScoredDoc *hits;            /* min-heap */
    int        count;
    int        capacity;        /* top-N */
} TopNCollector;

typedef struct {
    char **terms;
    int    count;
    char  *filename;   /* e.g. "query0000.txt" */
} QuerySet;

typedef struct {
    const SearchIndex *index;
    QuerySet          *query_sets;
    int                num_sets;
    int                thread_id;
    const char        *output_dir;
    int                top_n;
} ThreadCtx;

/* ── Function Prototypes ─────────────────────────────────────────── */

/* index_reader.c */
SearchIndex *index_load(const char *index_dir);
void         index_free_search(SearchIndex *idx);
TermEntry   *index_lookup(const SearchIndex *idx, const char *term);

/* searcher.c */
TopNCollector *collector_create(int capacity);
void           collector_free(TopNCollector *col);
bool           collector_add(TopNCollector *col, uint32_t doc_id, float score);
void           build_bm25_cache(float cache[256], float avgdl);
float          bm25_idf(uint32_t df, uint32_t num_docs);
float          bm25_score_cached(uint32_t tf, float weight,
                                 const float cache[256], uint8_t norm);
TopNCollector *search_term(const SearchIndex *idx, const char *term, int top_n,
                           const float bm25_cache[256]);

/* norms.c — SmallFloat encoding (matches Lucene intToByte4/byte4ToInt) */
uint8_t encode_norm(int32_t doc_length);
int32_t decode_norm(uint8_t encoded);
extern float LENGTH_TABLE[256];
void init_length_table(void);

/* query.c */
QuerySet *query_load_file(const char *path);
void      query_set_free(QuerySet *qs);
QuerySet *query_load_sets(const char *query_dir, int max_sets, int *out_count);
void      query_sets_free(QuerySet *sets, int count);

/* ── Allocation tracking (same pattern as c-luindex) ─────────────── */
/* NOTE: counters are not atomic. --alloc-stats is only accurate with -t 1.
   With multiple threads the counts will have races but this is acceptable
   for approximate stats — the search results are unaffected. */

extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[];
int size_to_bucket(size_t sz);

/* Workload counters */
extern long wl_documents_scored;
extern long wl_results_collected;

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

#define TRACKED_MALLOC(sz)       (track_allocs ? tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)    (track_allocs ? tracked_calloc(n, sz) : calloc(n, sz))
#define TRACKED_REALLOC(p, sz)   (track_allocs ? tracked_realloc(p, sz) : realloc(p, sz))
#define TRACKED_STRDUP(s)        (track_allocs ? tracked_strdup(s) : strdup(s))
#define TRACKED_FREE(p)          (track_allocs ? tracked_free(p) : free(p))

#endif /* LUSEARCH_H */
