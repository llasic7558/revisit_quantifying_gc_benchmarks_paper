#include "luindex.h"
#include <stdint.h>
#include <sys/stat.h>
#include <errno.h>

static int cmp_strings(const void *a, const void *b)
{
    return strcmp(*(const char **)a, *(const char **)b);
}

static char **collect_terms(const InvertedIndex *idx, int *out_count)
{
    char **terms = malloc((size_t)idx->num_entries * sizeof(char *));
    int n = 0;
    for (int i = 0; i < idx->num_buckets; i++) {
        HashEntry *e = idx->buckets[i];
        while (e) { terms[n++] = e->key; e = e->next; }
    }
    *out_count = n;
    qsort(terms, (size_t)n, sizeof(char *), cmp_strings);
    return terms;
}

static PostingList *find_posting_list(const InvertedIndex *idx, const char *term)
{
    unsigned int h = 5381;
    const char *s = term;
    while (*s) h = ((h << 5) + h) + (unsigned char)*s++;
    h %= (unsigned int)idx->num_buckets;
    HashEntry *e = idx->buckets[h];
    while (e) {
        if (strcmp(e->key, term) == 0) return e->list;
        e = e->next;
    }
    return NULL;
}

static void write_u32(FILE *f, uint32_t v) { fwrite(&v, sizeof(uint32_t), 1, f); }
static void write_u16(FILE *f, uint16_t v) { fwrite(&v, sizeof(uint16_t), 1, f); }

int index_write(const InvertedIndex *idx, const char *output_dir,
                int num_docs, const int *doc_token_counts)
{
    mkdir(output_dir, 0755);
    char path[1024];
    snprintf(path, sizeof(path), "%s/index.bin", output_dir);
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "ERROR: cannot open %s: %s\n", path, strerror(errno));
        return -1;
    }
    write_u32(f, (uint32_t)idx->num_entries);
    write_u32(f, (uint32_t)num_docs);

    int term_count;
    char **terms = collect_terms(idx, &term_count);
    for (int i = 0; i < term_count; i++) {
        size_t tlen = strlen(terms[i]);
        write_u16(f, (uint16_t)tlen);
        fwrite(terms[i], 1, tlen, f);
        PostingList *pl = find_posting_list(idx, terms[i]);
        write_u32(f, (uint32_t)pl->count);
        for (int j = 0; j < pl->count; j++) {
            write_u32(f, (uint32_t)pl->postings[j].doc_id);
            write_u32(f, (uint32_t)pl->postings[j].term_freq);
        }
    }
    free(terms);
    fclose(f);
    printf("Wrote index: %d terms, %d docs -> %s\n", idx->num_entries, num_docs, path);

    /* Write norms.bin — SmallFloat-encoded doc field lengths */
    if (doc_token_counts) {
        char norms_path[1024];
        snprintf(norms_path, sizeof(norms_path), "%s/norms.bin", output_dir);
        FILE *nf = fopen(norms_path, "wb");
        if (!nf) {
            fprintf(stderr, "ERROR: cannot open %s: %s\n", norms_path, strerror(errno));
            return -1;
        }
        uint32_t nd = (uint32_t)num_docs;
        write_u32(nf, nd);
        for (int i = 0; i < num_docs; i++) {
            uint8_t norm = encode_norm(doc_token_counts[i]);
            fwrite(&norm, 1, 1, nf);
        }
        fclose(nf);
        printf("Wrote norms: %d docs -> %s\n", num_docs, norms_path);
    }

    return 0;
}

int index_dump_terms(const InvertedIndex *idx, const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) {
        fprintf(stderr, "ERROR: cannot open %s: %s\n", path, strerror(errno));
        return -1;
    }
    int term_count;
    char **terms = collect_terms(idx, &term_count);
    fprintf(f, "term\tdoc_count\ttotal_freq\n");
    for (int i = 0; i < term_count; i++) {
        PostingList *pl = find_posting_list(idx, terms[i]);
        int total_freq = 0;
        for (int j = 0; j < pl->count; j++)
            total_freq += pl->postings[j].term_freq;
        fprintf(f, "%s\t%d\t%d\n", pl->term, pl->count, total_freq);
    }
    free(terms);
    fclose(f);
    printf("Dumped %d terms -> %s\n", term_count, path);
    return 0;
}
