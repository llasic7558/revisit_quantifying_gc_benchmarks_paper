#include "luindex.h"
#include "token_stream.h"
#include "char_term_attr.h"

static unsigned int hash_string(const char *s, int num_buckets)
{
    unsigned int h = 5381;
    while (*s)
        h = ((h << 5) + h) + (unsigned char)*s++;
    return h % (unsigned int)num_buckets;
}

InvertedIndex *index_create(int num_buckets)
{
    InvertedIndex *idx = TRACKED_MALLOC(sizeof(InvertedIndex));
    idx->num_buckets = num_buckets;
    idx->num_entries = 0;
    idx->buckets = TRACKED_CALLOC((size_t)num_buckets, sizeof(HashEntry *));
    return idx;
}

static PostingList *posting_list_create(const char *term)
{
    PostingList *pl = TRACKED_MALLOC(sizeof(PostingList));
    pl->term = TRACKED_STRDUP(term);
    pl->count = 0;
    pl->capacity = 16;
    pl->postings = TRACKED_MALLOC((size_t)pl->capacity * sizeof(Posting));
    return pl;
}

static void posting_list_add(PostingList *pl, int doc_id, int freq)
{
    if (pl->count == pl->capacity) {
        pl->capacity *= 2;
        pl->postings = TRACKED_REALLOC(pl->postings, (size_t)pl->capacity * sizeof(Posting));
    }
    pl->postings[pl->count].doc_id = doc_id;
    pl->postings[pl->count].term_freq = freq;
    pl->count++;
}

static PostingList *index_get_or_create(InvertedIndex *idx, const char *term)
{
    unsigned int h = hash_string(term, idx->num_buckets);
    HashEntry *entry = idx->buckets[h];
    while (entry) {
        if (strcmp(entry->key, term) == 0)
            return entry->list;
        entry = entry->next;
    }
    HashEntry *new_entry = TRACKED_MALLOC(sizeof(HashEntry));
    new_entry->list = posting_list_create(term);
    new_entry->key = new_entry->list->term;  /* share the string, don't duplicate */
    new_entry->next = idx->buckets[h];
    idx->buckets[h] = new_entry;
    idx->num_entries++;
    return new_entry->list;
}

int index_add_document_stream(InvertedIndex *idx, int doc_id, struct TokenStream *ts)
{
    char utf8_buf[1024];
    int token_count = 0;
    while (ts->increment_token(ts)) {
        int32_t n = cta_to_utf8(ts->term_attr, utf8_buf, sizeof utf8_buf - 1);
        utf8_buf[n] = 0;
        PostingList *pl = index_get_or_create(idx, utf8_buf);
        if (pl->count > 0 && pl->postings[pl->count - 1].doc_id == doc_id) {
            pl->postings[pl->count - 1].term_freq++;
        } else {
            posting_list_add(pl, doc_id, 1);
            wl_posting_entries++;
        }
        wl_tokens_generated++;
        token_count++;
    }
    return token_count;
}

int index_num_terms(const InvertedIndex *idx) { return idx->num_entries; }

int index_num_postings(const InvertedIndex *idx)
{
    int total = 0;
    for (int i = 0; i < idx->num_buckets; i++) {
        HashEntry *e = idx->buckets[i];
        while (e) { total += e->list->count; e = e->next; }
    }
    return total;
}

void index_free(InvertedIndex *idx)
{
    if (!idx) return;
    for (int i = 0; i < idx->num_buckets; i++) {
        HashEntry *e = idx->buckets[i];
        while (e) {
            HashEntry *next = e->next;
            /* e->key and e->list->term are shared; free only once */
            TRACKED_FREE(e->list->term);
            TRACKED_FREE(e->list->postings);
            TRACKED_FREE(e->list);
            TRACKED_FREE(e);
            e = next;
        }
    }
    TRACKED_FREE(idx->buckets);
    TRACKED_FREE(idx);
}
