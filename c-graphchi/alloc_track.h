#ifndef CGRAPHCHI_ALLOC_TRACK_H
#define CGRAPHCHI_ALLOC_TRACK_H

#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>

extern _Atomic uint64_t alloc_track_count;
extern _Atomic uint64_t alloc_track_bytes;
extern _Atomic uint64_t alloc_track_free_count;
extern _Atomic uint64_t alloc_track_peak_bytes;

void  alloc_track_reset(void);
void  alloc_track_enable(int on);
void *alloc_track_malloc(size_t n);
void  alloc_track_free(void *p);
void  alloc_track_report(void);

#define TRACKED_MALLOC(n) alloc_track_malloc(n)
#define TRACKED_FREE(p)   alloc_track_free(p)

#endif
