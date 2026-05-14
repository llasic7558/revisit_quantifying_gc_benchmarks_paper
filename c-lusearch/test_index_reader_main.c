#include "lusearch.h"
#include <assert.h>
#include <math.h>

static int tests_passed = 0;

/* Helper: write a minimal binary index + norms */
static void write_test_index(const char *dir)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/index.bin", dir);
    FILE *f = fopen(path, "wb");
    assert(f);

    /* 2 terms, 3 docs */
    uint32_t num_terms = 2, num_docs = 3;
    fwrite(&num_terms, 4, 1, f);
    fwrite(&num_docs, 4, 1, f);

    /* Term "alpha": appears in doc 0 (tf=2), doc 2 (tf=1) */
    uint16_t tlen = 5;
    fwrite(&tlen, 2, 1, f);
    fwrite("alpha", 1, 5, f);
    uint32_t pcount = 2;
    fwrite(&pcount, 4, 1, f);
    uint32_t d0 = 0, tf0 = 2, d2 = 2, tf1 = 1;
    fwrite(&d0, 4, 1, f); fwrite(&tf0, 4, 1, f);
    fwrite(&d2, 4, 1, f); fwrite(&tf1, 4, 1, f);

    /* Term "beta": appears in doc 0 (tf=1), doc 1 (tf=3) */
    tlen = 4;
    fwrite(&tlen, 2, 1, f);
    fwrite("beta", 1, 4, f);
    pcount = 2;
    fwrite(&pcount, 4, 1, f);
    uint32_t tf2 = 1, d1 = 1, tf3 = 3;
    fwrite(&d0, 4, 1, f); fwrite(&tf2, 4, 1, f);
    fwrite(&d1, 4, 1, f); fwrite(&tf3, 4, 1, f);

    fclose(f);

    /* Write norms.bin: doc0=3tokens, doc1=3tokens, doc2=1token */
    snprintf(path, sizeof(path), "%s/norms.bin", dir);
    FILE *nf = fopen(path, "wb");
    assert(nf);
    fwrite(&num_docs, 4, 1, nf);
    uint8_t norms[3];
    norms[0] = encode_norm(3);
    norms[1] = encode_norm(3);
    norms[2] = encode_norm(1);
    fwrite(norms, 1, 3, nf);
    fclose(nf);
}

static void test_load_index(void)
{
    system("mkdir -p /tmp/test_index");
    write_test_index("/tmp/test_index");

    SearchIndex *idx = index_load("/tmp/test_index");
    assert(idx != NULL);
    assert(idx->num_terms == 2);
    assert(idx->num_docs == 3);

    /* Terms should be sorted */
    assert(strcmp(idx->terms[0].term, "alpha") == 0);
    assert(strcmp(idx->terms[1].term, "beta") == 0);

    /* Check postings */
    assert(idx->terms[0].doc_count == 2);
    assert(idx->terms[0].postings[0].doc_id == 0);
    assert(idx->terms[0].postings[0].term_freq == 2);
    assert(idx->terms[0].postings[1].doc_id == 2);

    assert(idx->terms[1].doc_count == 2);
    assert(idx->terms[1].postings[1].doc_id == 1);
    assert(idx->terms[1].postings[1].term_freq == 3);

    index_free_search(idx);
    system("rm -rf /tmp/test_index");
    printf("  PASS: test_load_index\n");
    tests_passed++;
}

static void test_norms_and_avgdl(void)
{
    system("mkdir -p /tmp/test_index2");
    write_test_index("/tmp/test_index2");

    SearchIndex *idx = index_load("/tmp/test_index2");
    assert(idx != NULL);

    /* sumTotalTermFreq: alpha(2+1) + beta(1+3) = 7 */
    assert(idx->sum_total_term_freq == 7);

    /* avgdl = 7.0 / 3.0 = 2.333... */
    assert(fabsf(idx->avg_doc_length - 7.0f / 3.0f) < 0.01f);

    /* Norms loaded */
    assert(idx->norms != NULL);
    assert(idx->norms[0] == encode_norm(3));
    assert(idx->norms[1] == encode_norm(3));
    assert(idx->norms[2] == encode_norm(1));

    index_free_search(idx);
    system("rm -rf /tmp/test_index2");
    printf("  PASS: test_norms_and_avgdl\n");
    tests_passed++;
}

static void test_lookup(void)
{
    system("mkdir -p /tmp/test_index3");
    write_test_index("/tmp/test_index3");

    SearchIndex *idx = index_load("/tmp/test_index3");

    TermEntry *e = index_lookup(idx, "alpha");
    assert(e != NULL);
    assert(strcmp(e->term, "alpha") == 0);
    assert(e->doc_count == 2);

    e = index_lookup(idx, "beta");
    assert(e != NULL);
    assert(strcmp(e->term, "beta") == 0);

    e = index_lookup(idx, "gamma");
    assert(e == NULL);

    index_free_search(idx);
    system("rm -rf /tmp/test_index3");
    printf("  PASS: test_lookup\n");
    tests_passed++;
}

int main(void)
{
    printf("=== index_reader.c tests ===\n");
    test_load_index();
    test_norms_and_avgdl();
    test_lookup();
    printf("=== %d tests passed ===\n", tests_passed);
    return 0;
}
