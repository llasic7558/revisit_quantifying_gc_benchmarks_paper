#include "lusearch.h"
#include <errno.h>

static uint32_t read_u32(FILE *f)
{
    uint32_t v;
    if (fread(&v, sizeof(uint32_t), 1, f) != 1) {
        fprintf(stderr, "ERROR: unexpected end of index file\n");
        return 0;
    }
    return v;
}

static uint16_t read_u16(FILE *f)
{
    uint16_t v;
    if (fread(&v, sizeof(uint16_t), 1, f) != 1) {
        fprintf(stderr, "ERROR: unexpected end of index file\n");
        return 0;
    }
    return v;
}

SearchIndex *index_load(const char *index_dir)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/index.bin", index_dir);
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "ERROR: cannot open %s: %s\n", path, strerror(errno));
        return NULL;
    }

    SearchIndex *idx = TRACKED_MALLOC(sizeof(SearchIndex));

    idx->num_terms = read_u32(f);
    idx->num_docs  = read_u32(f);

    idx->terms = TRACKED_MALLOC((size_t)idx->num_terms * sizeof(TermEntry));

    for (uint32_t i = 0; i < idx->num_terms; i++) {
        uint16_t tlen = read_u16(f);
        idx->terms[i].term = TRACKED_MALLOC((size_t)tlen + 1);
        fread(idx->terms[i].term, 1, tlen, f);
        idx->terms[i].term[tlen] = '\0';

        idx->terms[i].doc_count = read_u32(f);
        idx->terms[i].postings = TRACKED_MALLOC(
            (size_t)idx->terms[i].doc_count * sizeof(Posting));

        for (uint32_t j = 0; j < idx->terms[i].doc_count; j++) {
            idx->terms[i].postings[j].doc_id    = read_u32(f);
            idx->terms[i].postings[j].term_freq  = read_u32(f);
        }
    }

    fclose(f);

    /* Compute sumTotalTermFreq from posting data (exact, like Lucene) */
    int64_t sum_ttf = 0;
    for (uint32_t i = 0; i < idx->num_terms; i++) {
        for (uint32_t j = 0; j < idx->terms[i].doc_count; j++) {
            sum_ttf += idx->terms[i].postings[j].term_freq;
        }
    }
    idx->sum_total_term_freq = sum_ttf;
    idx->avg_doc_length = (float)((double)sum_ttf / (double)idx->num_docs);

    /* Load norms.bin */
    char norms_path[1024];
    snprintf(norms_path, sizeof(norms_path), "%s/norms.bin", index_dir);
    FILE *nf = fopen(norms_path, "rb");
    if (!nf) {
        fprintf(stderr, "WARNING: cannot open %s (BM25 scoring requires norms)\n",
                norms_path);
        idx->norms = NULL;
    } else {
        uint32_t norms_num_docs = read_u32(nf);
        if (norms_num_docs != idx->num_docs) {
            fprintf(stderr, "ERROR: norms.bin num_docs (%u) != index num_docs (%u)\n",
                    norms_num_docs, idx->num_docs);
            fclose(nf);
            idx->norms = NULL;
        } else {
            idx->norms = TRACKED_MALLOC(idx->num_docs);
            fread(idx->norms, 1, idx->num_docs, nf);
            fclose(nf);
        }
    }

    /* Initialize LENGTH_TABLE for BM25 scoring */
    init_length_table();

    return idx;
}

TermEntry *index_lookup(const SearchIndex *idx, const char *term)
{
    /* Binary search on sorted term array */
    int lo = 0, hi = (int)idx->num_terms - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int cmp = strcmp(idx->terms[mid].term, term);
        if (cmp == 0) return &idx->terms[mid];
        if (cmp < 0)  lo = mid + 1;
        else           hi = mid - 1;
    }
    return NULL;
}

void index_free_search(SearchIndex *idx)
{
    if (!idx) return;
    for (uint32_t i = 0; i < idx->num_terms; i++) {
        TRACKED_FREE(idx->terms[i].term);
        TRACKED_FREE(idx->terms[i].postings);
    }
    TRACKED_FREE(idx->terms);
    TRACKED_FREE(idx->norms);
    TRACKED_FREE(idx);
}
