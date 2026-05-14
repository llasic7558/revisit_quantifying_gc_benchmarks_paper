#ifndef C_AVRORA_AVRORA_H
#define C_AVRORA_AVRORA_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----- Allocation tracking (convention copied from c-pmd). -----
 * Wrap every allocation site in TRACKED_* so --alloc-stats produces
 * the same kind of summary the other c-* ports already emit. */

extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[8];

int avr_size_to_bucket(size_t sz);

static inline void *avr_tracked_malloc(size_t sz) {
    void *p = malloc(sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long) sz;
        alloc_by_bucket[avr_size_to_bucket(sz)]++;
    }
    return p;
}

static inline void *avr_tracked_calloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    if (track_allocs && p) {
        size_t total = n * sz;
        alloc_count++;
        alloc_bytes += (long) total;
        alloc_by_bucket[avr_size_to_bucket(total)]++;
    }
    return p;
}

static inline void avr_tracked_free(void *p) {
    if (track_allocs && p) free_count++;
    free(p);
}

#define TRACKED_MALLOC(sz)     (track_allocs ? avr_tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)  (track_allocs ? avr_tracked_calloc((n), (sz)) : calloc((n), (sz)))
#define TRACKED_FREE(p)        (track_allocs ? avr_tracked_free((p)) : free((p)))

/* ----- ATmega128 layout constants (used across modules). ----- */
#define ATMEGA128_FLASH_BYTES   (128 * 1024)   /* 64K 16-bit words */
#define ATMEGA128_SRAM_BYTES    4096            /* 0x0100..0x10FF */
#define ATMEGA128_IO_BASE       0x0020
#define ATMEGA128_IO_SIZE       0x00E0          /* 0x0020..0x00FF */
#define ATMEGA128_SRAM_BASE     0x0100
#define ATMEGA128_DATA_BYTES    (ATMEGA128_SRAM_BASE + ATMEGA128_SRAM_BYTES)
#define ATMEGA128_REG_COUNT     32

#endif /* C_AVRORA_AVRORA_H */
