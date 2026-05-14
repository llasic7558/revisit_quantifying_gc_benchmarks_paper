#include "luindex.h"
#include "std_analyzer.h"
#include "token_stream.h"

static int check(const char *label, int cond)
{
    if (!cond) fprintf(stderr, "FAIL: %s\n", label);
    return cond;
}

static int add_doc(StandardAnalyzer *an, InvertedIndex *idx, int doc_id, const char *text)
{
    TokenStream *ts = std_analyzer_token_stream(an, text, (int32_t)strlen(text));
    ts->reset(ts);
    int n = index_add_document_stream(idx, doc_id, ts);
    ts->end(ts);
    ts->close(ts);
    return n;
}

int main(void)
{
    int pass = 1;
    StandardAnalyzer *an = std_analyzer_new();
    InvertedIndex *idx = index_create(64);
    pass &= check("empty index has 0 terms", index_num_terms(idx) == 0);

    add_doc(an, idx, 0, "quick brown fox quick");
    pass &= check("index has terms after add", index_num_terms(idx) > 0);

    add_doc(an, idx, 1, "quick red dog");

    int quick_postings = 0;
    for (int i = 0; i < idx->num_buckets; i++) {
        HashEntry *e = idx->buckets[i];
        while (e) {
            if (strcmp(e->key, "quick") == 0) quick_postings = e->list->count;
            e = e->next;
        }
    }
    pass &= check("'quick' has 2 postings", quick_postings == 2);
    pass &= check("total postings > 0", index_num_postings(idx) > 0);

    index_free(idx);
    std_analyzer_free(an);
    if (pass) printf("PASS: all index tests passed\n");
    return pass ? 0 : 1;
}
