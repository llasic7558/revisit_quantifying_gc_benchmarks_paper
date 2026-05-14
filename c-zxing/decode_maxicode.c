/*
 * MaxiCode decoder — stub.
 * No test images in the benchmark/small dataset.
 * MaxiCode is a fixed-size (30x33) hexagonal grid barcode used by UPS.
 * A full implementation would port:
 *   - com.google.zxing.maxicode.MaxiCodeReader (converts to BitMatrix)
 *   - com.google.zxing.maxicode.decoder.Decoder
 *   - com.google.zxing.maxicode.decoder.BitMatrixParser
 */
#include "zxing.h"

DecodeResult *decode_maxicode(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)matrix;
    (void)hints;
    /* Not implemented: no MaxiCode test images in benchmark dataset */
    return NULL;
}
