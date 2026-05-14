#include "luindex.h"
#include "std_analyzer.h"
#include "token_stream.h"
#include <stdint.h>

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

    int doc0_tokens = add_doc(an, idx, 0, "quick brown fox quick");
    int doc1_tokens = add_doc(an, idx, 1, "the lazy dog");

    int doc_token_counts[2];
    doc_token_counts[0] = doc0_tokens;
    doc_token_counts[1] = doc1_tokens;

    int rc = index_write(idx, "/tmp/c-luindex-test", 2, doc_token_counts);
    pass &= check("write succeeds", rc == 0);

    FILE *f = fopen("/tmp/c-luindex-test/index.bin", "rb");
    pass &= check("index.bin exists", f != NULL);
    if (f) {
        uint32_t num_terms, num_docs;
        fread(&num_terms, sizeof(uint32_t), 1, f);
        fread(&num_docs, sizeof(uint32_t), 1, f);
        pass &= check("num_terms > 0", num_terms > 0);
        pass &= check("num_docs == 2", num_docs == 2);
        fclose(f);
    }

    FILE *nf = fopen("/tmp/c-luindex-test/norms.bin", "rb");
    pass &= check("norms.bin exists", nf != NULL);
    if (nf) {
        uint32_t nd;
        fread(&nd, sizeof(uint32_t), 1, nf);
        pass &= check("norms num_docs == 2", nd == 2);

        uint8_t norms[2];
        fread(norms, 1, 2, nf);
        pass &= check("norm[0] == encode(doc0_tokens)",
                       norms[0] == encode_norm(doc0_tokens));
        pass &= check("norm[1] == encode(doc1_tokens)",
                       norms[1] == encode_norm(doc1_tokens));
        fclose(nf);
    }

    index_free(idx);
    std_analyzer_free(an);
    if (pass) printf("PASS: all writer tests passed\n");
    return pass ? 0 : 1;
}
