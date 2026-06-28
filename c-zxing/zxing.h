#ifndef ZXING_H
#define ZXING_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <stdatomic.h>

/* ── Barcode Formats ─────────────────────────────────────────────── */

typedef enum {
    FORMAT_UPC_A, FORMAT_UPC_E, FORMAT_EAN_13, FORMAT_EAN_8,
    FORMAT_CODE_39, FORMAT_CODE_93, FORMAT_CODE_128,
    FORMAT_CODABAR, FORMAT_ITF,
    FORMAT_RSS_14, FORMAT_RSS_EXPANDED,
    FORMAT_QR_CODE, FORMAT_DATA_MATRIX, FORMAT_AZTEC,
    FORMAT_PDF_417, FORMAT_MAXICODE,
    FORMAT_UNKNOWN
} BarcodeFormat;

static inline const char *format_name(BarcodeFormat f) {
    static const char *names[] = {
        "UPC_A","UPC_E","EAN_13","EAN_8",
        "CODE_39","CODE_93","CODE_128",
        "CODABAR","ITF","RSS_14","RSS_EXPANDED",
        "QR_CODE","DATA_MATRIX","AZTEC",
        "PDF_417","MAXICODE","UNKNOWN"
    };
    return names[f <= FORMAT_UNKNOWN ? f : FORMAT_UNKNOWN];
}

/* ── Core Data Structures ────────────────────────────────────────── */

typedef struct {
    uint32_t *bits;     /* packed bit storage, 32 bits per word */
    int width, height;
    int row_size;       /* number of uint32_t per row = (width+31)/32 */
} BitMatrix;

typedef struct {
    uint32_t *bits;
    int size;           /* number of bits */
    int capacity;       /* allocated words */
} BitArray;

typedef struct {
    uint8_t *data;      /* grayscale luminance values */
    int width, height;
} LuminanceSource;

typedef struct ResultPoint ResultPoint;

typedef struct {
    char *text;         /* decoded text, heap-allocated, caller frees */
    uint8_t *raw_bytes; /* raw byte data, may be NULL */
    int raw_len;
    BarcodeFormat format;
    ResultPoint *result_points;  /* heap-allocated, may be NULL */
    int result_points_count;
} DecodeResult;

/* ── Java ZXing wrapper objects (allocated per multi_format_decode call) ─ */

/* Mirrors com.google.zxing.ResultPoint */
struct ResultPoint {
    float x;
    float y;
};

/* Mirrors com.google.zxing.Binarizer hierarchy.
 * type: 0 = HybridBinarizer, 1 = GlobalHistogramBinarizer */
typedef struct {
    int type;
    const LuminanceSource *source;
} Binarizer;

/* Mirrors com.google.zxing.BinaryBitmap. Holds a Binarizer reference. */
typedef struct {
    Binarizer *binarizer;
} BinaryBitmap;

/* Mirrors com.google.zxing.Reader (one struct per reader instance pooled
 * by MultiFormatReader). type indicates which format reader this is. */
typedef enum {
    READER_MULTI_ONE_D,
    READER_QR_CODE,
    READER_DATA_MATRIX,
    READER_AZTEC,
    READER_PDF417,
    READER_MAXICODE,
} ReaderType;

typedef struct {
    ReaderType type;
} Reader;

/* Mirrors com.google.zxing.oned.MultiFormatOneDReader's internal Vector<Reader>
 * — one entry per enabled 1D format. */
typedef struct {
    Reader **subreaders;   /* heap-allocated array of Reader* */
    int count;
} MultiFormatOneDReader;

/* ── Decode hints ────────────────────────────────────────────────── */

typedef struct {
    bool try_harder;
    bool formats[FORMAT_UNKNOWN]; /* which formats to try */
} DecodeHints;

/* ── BitMatrix functions (bit_matrix.c) ──────────────────────────── */

BitMatrix *bm_create(int width, int height);
void       bm_free(BitMatrix *m);
bool       bm_get(const BitMatrix *m, int x, int y);
void       bm_set(BitMatrix *m, int x, int y);
void       bm_unset(BitMatrix *m, int x, int y);
void       bm_flip_xy(BitMatrix *m, int x, int y);
void       bm_flip_all(BitMatrix *m);
void       bm_clear(BitMatrix *m);
void       bm_set_region(BitMatrix *m, int left, int top, int w, int h);
void       bm_get_row(const BitMatrix *m, int y, BitArray *row);
void       bm_set_row(BitMatrix *m, int y, const BitArray *row);
void       bm_rotate90(BitMatrix *m);
void       bm_rotate180(BitMatrix *m);
void       bm_mirror(BitMatrix *m); /* transpose: swap x,y */
BitMatrix *bm_clone(const BitMatrix *m);

/* BitArray functions */
BitArray  *ba_create(int size);
void       ba_free(BitArray *a);
bool       ba_get(const BitArray *a, int i);
void       ba_set(BitArray *a, int i);
void       ba_flip(BitArray *a, int i);
int        ba_next_set(const BitArray *a, int from);
int        ba_next_unset(const BitArray *a, int from);
void       ba_clear(BitArray *a);
void       ba_reverse(BitArray *a);
void       ba_append_bit(BitArray *a, bool bit);
void       ba_append_bits(BitArray *a, int value, int num_bits);

/* ── Image loading (image_loader.c) ──────────────────────────────── */

LuminanceSource *image_load(const char *path);
void             image_free(LuminanceSource *src);

/* ── Binarizer (binarizer.c) ─────────────────────────────────────── */

BitMatrix *hybrid_binarize(const LuminanceSource *src);
BitMatrix *global_histogram_binarize(const LuminanceSource *src);
bool       global_histogram_row(const LuminanceSource *src, int y, BitArray *row);

/* ── Reed-Solomon (reed_solomon.c) ───────────────────────────────── */

typedef struct {
    int *exp_table;
    int *log_table;
    int size;       /* field size (e.g. 256, 64, 16, 1024, 4096) */
    int primitive;
    int gen_base;
} GaloisField;

/* Pre-defined fields (initialized on first use) */
GaloisField *gf_qr_code(void);         /* primitive=0x11D, genBase=0, size=256 */
GaloisField *gf_data_matrix(void);     /* primitive=0x12D, genBase=1, size=256 */
GaloisField *gf_aztec_data_6(void);    /* primitive=0x43,  genBase=1, size=64 */
GaloisField *gf_aztec_data_8(void);    /* primitive=0x12D, genBase=1, size=256 */
GaloisField *gf_aztec_data_10(void);   /* primitive=0x409, genBase=1, size=1024 */
GaloisField *gf_aztec_data_12(void);   /* primitive=0x1069,genBase=1, size=4096 */
GaloisField *gf_aztec_param(void);     /* primitive=0x13,  genBase=1, size=16 */
GaloisField *gf_maxicode(void);        /* primitive=0x43,  genBase=1, size=64 */

int  gf_exp(const GaloisField *gf, int a);
int  gf_log(const GaloisField *gf, int a);
int  gf_multiply(const GaloisField *gf, int a, int b);
int  gf_inverse(const GaloisField *gf, int a);

/* Decode: modifies received[] in place, returns 0 on success, -1 on error */
int  rs_decode(const GaloisField *gf, int *received, int len, int num_ec);

/* PDF417 uses GF(929), separate implementation */
int  rs_decode_pdf417(int *received, int len, int num_ec);

/* ── 1D Barcode Detection (detector_1d.c) ────────────────────────── */

bool record_pattern(const BitArray *row, int start, int *counters, int len);
void record_pattern_reverse(const BitArray *row, int start, int *counters, int len);
float pattern_match_variance(const int *counters, const int *pattern, int len, float max_individual);

DecodeResult *detect_1d(const BitMatrix *matrix, const DecodeHints *hints);
DecodeResult *detect_1d_global_histogram(const LuminanceSource *src, const DecodeHints *hints);

/* ── 1D Format Decoders ──────────────────────────────────────────── */
/* Each returns a DecodeResult* on success, NULL on failure. Caller frees. */

/* decode_upc_ean.c */
DecodeResult *decode_ean13_row(int row_number, const BitArray *row);
DecodeResult *decode_ean8_row(int row_number, const BitArray *row);
DecodeResult *decode_upca_row(int row_number, const BitArray *row);
DecodeResult *decode_upce_row(int row_number, const BitArray *row);

/* decode_code128.c */
DecodeResult *decode_code128_row(int row_number, const BitArray *row);

/* decode_code39.c */
DecodeResult *decode_code39_row(int row_number, const BitArray *row);

/* decode_code93.c */
DecodeResult *decode_code93_row(int row_number, const BitArray *row);

/* decode_codabar.c */
DecodeResult *decode_codabar_row(int row_number, const BitArray *row);

/* decode_itf.c */
DecodeResult *decode_itf_row(int row_number, const BitArray *row);

/* decode_rss.c */
DecodeResult *decode_rss14_row(int row_number, const BitArray *row);
DecodeResult *decode_rss_expanded_row(int row_number, const BitArray *row);
/* Resets the RSS Expanded stacked-row accumulator; call once per image
 * (mirrors RSSExpandedReader.reset()). */
void          decode_rss_reset(void);

/* ── 2D Format Decoders ──────────────────────────────────────────── */

DecodeResult *decode_qr(const BitMatrix *matrix, const DecodeHints *hints);

/* Multi-QR support (decode_qr.c): collect all finder-pattern candidates and
 * decode a single QR from a chosen group. Used by multi/multi_qrcode_reader.c. */
typedef struct { float x, y, module_size; } QRFinderPattern;
int qr_collect_finder_candidates(const BitMatrix *m, QRFinderPattern *out, int max_out);
DecodeResult *qr_decode_from_patterns(const BitMatrix *m, const QRFinderPattern fp[3]);
DecodeResult *decode_datamatrix(const BitMatrix *matrix, const DecodeHints *hints);
DecodeResult *decode_aztec(const BitMatrix *matrix, const DecodeHints *hints);
DecodeResult *decode_pdf417(const BitMatrix *matrix, const DecodeHints *hints);
DecodeResult *decode_maxicode(const BitMatrix *matrix, const DecodeHints *hints);

/* ── Multi-format reader (multi_format_reader.c) ─────────────────── */

DecodeResult *multi_format_decode(const LuminanceSource *src, const DecodeHints *hints);
/* Plain decode (no rotate/invert retries) = Java's MultiFormatReader.decode,
 * the delegate the multi-barcode reader recurses with. */
DecodeResult *multi_format_decode_plain(const LuminanceSource *src, const DecodeHints *hints);

/* ── Multi-barcode reader (multi/multi_barcode_reader.c) ─────────── */

/* A list of decoded results for a single image. Mirrors the result set that
 * Java's GenericMultipleBarcodeReader returns. Owned; freed by
 * decode_result_list_free. */
typedef struct {
    DecodeResult **items;   /* owned; freed by decode_result_list_free */
    int count;
    int capacity;
} DecodeResultList;

/* Decode every barcode in the image (mirrors Java's
 * GenericMultipleBarcodeReader.decodeMultiple via MultipleBarcodeReader).
 * Returns NULL or an empty list when nothing decodes. Caller frees. */
DecodeResultList *multi_format_decode_multiple(const LuminanceSource *src,
                                               const DecodeHints *hints);
void decode_result_list_free(DecodeResultList *list);
/* Append a result to a list (grows as needed). Takes ownership of r. */
void drl_add(DecodeResultList *list, DecodeResult *r);

/* ── Result helpers ──────────────────────────────────────────────── */

static inline DecodeResult *result_create(BarcodeFormat fmt, const char *text) {
    DecodeResult *r = (DecodeResult *)malloc(sizeof(DecodeResult));
    if (!r) return NULL;
    r->format = fmt;
    r->text = strdup(text);
    r->raw_bytes = NULL;
    r->raw_len = 0;
    r->result_points = NULL;
    r->result_points_count = 0;
    return r;
}

static inline DecodeResult *result_create_bytes(BarcodeFormat fmt, const char *text,
                                                 const uint8_t *bytes, int len) {
    DecodeResult *r = result_create(fmt, text);
    if (!r) return NULL;
    if (bytes && len > 0) {
        r->raw_bytes = (uint8_t *)malloc(len);
        if (r->raw_bytes) {
            memcpy(r->raw_bytes, bytes, len);
            r->raw_len = len;
        }
    }
    return r;
}

/* Attach real corner points to a result (mirrors Java's Result.resultPoints).
 * The multi-barcode reader needs true corners to compute the bounding box it
 * recurses around. Replaces any existing points. */
static inline void result_set_points(DecodeResult *r, const ResultPoint *pts, int n) {
    free(r->result_points);
    r->result_points = NULL;
    r->result_points_count = 0;
    if (n <= 0) return;
    /* Plain malloc to match result_free()'s plain free() — keeps the tracked
     * alloc/free counters balanced (result_create/result_free are untracked). */
    r->result_points = (ResultPoint *)malloc((size_t)n * sizeof(ResultPoint));
    if (r->result_points) {
        memcpy(r->result_points, pts, (size_t)n * sizeof(ResultPoint));
        r->result_points_count = n;
    }
}

static inline void result_free(DecodeResult *r) {
    if (!r) return;
    free(r->text);
    free(r->raw_bytes);
    free(r->result_points);
    free(r);
}

/* ── Allocation tracking ─────────────────────────────────────────── */

extern _Atomic long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern _Atomic long alloc_by_bucket[];
int size_to_bucket(size_t sz);

extern _Atomic long wl_images_processed;
extern _Atomic long wl_decode_attempts;
extern _Atomic long wl_decode_successes;

static inline void *tracked_malloc(size_t sz) {
    void *p = malloc(sz);
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)sz, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void *tracked_calloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)(n * sz), memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(n * sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void *tracked_realloc(void *ptr, size_t sz) {
    void *p = realloc(ptr, sz);
    if (track_allocs && p) {
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)sz, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline char *tracked_strdup(const char *s) {
    char *p = strdup(s);
    if (track_allocs && p) {
        size_t sz = strlen(s) + 1;
        atomic_fetch_add_explicit(&alloc_count, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_bytes, (long)sz, memory_order_relaxed);
        atomic_fetch_add_explicit(&alloc_by_bucket[size_to_bucket(sz)], 1, memory_order_relaxed);
    }
    return p;
}

static inline void tracked_free(void *ptr) {
    if (track_allocs && ptr)
        atomic_fetch_add_explicit(&free_count, 1, memory_order_relaxed);
    free(ptr);
}

#define TRACKED_MALLOC(sz)       (track_allocs ? tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)    (track_allocs ? tracked_calloc(n, sz) : calloc(n, sz))
#define TRACKED_REALLOC(p, sz)   (track_allocs ? tracked_realloc(p, sz) : realloc(p, sz))
#define TRACKED_STRDUP(s)        (track_allocs ? tracked_strdup(s) : strdup(s))
#define TRACKED_FREE(p)          (track_allocs ? tracked_free(p) : free(p))

/* ── BinaryBitmap / Binarizer / Reader allocation (zxing.h inline) ─── */

static inline Binarizer *binarizer_create(int type, const LuminanceSource *src) {
    Binarizer *b = (Binarizer *)TRACKED_MALLOC(sizeof(Binarizer));
    if (!b) return NULL;
    b->type = type;
    b->source = src;
    return b;
}
static inline void binarizer_free(Binarizer *b) { TRACKED_FREE(b); }

static inline BinaryBitmap *binary_bitmap_create(Binarizer *b) {
    BinaryBitmap *bb = (BinaryBitmap *)TRACKED_MALLOC(sizeof(BinaryBitmap));
    if (!bb) return NULL;
    bb->binarizer = b;
    return bb;
}
static inline void binary_bitmap_free(BinaryBitmap *bb) { TRACKED_FREE(bb); }

static inline Reader *reader_create(ReaderType type) {
    Reader *r = (Reader *)TRACKED_MALLOC(sizeof(Reader));
    if (!r) return NULL;
    r->type = type;
    return r;
}
static inline void reader_free(Reader *r) { TRACKED_FREE(r); }

/* MultiFormatOneDReader holds an array of subreaders. Currently we
 * always allocate the full set (one Reader* per enabled 1D format). */
static inline MultiFormatOneDReader *multi_one_d_reader_create(const DecodeHints *hints) {
    MultiFormatOneDReader *m = (MultiFormatOneDReader *)TRACKED_MALLOC(sizeof(MultiFormatOneDReader));
    if (!m) return NULL;
    /* Java MultiFormatOneDReader builds one subreader per enabled 1D format.
     * We mirror this — one Reader allocation per enabled 1D format. */
    BarcodeFormat one_d_formats[] = {
        FORMAT_UPC_A, FORMAT_UPC_E, FORMAT_EAN_13, FORMAT_EAN_8,
        FORMAT_CODE_39, FORMAT_CODE_93, FORMAT_CODE_128,
        FORMAT_CODABAR, FORMAT_ITF,
        FORMAT_RSS_14, FORMAT_RSS_EXPANDED
    };
    int n = (int)(sizeof(one_d_formats) / sizeof(one_d_formats[0]));
    m->subreaders = (Reader **)TRACKED_MALLOC((size_t)n * sizeof(Reader *));
    m->count = 0;
    if (!m->subreaders) { TRACKED_FREE(m); return NULL; }
    for (int i = 0; i < n; i++) {
        if (hints->formats[one_d_formats[i]]) {
            m->subreaders[m->count++] = reader_create(READER_MULTI_ONE_D);
        }
    }
    return m;
}
static inline void multi_one_d_reader_free(MultiFormatOneDReader *m) {
    if (!m) return;
    for (int i = 0; i < m->count; i++) reader_free(m->subreaders[i]);
    TRACKED_FREE(m->subreaders);
    TRACKED_FREE(m);
}

#endif /* ZXING_H */
