#ifndef AZTEC_H
#define AZTEC_H

#include "../zxing.h"

/*
 * Internal interface for the Aztec detector + decoder, ported from
 * com.google.zxing.aztec.{detector.Detector, decoder.Decoder,
 * AztecDetectorResult} (ZXing 3.5.2).
 *
 * Only the decode *outcome* matters for the per-image oracle, so the
 * ResultPoint corner array carried by Java's AztecDetectorResult is
 * omitted here — we keep only what the decoder consumes.
 */
typedef struct {
    BitMatrix *bits;     /* oriented, sampled data grid */
    bool compact;
    int nb_layers;
    int nb_datablocks;
} AztecDetectorResult;

/* Mirrors AztecReader's two-attempt logic for one orientation.
 * Returns NULL if no Aztec symbol detected (Java: NotFoundException). */
AztecDetectorResult *aztec_detect(const BitMatrix *image, bool mirror);
void aztec_detector_result_free(AztecDetectorResult *r);

/* Decoder. Returns malloc'd UTF-8 text, or NULL on FormatException. */
char *aztec_decode_bits(const AztecDetectorResult *ddr);

#endif /* AZTEC_H */
