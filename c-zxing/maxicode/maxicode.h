#ifndef MAXICODE_H
#define MAXICODE_H

#include "../zxing.h"

/*
 * Internal interface for the MaxiCode reader + decoder, ported from
 * com.google.zxing.maxicode.{MaxiCodeReader, decoder.Decoder,
 * decoder.BitMatrixParser, decoder.DecodedBitStreamParser} (ZXing 3.5.2).
 *
 * MaxiCode is fixed-geometry: the reader does NOT perform detection or
 * perspective correction. It assumes the passed BitMatrix is the cropped,
 * unrotated symbol (PURE_BARCODE) and samples the 30x33 module grid from the
 * symbol's enclosing rectangle (MaxiCodeReader.extractPureBits).
 */

/* Top-level entry. Samples the symbol, runs the decoder, and returns the
 * decoded text as malloc'd UTF-8 (caller frees), or NULL when Java would
 * throw NotFound / Format / Checksum. */
char *maxicode_decode_matrix(const BitMatrix *image);

/* MaxiCodeReader.extractPureBits: returns a 30x33 BitMatrix sampled from the
 * symbol's enclosing rectangle, or NULL (Java NotFoundException). */
BitMatrix *maxicode_extract_pure_bits(const BitMatrix *image);

/* decoder.Decoder.decode: takes the 30x33 sampled grid, runs RS correction
 * and the bitstream parser. Returns malloc'd UTF-8 text or NULL. */
char *maxicode_decode_bits(const BitMatrix *bits);

#endif /* MAXICODE_H */
