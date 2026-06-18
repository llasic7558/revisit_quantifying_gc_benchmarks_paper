/*
 * MaxiCode dispatcher — thin wrapper into the maxicode/ module.
 * Ports com.google.zxing.maxicode.MaxiCodeReader's entry point: the reader is
 * fixed-geometry (PURE_BARCODE), so it samples the symbol directly from the
 * binarized matrix. Returns a MAXICODE DecodeResult or NULL (Java NotFound /
 * Format / Checksum).
 */
#include "zxing.h"
#include "maxicode/maxicode.h"

DecodeResult *decode_maxicode(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)hints;
    char *text = maxicode_decode_matrix(matrix);
    if (!text) return NULL;
    DecodeResult *r = result_create(FORMAT_MAXICODE, text);
    free(text);
    return r;
}
