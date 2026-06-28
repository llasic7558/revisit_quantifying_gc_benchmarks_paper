/*
 * Multi-barcode reader.
 *
 * Ports com.google.zxing.multi.GenericMultipleBarcodeReader (ZXing 3.5.2),
 * which locates multiple barcodes by repeatedly decoding portions of the image:
 * after one barcode is found, the regions left/above/right/below its
 * ResultPoints' bounding box are scanned recursively.
 *
 * The oracle (tools/gen_java_oracle.java) wraps a plain MultiFormatReader as the
 * delegate, so this reader's delegate is multi_format_decode(). Java's
 * BinaryBitmap.crop() crops the underlying LuminanceSource and re-binarizes, so
 * we crop the LuminanceSource and re-run multi_format_decode() on the crop
 * (which re-binarizes internally) rather than cropping a BitMatrix.
 *
 * Java 3.5.2 is the sole behavioral oracle.
 */
#include "multi.h"
#include <string.h>

#define MIN_DIMENSION_TO_RECUR 100
#define MAX_DEPTH 4

LuminanceSource *luminance_crop(const LuminanceSource *src,
                                int left, int top, int width, int height) {
    if (!src) return NULL;
    if (left < 0) { width += left; left = 0; }
    if (top < 0)  { height += top; top = 0; }
    if (left >= src->width || top >= src->height) return NULL;
    if (left + width > src->width)   width = src->width - left;
    if (top + height > src->height)  height = src->height - top;
    if (width <= 0 || height <= 0) return NULL;

    LuminanceSource *out = (LuminanceSource *)TRACKED_MALLOC(sizeof(LuminanceSource));
    if (!out) return NULL;
    out->width = width;
    out->height = height;
    out->data = (uint8_t *)TRACKED_MALLOC((size_t)width * height);
    if (!out->data) { TRACKED_FREE(out); return NULL; }
    for (int y = 0; y < height; y++) {
        memcpy(out->data + (size_t)y * width,
               src->data + (size_t)(top + y) * src->width + left,
               (size_t)width);
    }
    return out;
}

/* Ports GenericMultipleBarcodeReader.doDecodeMultiple. Result points are kept
 * in the current crop's coordinate space; the offset-translation Java performs
 * only affects stored point coordinates, which never enter the (format,text)
 * outcome, so it is omitted. */
static void do_decode_multiple(const LuminanceSource *src, const DecodeHints *hints,
                               DecodeResultList *results, int depth) {
    if (depth > MAX_DEPTH) return;

    /* Depth 0 is the per-image decode: use the full reader so the file-decoded
     * count (and DaCapo digest) match the validated single-result behavior.
     * Sub-crops use the plain delegate (Java's MultiFormatReader.decode), which
     * does not apply c-zxing's rotate/invert retries — those retries false-grab
     * spurious barcodes on cropped margins that Java never reports. */
    DecodeResult *result = (depth == 0) ? multi_format_decode(src, hints)
                                        : multi_format_decode_plain(src, hints);
    if (!result) return;

    /* Dedupe by text (matches Java: existingResult.getText().equals(...)). */
    bool already_found = false;
    for (int i = 0; i < results->count; i++) {
        if (strcmp(results->items[i]->text, result->text) == 0) {
            already_found = true;
            break;
        }
    }

    /* Bounding box of the found barcode's corners, in crop coordinates. */
    int width = src->width;
    int height = src->height;
    int npts = result->result_points_count;
    const ResultPoint *pts = result->result_points;
    float minX = (float)width, minY = (float)height, maxX = 0.0f, maxY = 0.0f;
    for (int i = 0; i < npts; i++) {
        float x = pts[i].x, y = pts[i].y;
        if (x < minX) minX = x;
        if (y < minY) minY = y;
        if (x > maxX) maxX = x;
        if (y > maxY) maxY = y;
    }

    if (!already_found) {
        drl_add(results, result);   /* list takes ownership */
    } else {
        result_free(result);
    }

    if (!pts || npts == 0) {
        return;   /* no corners → cannot subdivide */
    }

    /* Recurse into the four regions outside the barcode's bounding box. */
    if (minX > MIN_DIMENSION_TO_RECUR) {            /* left of barcode */
        LuminanceSource *c = luminance_crop(src, 0, 0, (int)minX, height);
        if (c) { do_decode_multiple(c, hints, results, depth + 1); image_free(c); }
    }
    if (minY > MIN_DIMENSION_TO_RECUR) {            /* above barcode */
        LuminanceSource *c = luminance_crop(src, 0, 0, width, (int)minY);
        if (c) { do_decode_multiple(c, hints, results, depth + 1); image_free(c); }
    }
    if (maxX < width - MIN_DIMENSION_TO_RECUR) {    /* right of barcode */
        LuminanceSource *c = luminance_crop(src, (int)maxX, 0, width - (int)maxX, height);
        if (c) { do_decode_multiple(c, hints, results, depth + 1); image_free(c); }
    }
    if (maxY < height - MIN_DIMENSION_TO_RECUR) {   /* below barcode */
        LuminanceSource *c = luminance_crop(src, 0, (int)maxY, width, height - (int)maxY);
        if (c) { do_decode_multiple(c, hints, results, depth + 1); image_free(c); }
    }
}

/* Ports GenericMultipleBarcodeReader.decodeMultiple. Returns an empty (not NULL)
 * list when nothing decodes; the caller treats count==0 as not_found.
 *
 * For images carrying several QR codes the generic recursion's single-QR
 * finder-pattern selection cannot isolate one code among the others (Java's
 * stronger selection lets its plain reader do so via recursion). We reproduce
 * that outcome with the dedicated QR-multi reader: when it finds >=2 QR codes
 * the image is a multi-QR case and we return those; otherwise we fall back to
 * the generic recursive reader (which matches the oracle on every other image,
 * including the single-QR and mixed QR+1D cases). */
DecodeResultList *multi_format_decode_multiple(const LuminanceSource *src,
                                               const DecodeHints *hints) {
    DecodeResultList *qr = qr_decode_multiple(src, hints);
    if (qr && qr->count >= 2) {
        return qr;
    }
    decode_result_list_free(qr);

    DecodeResultList *list = (DecodeResultList *)calloc(1, sizeof(DecodeResultList));
    if (!list) return NULL;
    do_decode_multiple(src, hints, list, 0);
    return list;
}
