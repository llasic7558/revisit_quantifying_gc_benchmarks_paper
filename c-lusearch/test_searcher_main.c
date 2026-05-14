#include "lusearch.h"
#include <assert.h>
#include <math.h>

static int tests_passed = 0;

static void test_bm25_lucene_formula(void)
{
    /* Verify Lucene's BM25 formula with norm encoding.
       Setup: tf=2, df=1, N=10, doc length 100 → encode → decode via LENGTH_TABLE */
    init_length_table();

    uint8_t norm = encode_norm(100);
    float dl = LENGTH_TABLE[norm];   /* lossy decoded doc length */
    float avgdl = 100.0f;

    /* Lucene formula: weight - weight / (1 + tf * normInverse) */
    float idf = bm25_idf(1, 10);
    float weight = idf;
    float k1 = 1.2f, b = 0.75f;
    float normInverse = 1.0f / (k1 * ((1.0f - b) + b * dl / avgdl));
    float expected = weight - weight / (1.0f + 2.0f * normInverse);

    float cache[256];
    build_bm25_cache(cache, avgdl);
    float actual = bm25_score_cached(2, weight, cache, norm);

    assert(fabsf(actual - expected) < 1e-6f);
    printf("  PASS: test_bm25_lucene_formula (idf=%.4f, score=%.6f)\n", idf, actual);
    tests_passed++;
}

static void test_bm25_idf(void)
{
    /* IDF = ln(1 + (N - df + 0.5) / (df + 0.5)) */
    float idf = bm25_idf(1, 10);
    float expected = logf(1.0f + (10.0f - 1.0f + 0.5f) / (1.0f + 0.5f));
    assert(fabsf(idf - expected) < 1e-6f);
    printf("  PASS: test_bm25_idf (%.6f)\n", idf);
    tests_passed++;
}

static void test_collector_basic(void)
{
    TopNCollector *col = collector_create(3);
    assert(col != NULL);
    assert(col->count == 0);
    assert(col->capacity == 3);

    collector_add(col, 1, 5.0f);
    collector_add(col, 2, 3.0f);
    collector_add(col, 3, 8.0f);
    assert(col->count == 3);

    /* Adding a lower score should not displace anything */
    collector_add(col, 4, 1.0f);
    assert(col->count == 3);

    /* Adding a higher score should displace the min (3.0) */
    collector_add(col, 5, 10.0f);
    assert(col->count == 3);

    /* Min-heap root should be 5.0 now */
    assert(col->hits[0].score >= 4.99f);

    collector_free(col);
    printf("  PASS: test_collector_basic\n");
    tests_passed++;
}

static void test_collector_tie_breaking(void)
{
    /* Lucene tie-break: equal score → lower doc_id wins */
    TopNCollector *col = collector_create(1);
    collector_add(col, 10, 5.0f);
    assert(col->hits[0].doc_id == 10);

    /* Same score, lower doc_id → should replace */
    collector_add(col, 5, 5.0f);
    assert(col->hits[0].doc_id == 5);

    /* Same score, higher doc_id → should NOT replace */
    collector_add(col, 20, 5.0f);
    assert(col->hits[0].doc_id == 5);

    collector_free(col);
    printf("  PASS: test_collector_tie_breaking\n");
    tests_passed++;
}

static void test_search_term_found(void)
{
    /* Build a small SearchIndex in memory with norms */
    init_length_table();
    SearchIndex idx;
    idx.num_terms = 2;
    idx.num_docs = 3;

    /* Compute sumTotalTermFreq and avgdl */
    /* alpha: doc0=2, doc2=1; beta: doc0=1, doc1=3 → total = 7 */
    idx.sum_total_term_freq = 7;
    idx.avg_doc_length = (float)((double)7 / (double)3);

    /* Norms for doc lengths: doc0=3tokens, doc1=3tokens, doc2=1token */
    uint8_t norms[] = {encode_norm(3), encode_norm(3), encode_norm(1)};
    idx.norms = norms;

    Posting p_alpha[] = {{0, 2}, {2, 1}};
    Posting p_beta[]  = {{0, 1}, {1, 3}};
    TermEntry terms[] = {
        {"alpha", 2, p_alpha},
        {"beta",  2, p_beta}
    };
    idx.terms = terms;

    float cache[256];
    build_bm25_cache(cache, idx.avg_doc_length);

    TopNCollector *col = search_term(&idx, "alpha", 10, cache);
    assert(col != NULL);
    assert(col->count == 2);
    collector_free(col);

    col = search_term(&idx, "gamma", 10, cache);
    assert(col != NULL);
    assert(col->count == 0);
    collector_free(col);

    printf("  PASS: test_search_term_found\n");
    tests_passed++;
}

int main(void)
{
    printf("=== searcher.c tests ===\n");
    test_bm25_lucene_formula();
    test_bm25_idf();
    test_collector_basic();
    test_collector_tie_breaking();
    test_search_term_found();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
