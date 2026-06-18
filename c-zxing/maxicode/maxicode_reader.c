/*
 * MaxiCode reader — ports com.google.zxing.maxicode.MaxiCodeReader (ZXing 3.5.2).
 *
 * MaxiCodeReader effectively always assumes PURE_BARCODE mode: it cannot detect
 * a MaxiCode in a larger scene. It takes the binarized image, finds the symbol's
 * enclosing rectangle, and samples a fixed 30x33 module grid from it.
 */
#include "maxicode.h"

#define MATRIX_WIDTH  30
#define MATRIX_HEIGHT 33

/*
 * Mirror of com.google.zxing.common.BitMatrix.getEnclosingRectangle():
 * the tightest [left, top, width, height] box containing all set bits, or
 * false if the matrix is empty (Java returns null).
 */
static bool enclosing_rectangle(const BitMatrix *m, int *out) {
    int left = m->width, top = m->height, right = -1, bottom = -1;
    for (int y = 0; y < m->height; y++) {
        for (int x = 0; x < m->width; x++) {
            if (bm_get(m, x, y)) {
                if (x < left)   left = x;
                if (x > right)  right = x;
                if (y < top)    top = y;
                if (y > bottom) bottom = y;
            }
        }
    }
    if (right < left || bottom < top) return false;
    out[0] = left;
    out[1] = top;
    out[2] = right - left + 1;
    out[3] = bottom - top + 1;
    return true;
}

/*
 * MaxiCodeReader.extractPureBits: read off the 30x33 module grid by sampling
 * module centers. The y-row index and x-column index formulas (including the
 * odd-row half-module x shift and the Math.min caps to the rectangle bounds)
 * are reproduced verbatim from ZXing 3.5.2.
 */
BitMatrix *maxicode_extract_pure_bits(const BitMatrix *image) {
    int rect[4];
    if (!enclosing_rectangle(image, rect)) return NULL;

    int left = rect[0];
    int top = rect[1];
    int width = rect[2];
    int height = rect[3];

    BitMatrix *bits = bm_create(MATRIX_WIDTH, MATRIX_HEIGHT);
    if (!bits) return NULL;

    for (int y = 0; y < MATRIX_HEIGHT; y++) {
        int iy = top + (y * height + height / 2) / MATRIX_HEIGHT;
        if (iy > height - 1) iy = height - 1;  /* Math.min(..., height - 1) */
        for (int x = 0; x < MATRIX_WIDTH; x++) {
            /* srowen: can walk off the image if left + width == right boundary,
             * so cap at width - 1. */
            int ix_off = (x * width + width / 2 + (y & 0x01) * width / 2) / MATRIX_WIDTH;
            if (ix_off > width - 1) ix_off = width - 1;
            int ix = left + ix_off;
            if (bm_get(image, ix, iy)) {
                bm_set(bits, x, y);
            }
        }
    }
    return bits;
}

char *maxicode_decode_matrix(const BitMatrix *image) {
    BitMatrix *bits = maxicode_extract_pure_bits(image);
    if (!bits) return NULL;
    char *text = maxicode_decode_bits(bits);
    bm_free(bits);
    return text;
}
