/*
 * Aztec Code decoder dispatcher.
 *
 * Mirrors com.google.zxing.aztec.AztecReader: run the detector on the
 * un-mirrored image first, then (if that fails to decode) on the mirrored
 * image. Detection + grid sampling live in aztec/aztec_detector.c; the
 * high-level table-driven decode in aztec/aztec_decoder.c.
 */
#include "zxing.h"
#include "aztec/aztec.h"

static DecodeResult *try_orientation(const BitMatrix *matrix, bool mirror) {
    AztecDetectorResult *ddr = aztec_detect(matrix, mirror);
    if (!ddr) return NULL;
    char *text = aztec_decode_bits(ddr);
    aztec_detector_result_free(ddr);
    if (!text) return NULL;
    DecodeResult *r = result_create(FORMAT_AZTEC, text);
    free(text);
    return r;
}

DecodeResult *decode_aztec(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)hints;
    DecodeResult *r = try_orientation(matrix, false);
    if (!r) r = try_orientation(matrix, true);
    return r;
}
