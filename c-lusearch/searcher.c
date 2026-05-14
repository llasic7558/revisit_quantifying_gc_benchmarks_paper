#include "lusearch.h"
#include <math.h>

/* BM25 parameters (Lucene 9.x defaults) */
#define BM25_K1  1.2f
#define BM25_B   0.75f

/* Build the 256-entry norm cache (called once before searching) */
void build_bm25_cache(float cache[256], float avgdl)
{
    for (int i = 0; i < 256; i++) {
        float dl = LENGTH_TABLE[i];
        cache[i] = 1.0f / (BM25_K1 * ((1.0f - BM25_B) + BM25_B * dl / avgdl));
    }
}

/* Compute IDF for a term */
float bm25_idf(uint32_t df, uint32_t num_docs)
{
    return logf(1.0f + ((float)num_docs - (float)df + 0.5f) /
                       ((float)df + 0.5f));
}

/* Score a single document using Lucene's rewritten formula */
float bm25_score_cached(uint32_t tf, float weight,
                        const float cache[256], uint8_t norm)
{
    float normInverse = cache[norm];
    return weight - weight / (1.0f + (float)tf * normInverse);
}

/* ── Min-heap for top-N collection ───────────────────────────────── */

TopNCollector *collector_create(int capacity)
{
    TopNCollector *col = TRACKED_MALLOC(sizeof(TopNCollector));
    col->hits = TRACKED_MALLOC((size_t)capacity * sizeof(ScoredDoc));
    col->count = 0;
    col->capacity = capacity;
    return col;
}

void collector_free(TopNCollector *col)
{
    if (!col) return;
    TRACKED_FREE(col->hits);
    TRACKED_FREE(col);
}

static int heap_less(const ScoredDoc *a, const ScoredDoc *b)
{
    /* Min-heap: lower score is "less". Tie-break: higher doc_id is "less"
       (so lower doc_id wins, matching Lucene's HitQueue.lessThan) */
    if (a->score != b->score) return a->score < b->score;
    return a->doc_id > b->doc_id;
}

static void heap_sift_up(ScoredDoc *h, int i)
{
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (!heap_less(&h[i], &h[parent])) break;
        ScoredDoc tmp = h[parent];
        h[parent] = h[i];
        h[i] = tmp;
        i = parent;
    }
}

static void heap_sift_down(ScoredDoc *h, int n, int i)
{
    while (1) {
        int smallest = i;
        int left  = 2 * i + 1;
        int right = 2 * i + 2;
        if (left < n && heap_less(&h[left], &h[smallest]))
            smallest = left;
        if (right < n && heap_less(&h[right], &h[smallest]))
            smallest = right;
        if (smallest == i) break;
        ScoredDoc tmp = h[smallest];
        h[smallest] = h[i];
        h[i] = tmp;
        i = smallest;
    }
}

bool collector_add(TopNCollector *col, uint32_t doc_id, float score)
{
    if (col->count < col->capacity) {
        col->hits[col->count].doc_id = doc_id;
        col->hits[col->count].score  = score;
        heap_sift_up(col->hits, col->count);
        col->count++;
        return true;
    } else if (score > col->hits[0].score ||
               (score == col->hits[0].score && doc_id < col->hits[0].doc_id)) {
        col->hits[0].doc_id = doc_id;
        col->hits[0].score  = score;
        heap_sift_down(col->hits, col->count, 0);
        return true;
    }
    return false;
}

/* ── Per-term search ─────────────────────────────────────────────── */

TopNCollector *search_term(const SearchIndex *idx, const char *term, int top_n,
                           const float bm25_cache[256])
{
    TopNCollector *col = collector_create(top_n);

    TermEntry *entry = index_lookup(idx, term);
    if (!entry) return col;

    float weight = bm25_idf(entry->doc_count, idx->num_docs);

    for (uint32_t i = 0; i < entry->doc_count; i++) {
        uint32_t doc_id = entry->postings[i].doc_id;
        uint32_t tf     = entry->postings[i].term_freq;
        uint8_t norm    = idx->norms[doc_id];
        float score = bm25_score_cached(tf, weight, bm25_cache, norm);
        wl_documents_scored++;
        collector_add(col, doc_id, score);
    }

    return col;
}
