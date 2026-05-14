#include "zxing.h"

/* ── BitMatrix ───────────────────────────────────────────────────── */

BitMatrix *bm_create(int width, int height) {
    BitMatrix *m = (BitMatrix *)TRACKED_MALLOC(sizeof(BitMatrix));
    if (!m) return NULL;
    m->width = width;
    m->height = height;
    m->row_size = (width + 31) / 32;
    size_t nbytes = (size_t)m->row_size * height * sizeof(uint32_t);
    m->bits = (uint32_t *)TRACKED_CALLOC(1, nbytes);
    if (!m->bits) { TRACKED_FREE(m); return NULL; }
    return m;
}

void bm_free(BitMatrix *m) {
    if (!m) return;
    TRACKED_FREE(m->bits);
    TRACKED_FREE(m);
}

bool bm_get(const BitMatrix *m, int x, int y) {
    return (m->bits[y * m->row_size + (x >> 5)] >> (x & 0x1F)) & 1;
}

void bm_set(BitMatrix *m, int x, int y) {
    m->bits[y * m->row_size + (x >> 5)] |= 1U << (x & 0x1F);
}

void bm_unset(BitMatrix *m, int x, int y) {
    m->bits[y * m->row_size + (x >> 5)] &= ~(1U << (x & 0x1F));
}

void bm_flip_xy(BitMatrix *m, int x, int y) {
    m->bits[y * m->row_size + (x >> 5)] ^= 1U << (x & 0x1F);
}

void bm_flip_all(BitMatrix *m) {
    int total = m->row_size * m->height;
    for (int i = 0; i < total; i++)
        m->bits[i] = ~m->bits[i];
}

void bm_clear(BitMatrix *m) {
    memset(m->bits, 0, (size_t)m->row_size * m->height * sizeof(uint32_t));
}

void bm_set_region(BitMatrix *m, int left, int top, int w, int h) {
    for (int y = top; y < top + h; y++)
        for (int x = left; x < left + w; x++)
            bm_set(m, x, y);
}

void bm_get_row(const BitMatrix *m, int y, BitArray *row) {
    if (row->size < m->width) {
        /* Ensure row has enough capacity */
        int words_needed = (m->width + 31) / 32;
        if (row->capacity < words_needed) {
            row->bits = (uint32_t *)realloc(row->bits, words_needed * sizeof(uint32_t));
            row->capacity = words_needed;
        }
        row->size = m->width;
    }
    memcpy(row->bits, m->bits + y * m->row_size, m->row_size * sizeof(uint32_t));
}

void bm_set_row(BitMatrix *m, int y, const BitArray *row) {
    memcpy(m->bits + y * m->row_size, row->bits, m->row_size * sizeof(uint32_t));
}

void bm_rotate90(BitMatrix *m) {
    int w = m->width, h = m->height;
    BitMatrix *tmp = bm_create(h, w);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (bm_get(m, x, y))
                bm_set(tmp, h - 1 - y, x);
    /* Swap contents */
    TRACKED_FREE(m->bits);
    m->bits = tmp->bits;
    m->width = tmp->width;
    m->height = tmp->height;
    m->row_size = tmp->row_size;
    TRACKED_FREE(tmp); /* free struct only, bits transferred */
}

void bm_rotate180(BitMatrix *m) {
    int w = m->width, h = m->height;
    BitMatrix *tmp = bm_create(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (bm_get(m, x, y))
                bm_set(tmp, w - 1 - x, h - 1 - y);
    memcpy(m->bits, tmp->bits, (size_t)m->row_size * m->height * sizeof(uint32_t));
    bm_free(tmp);
}

void bm_mirror(BitMatrix *m) {
    /* Transpose: swap(x,y) — only works for square matrices or creates new */
    int w = m->width, h = m->height;
    BitMatrix *tmp = bm_create(h, w);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (bm_get(m, x, y))
                bm_set(tmp, y, x);
    TRACKED_FREE(m->bits);
    m->bits = tmp->bits;
    m->width = tmp->width;
    m->height = tmp->height;
    m->row_size = tmp->row_size;
    TRACKED_FREE(tmp);
}

BitMatrix *bm_clone(const BitMatrix *m) {
    BitMatrix *c = bm_create(m->width, m->height);
    if (!c) return NULL;
    memcpy(c->bits, m->bits, (size_t)m->row_size * m->height * sizeof(uint32_t));
    return c;
}

/* ── BitArray ────────────────────────────────────────────────────── */

BitArray *ba_create(int size) {
    BitArray *a = (BitArray *)TRACKED_MALLOC(sizeof(BitArray));
    if (!a) return NULL;
    a->size = size;
    a->capacity = (size + 31) / 32;
    if (a->capacity == 0) a->capacity = 1;
    a->bits = (uint32_t *)TRACKED_CALLOC(a->capacity, sizeof(uint32_t));
    if (!a->bits) { TRACKED_FREE(a); return NULL; }
    return a;
}

void ba_free(BitArray *a) {
    if (!a) return;
    TRACKED_FREE(a->bits);
    TRACKED_FREE(a);
}

bool ba_get(const BitArray *a, int i) {
    return (a->bits[i >> 5] >> (i & 0x1F)) & 1;
}

void ba_set(BitArray *a, int i) {
    a->bits[i >> 5] |= 1U << (i & 0x1F);
}

void ba_flip(BitArray *a, int i) {
    a->bits[i >> 5] ^= 1U << (i & 0x1F);
}

int ba_next_set(const BitArray *a, int from) {
    if (from >= a->size) return a->size;
    int word_idx = from >> 5;
    uint32_t word = a->bits[word_idx] & (~0U << (from & 0x1F));
    int total_words = (a->size + 31) / 32;
    while (word == 0) {
        word_idx++;
        if (word_idx >= total_words) return a->size;
        word = a->bits[word_idx];
    }
    int bit = (word_idx << 5) + __builtin_ctz(word);
    return bit < a->size ? bit : a->size;
}

int ba_next_unset(const BitArray *a, int from) {
    if (from >= a->size) return a->size;
    int word_idx = from >> 5;
    uint32_t word = ~a->bits[word_idx] & (~0U << (from & 0x1F));
    int total_words = (a->size + 31) / 32;
    while (word == 0) {
        word_idx++;
        if (word_idx >= total_words) return a->size;
        word = ~a->bits[word_idx];
    }
    int bit = (word_idx << 5) + __builtin_ctz(word);
    return bit < a->size ? bit : a->size;
}

void ba_clear(BitArray *a) {
    memset(a->bits, 0, a->capacity * sizeof(uint32_t));
}

void ba_reverse(BitArray *a) {
    int n = a->size;
    for (int i = 0; i < n / 2; i++) {
        bool tmp = ba_get(a, i);
        if (ba_get(a, n - 1 - i)) ba_set(a, i); else a->bits[i >> 5] &= ~(1U << (i & 0x1F));
        if (tmp) ba_set(a, n - 1 - i); else a->bits[(n-1-i) >> 5] &= ~(1U << ((n-1-i) & 0x1F));
    }
}

static void ba_ensure_capacity(BitArray *a, int new_size_bits) {
    int words_needed = (new_size_bits + 31) / 32;
    if (words_needed > a->capacity) {
        int new_cap = a->capacity * 2;
        if (new_cap < words_needed) new_cap = words_needed;
        a->bits = (uint32_t *)realloc(a->bits, new_cap * sizeof(uint32_t));
        memset(a->bits + a->capacity, 0, (new_cap - a->capacity) * sizeof(uint32_t));
        a->capacity = new_cap;
    }
}

void ba_append_bit(BitArray *a, bool bit) {
    ba_ensure_capacity(a, a->size + 1);
    if (bit)
        a->bits[a->size >> 5] |= 1U << (a->size & 0x1F);
    a->size++;
}

void ba_append_bits(BitArray *a, int value, int num_bits) {
    ba_ensure_capacity(a, a->size + num_bits);
    for (int i = num_bits - 1; i >= 0; i--) {
        if ((value >> i) & 1)
            a->bits[a->size >> 5] |= 1U << (a->size & 0x1F);
        a->size++;
    }
}
