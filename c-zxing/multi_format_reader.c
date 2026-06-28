/*
 * Multi-format barcode reader — tries all enabled formats in priority order.
 * Ported from ZXing 3.5.2 MultiFormatReader.java.
 *
 * Allocates per-call Java-style wrapper objects (BinaryBitmap, Binarizer,
 * per-format Readers) to match Java ZXing's allocation pattern. The decode
 * algorithms themselves are unchanged — wrappers are allocated, used as
 * pointers, and freed at exit.
 */
#include "zxing.h"

/* Core single-image decode. When extra_passes is false the rotate-90 and
 * inverted retries are skipped, matching Java's plain MultiFormatReader.decode
 * (the delegate the oracle's GenericMultipleBarcodeReader wraps). The recursive
 * multi reader uses the plain form on its sub-crops: the rotate/invert retries
 * are a non-faithful c-zxing extension that false-grabs CODE_93/DATA_MATRIX/EAN
 * on cropped margins where Java's delegate finds nothing. */
static DecodeResult *multi_format_decode_core(const LuminanceSource *src,
                                              const DecodeHints *hints,
                                              bool extra_passes) {
    /* Allocate Java-style wrapper stack for this decode pass:
     * BinaryBitmap -> Binarizer -> LuminanceSource (existing)
     * plus per-format Reader instances mirroring MultiFormatReader's
     * lazily-built reader pool. */
    Binarizer *global_binarizer = binarizer_create(1 /* GlobalHistogram */, src);
    Binarizer *hybrid_binarizer = binarizer_create(0 /* Hybrid */, src);
    BinaryBitmap *bitmap_global = binary_bitmap_create(global_binarizer);
    BinaryBitmap *bitmap_hybrid = binary_bitmap_create(hybrid_binarizer);

    MultiFormatOneDReader *one_d_reader = multi_one_d_reader_create(hints);
    Reader *qr_reader        = hints->formats[FORMAT_QR_CODE]     ? reader_create(READER_QR_CODE)     : NULL;
    Reader *dm_reader        = hints->formats[FORMAT_DATA_MATRIX] ? reader_create(READER_DATA_MATRIX) : NULL;
    Reader *aztec_reader     = hints->formats[FORMAT_AZTEC]       ? reader_create(READER_AZTEC)       : NULL;
    Reader *pdf417_reader    = hints->formats[FORMAT_PDF_417]     ? reader_create(READER_PDF417)      : NULL;
    Reader *maxicode_reader  = hints->formats[FORMAT_MAXICODE]    ? reader_create(READER_MAXICODE)    : NULL;
    (void)bitmap_global; (void)bitmap_hybrid; (void)one_d_reader;
    (void)qr_reader; (void)dm_reader; (void)aztec_reader;
    (void)pdf417_reader; (void)maxicode_reader;

    DecodeResult *result = NULL;

    /* Reset stateful 1D readers for this image (mirrors Reader.reset()).
     * RSSExpandedReader accumulates partial rows across the per-image row
     * scan for stacked symbols; that accumulator must start empty per image. */
    decode_rss_reset();

    /* 1D: per-row global histogram binarization (matches Java's getBlackRow()) */
    result = detect_1d_global_histogram(src, hints);

    /* 2D: hybrid binarizer (matches Java's getBlackMatrix()) */
    BitMatrix *matrix = NULL;
    if (!result) {
        matrix = hybrid_binarize(src);
        if (matrix) {
            if (hints->formats[FORMAT_QR_CODE])
                result = decode_qr(matrix, hints);
            if (!result && hints->formats[FORMAT_DATA_MATRIX])
                result = decode_datamatrix(matrix, hints);
            if (!result && hints->formats[FORMAT_AZTEC])
                result = decode_aztec(matrix, hints);
            if (!result && hints->formats[FORMAT_PDF_417])
                result = decode_pdf417(matrix, hints);
            if (!result && hints->formats[FORMAT_MAXICODE])
                result = decode_maxicode(matrix, hints);
        }
    }

    /* try_harder: also try 1D on hybrid matrix */
    if (!result && hints->try_harder && matrix)
        result = detect_1d(matrix, hints);

    /* try_harder: try rotated 90° for vertical barcodes */
    if (extra_passes && !result && hints->try_harder && matrix) {
        bm_rotate90(matrix);
        result = detect_1d(matrix, hints);
        bm_rotate90(matrix); bm_rotate90(matrix); bm_rotate90(matrix);
    }

    /* try_harder: try inverted (flip all bits) */
    if (extra_passes && !result && hints->try_harder && matrix) {
        bm_flip_all(matrix);
        result = detect_1d(matrix, hints);
        if (!result && hints->formats[FORMAT_QR_CODE])
            result = decode_qr(matrix, hints);
        if (!result && hints->formats[FORMAT_DATA_MATRIX])
            result = decode_datamatrix(matrix, hints);
    }

    if (matrix) bm_free(matrix);

    /* Java ZXing's Result carries a ResultPoint[] with corner positions.
     * Decoders that surface real corners (QR finder centers, 1D start/end)
     * leave them in place; the multi-barcode reader recurses around the
     * bounding box of those points. Decoders that don't yet track corners
     * leave result_points NULL, so the multi reader treats them as a single
     * non-subdividable barcode (matching the prior single-result behavior). */

    /* Free wrappers (mirrors Java GC reclaiming them after decode returns). */
    multi_one_d_reader_free(one_d_reader);
    reader_free(qr_reader);
    reader_free(dm_reader);
    reader_free(aztec_reader);
    reader_free(pdf417_reader);
    reader_free(maxicode_reader);
    binary_bitmap_free(bitmap_global);
    binary_bitmap_free(bitmap_hybrid);
    binarizer_free(global_binarizer);
    binarizer_free(hybrid_binarizer);

    return result;
}

/* Full single-image decode (with c-zxing's rotate/invert try_harder passes).
 * Used for the top-level per-image decode. */
DecodeResult *multi_format_decode(const LuminanceSource *src, const DecodeHints *hints) {
    return multi_format_decode_core(src, hints, true);
}

/* Plain single-image decode (no rotate/invert retries), matching Java's
 * MultiFormatReader.decode — the delegate the multi reader recurses with. */
DecodeResult *multi_format_decode_plain(const LuminanceSource *src, const DecodeHints *hints) {
    return multi_format_decode_core(src, hints, false);
}

/* ── DecodeResultList helpers ────────────────────────────────────── */

void drl_add(DecodeResultList *l, DecodeResult *r) {
    if (l->count >= l->capacity) {
        l->capacity = l->capacity ? l->capacity * 2 : 4;
        l->items = (DecodeResult **)realloc(l->items,
                                            (size_t)l->capacity * sizeof(DecodeResult *));
    }
    l->items[l->count++] = r;
}

void decode_result_list_free(DecodeResultList *l) {
    if (!l) return;
    for (int i = 0; i < l->count; i++) result_free(l->items[i]);
    free(l->items);
    free(l);
}

/* multi_format_decode_multiple() lives in multi/multi_barcode_reader.c, which
 * ports GenericMultipleBarcodeReader and uses multi_format_decode() as its
 * single-result delegate. */
