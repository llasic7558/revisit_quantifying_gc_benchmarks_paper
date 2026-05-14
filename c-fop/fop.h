#ifndef CFOP_FOP_H
#define CFOP_FOP_H

/* fop.h — project umbrella header: every c-fop TU includes this. */

#include <string.h>    /* memset for fop_error_init */
#include <stdint.h>    /* fixed-width types used by every module */
#include <stdbool.h>   /* bool used by every module */
#include <stddef.h>    /* size_t */

/* Printf format-check attribute (GCC/Clang). */
#if defined(__GNUC__) || defined(__clang__)
#  define CFOP_PRINTF(fi, ai) __attribute__((format(printf, fi, ai)))
#else
#  define CFOP_PRINTF(fi, ai)
#endif

/* ======================================================================
 * Allocation tracking — shared with other c-* benchmarks.
 *
 * Production code MUST go through the TRACKED_* macros (or STAGE_MALLOC
 * for stage-attributed allocations). Direct malloc/free is forbidden
 * outside alloc_track.c itself.
 *
 * Fast-path design: when track_allocs == 0, the inline functions below
 * compile to a direct call to libc malloc/calloc/etc with no counter
 * updates and no function-call indirection.
 * ====================================================================== */

extern long alloc_count;
extern long alloc_bytes;
extern long free_count;
extern int  track_allocs;
extern long alloc_by_bucket[8];

#define FOP_STAGE_XML      0
#define FOP_STAGE_FO_TREE  1
#define FOP_STAGE_PROPS    2
#define FOP_STAGE_LAYOUT   3
#define FOP_STAGE_RENDER   4
#define FOP_STAGE_PDF      5
#define FOP_STAGE__COUNT   6

extern long stage_alloc_count[FOP_STAGE__COUNT];
extern long stage_alloc_bytes[FOP_STAGE__COUNT];

/* Internal helper, definition in alloc_track.c. Not part of the public API —
 * only the TRACKED_* / STAGE_* macros should call it, which they do via the
 * inline functions below. */
int cfop_size_to_bucket_(size_t sz);

/* The actual allocator wrappers. stdlib.h is included here (not at the top
 * of the header) so the umbrella stays minimal for TUs that only need types. */
#include <stdlib.h>

static inline void *cfop_tracked_malloc(size_t sz) {
    void *p = malloc(sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long)sz;
        alloc_by_bucket[cfop_size_to_bucket_(sz)]++;
    }
    return p;
}

static inline void *cfop_tracked_calloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    if (track_allocs && p) {
        size_t total = n * sz;
        alloc_count++;
        alloc_bytes += (long)total;
        alloc_by_bucket[cfop_size_to_bucket_(total)]++;
    }
    return p;
}

static inline void *cfop_tracked_realloc(void *p, size_t sz) {
    void *r = realloc(p, sz);
    if (track_allocs && r) {
        alloc_count++;
        alloc_bytes += (long)sz;
        alloc_by_bucket[cfop_size_to_bucket_(sz)]++;
    }
    return r;
}

static inline char *cfop_tracked_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char *p = (char *)cfop_tracked_malloc(len);
    if (p) memcpy(p, s, len);
    return p;
}

static inline void cfop_tracked_free(void *p) {
    if (track_allocs && p) free_count++;
    free(p);
}

static inline void *cfop_stage_malloc(int stage, size_t sz) {
    void *p = cfop_tracked_malloc(sz);
    if (p && track_allocs && stage >= 0 && stage < FOP_STAGE__COUNT) {
        stage_alloc_count[stage]++;
        stage_alloc_bytes[stage] += (long)sz;
    }
    return p;
}

static inline void *cfop_stage_calloc(int stage, size_t n, size_t sz) {
    void *p = cfop_tracked_calloc(n, sz);
    if (p && track_allocs && stage >= 0 && stage < FOP_STAGE__COUNT) {
        stage_alloc_count[stage]++;
        stage_alloc_bytes[stage] += (long)(n * sz);
    }
    return p;
}

#define TRACKED_MALLOC(sz)         cfop_tracked_malloc((sz))
#define TRACKED_CALLOC(n, sz)      cfop_tracked_calloc((n), (sz))
#define TRACKED_REALLOC(p, sz)     cfop_tracked_realloc((p), (sz))
#define TRACKED_STRDUP(s)          cfop_tracked_strdup((s))
#define TRACKED_FREE(p)            cfop_tracked_free((p))
#define STAGE_MALLOC(stage, sz)    cfop_stage_malloc((stage), (sz))
#define STAGE_CALLOC(stage, n, sz) cfop_stage_calloc((stage), (n), (sz))

/* ======================================================================
 * Status codes returned from every public module function that can fail.
 * Mirrors the design doc §7.2.
 * ====================================================================== */

typedef enum {
    FOP_OK = 0,
    FOP_ERR_IO,
    FOP_ERR_XML_SYNTAX,
    FOP_ERR_FO_INVALID,
    FOP_ERR_FO_UNSUPPORTED,
    FOP_ERR_LAYOUT,
    FOP_ERR_FONT_NOT_FOUND,
    FOP_ERR_IMAGE_DECODE,
    FOP_ERR_PDF_INTERNAL,
    FOP_ERR_OOM,
    FOP_ERR_SVG_SYNTAX
} fop_status_t;

typedef struct error_context {
    char         message[512];
    int          line;
    int          col;
    const char  *file_path;
    const char  *stage;
    fop_status_t last_status;
} error_context_t;

void fop_set_error(error_context_t *ec, fop_status_t s, const char *stage,
                   int line, int col, const char *fmt, ...) CFOP_PRINTF(6, 7);

/* Convenience: clear an error_context_t to zero state. */
static inline void fop_error_init(error_context_t *ec) {
    if (ec) memset(ec, 0, sizeof(*ec));
}

#endif /* CFOP_FOP_H */
