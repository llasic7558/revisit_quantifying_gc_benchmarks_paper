#include "alloc_track.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Atomic uint64_t alloc_track_count      = 0;
_Atomic uint64_t alloc_track_bytes      = 0;
_Atomic uint64_t alloc_track_free_count = 0;
_Atomic uint64_t alloc_track_peak_bytes = 0;
static _Atomic uint64_t alloc_track_live_bytes = 0;
static _Atomic int      alloc_track_on    = 0;

void alloc_track_reset(void) {
    atomic_store(&alloc_track_count, 0);
    atomic_store(&alloc_track_bytes, 0);
    atomic_store(&alloc_track_free_count, 0);
    atomic_store(&alloc_track_peak_bytes, 0);
    atomic_store(&alloc_track_live_bytes, 0);
}

void alloc_track_enable(int on) {
    atomic_store(&alloc_track_on, on);
}

typedef struct { size_t size; size_t pad; } alloc_header_t;

void *alloc_track_malloc(size_t n) {
    if (!atomic_load(&alloc_track_on))
        return malloc(n);
    alloc_header_t *h = malloc(sizeof(*h) + n);
    if (!h) return NULL;
    h->size = n;
    atomic_fetch_add(&alloc_track_count, 1);
    atomic_fetch_add(&alloc_track_bytes, n);
    uint64_t live = atomic_fetch_add(&alloc_track_live_bytes, n) + n;
    uint64_t peak = atomic_load(&alloc_track_peak_bytes);
    while (live > peak && !atomic_compare_exchange_weak(&alloc_track_peak_bytes, &peak, live)) {}
    return (void *)(h + 1);
}

void alloc_track_free(void *p) {
    if (!p) return;
    if (!atomic_load(&alloc_track_on)) { free(p); return; }
    alloc_header_t *h = (alloc_header_t *)p - 1;
    atomic_fetch_add(&alloc_track_free_count, 1);
    atomic_fetch_sub(&alloc_track_live_bytes, h->size);
    free(h);
}

void alloc_track_report(void) {
    uint64_t a = atomic_load(&alloc_track_count);
    uint64_t b = atomic_load(&alloc_track_bytes);
    uint64_t f = atomic_load(&alloc_track_free_count);
    uint64_t pk = atomic_load(&alloc_track_peak_bytes);
    fprintf(stderr,
        "alloc_track: %llu allocs, %llu bytes total, %llu frees, %llu peak bytes\n",
        (unsigned long long)a, (unsigned long long)b,
        (unsigned long long)f, (unsigned long long)pk);
}
