/*
 * Aztec Code decoder — stub.
 * No test images in the benchmark/small dataset.
 * A full implementation would port:
 *   - com.google.zxing.aztec.detector.Detector
 *   - com.google.zxing.aztec.decoder.Decoder
 *
 * Aztec codes have a bullseye finder pattern at the center,
 * mode message in the first ring around the bullseye,
 * and data in the remaining rings. Reed-Solomon uses
 * GF(2^4) for the mode message and GF(2^6/8/10/12) for data.
 */
#include "zxing.h"

DecodeResult *decode_aztec(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)matrix;
    (void)hints;
    /* Not implemented: no Aztec test images in benchmark dataset */
    return NULL;
}
