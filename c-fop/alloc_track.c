/* alloc_track.c — global allocation counters and fop_set_error.
 *
 * The TRACKED_* / STAGE_* allocator helpers themselves live as static inline
 * functions in fop.h so they get inlined at every call site (zero-cost fast
 * path when track_allocs == 0). This file only provides the mutable
 * counter storage, the bucket-sizing helper, and the error formatter. */

#include "fop.h"
#include <stdio.h>
#include <stdarg.h>

/* Global counter storage (declared extern in fop.h). */
long alloc_count  = 0;
long alloc_bytes  = 0;
long free_count   = 0;
int  track_allocs = 0;
long alloc_by_bucket[8] = {0};

long stage_alloc_count[FOP_STAGE__COUNT] = {0};
long stage_alloc_bytes[FOP_STAGE__COUNT] = {0};

/* Internal helper called by the inline allocators in fop.h. Not part of the
 * public API. Kept non-static because the inlines in the header need to call it. */
int cfop_size_to_bucket_(size_t sz) {
    if (sz <= 16)   return 0;
    if (sz <= 32)   return 1;
    if (sz <= 64)   return 2;
    if (sz <= 128)  return 3;
    if (sz <= 256)  return 4;
    if (sz <= 1024) return 5;
    if (sz <= 4096) return 6;
    return 7;
}

void fop_set_error(error_context_t *ec, fop_status_t s, const char *stage,
                   int line, int col, const char *fmt, ...) {
    if (!ec) return;
    ec->last_status = s;
    ec->stage = stage;
    ec->line = line;
    ec->col = col;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ec->message, sizeof(ec->message), fmt, ap);
    va_end(ap);
}
