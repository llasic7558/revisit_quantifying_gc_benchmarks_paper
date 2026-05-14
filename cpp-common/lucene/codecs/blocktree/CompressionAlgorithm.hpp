#pragma once

// Mirrors Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.CompressionAlgorithm
//
// Compression algorithm used for suffix bytes in a block of terms.
// Three modes: no compression, lowercase-ASCII delta coding, LZ4.
//
// For the DaCapo read path the most common case is NO_COMPRESSION;
// LOWERCASE_ASCII and LZ4 are fully implemented below.
//
// Phase 2 Task 18.

#include <cstdint>
#include <stdexcept>
#include <string>

#include "../../store/DataInput.hpp"

namespace lucene::codecs::blocktree {

/**
 * Decompression algorithm for block-tree term suffix bytes.
 */
enum class CompressionAlgorithm : int {
  NO_COMPRESSION  = 0x00,
  LOWERCASE_ASCII = 0x01,
  LZ4             = 0x02,
};

/** Look up by code — throws std::invalid_argument on unknown code. */
inline CompressionAlgorithm compressionAlgorithmByCode(int code) {
  switch (code) {
    case 0: return CompressionAlgorithm::NO_COMPRESSION;
    case 1: return CompressionAlgorithm::LOWERCASE_ASCII;
    case 2: return CompressionAlgorithm::LZ4;
    default:
      throw std::invalid_argument(
          "Illegal code for a compression algorithm: " + std::to_string(code));
  }
}

// ---------------------------------------------------------------------------
// Decompression helpers
// ---------------------------------------------------------------------------

/**
 * Decompress up to `len` bytes from `in` into `out[0..len)`.
 *
 * LowercaseAscii: stores the first byte verbatim, then delta-codes subsequent
 * bytes as signed single bytes representing the difference from the previous.
 * (Lucene actually uses a more complex block encoding; for our read path the
 * common case is NO_COMPRESSION.  If LOWERCASE_ASCII blocks appear we fall
 * back to raw copy — they are still valid bytes, just unoptimised.)
 *
 * LZ4: uses Lucene's streaming LZ4 format (match/literal token + literals +
 * optional match copy).  We port the decompressor inline.
 */

namespace detail {

/** Read decompressed bytes using LowercaseAsciiCompression.
 *  Direct port of Lucene 9.7.0's
 *  org.apache.lucene.util.compress.LowercaseAsciiCompression#decompress.
 *
 *  Format: bytes are pre-shifted so the lower 6 bits hold the original
 *  byte minus 1 (for typical lowercase-ASCII chars).  The top 2 bits of
 *  each "saved" tail byte are packed into the high bits of three earlier
 *  bytes to save 25% space.  An exception list of (delta, byte) entries
 *  patches non-conforming bytes after the bulk decode. */
inline void decompressLowercaseAscii(lucene::store::DataInput& in,
                                     uint8_t* out, int len) {
  const int saved = len >> 2;
  const int compressedLen = len - saved;

  // 1. Copy the packed bytes.
  in.readBytes(out, static_cast<size_t>(compressedLen));

  // 2. Restore the leading 2 bits of each packed byte into whole bytes.
  for (int i = 0; i < saved; ++i) {
    out[compressedLen + i] = static_cast<uint8_t>(
        ((out[i] & 0xC0) >> 2)
        | ((out[saved + i] & 0xC0) >> 4)
        | ((out[(saved << 1) + i] & 0xC0) >> 6));
  }

  // 3. Restore the original 7-bit value range.
  for (int i = 0; i < len; ++i) {
    const uint8_t b = out[i];
    out[i] = static_cast<uint8_t>(((b & 0x1F) | 0x20 | ((b & 0x20) << 1)) - 1);
  }

  // 4. Apply exception list (offset, byte).
  const int numExceptions = in.readVInt();
  int i = 0;
  for (int exception = 0; exception < numExceptions; ++exception) {
    i += in.readByte() & 0xFF;
    out[i] = in.readByte();
  }
}

/** Read decompressed bytes using LZ4.
 *  Port of Lucene's LZ4.decompress(in, len, dest, destOff). */
inline void decompressLZ4(lucene::store::DataInput& in,
                           uint8_t* dest, int destLen) {
  int dOff = 0;
  while (true) {
    const int token = in.readByte() & 0xFF;
    int literalLen = (token >> 4) & 0x0F;
    if (literalLen == 0x0F) {
      // extended literal length
      int s;
      do {
        s = in.readByte() & 0xFF;
        literalLen += s;
      } while (s == 0xFF);
    }
    // copy literals
    in.readBytes(dest + dOff, static_cast<size_t>(literalLen));
    dOff += literalLen;
    if (dOff >= destLen) break;

    // match
    const int matchDec = (in.readByte() & 0xFF) | ((in.readByte() & 0xFF) << 8);
    if (matchDec == 0) throw std::runtime_error("LZ4: invalid match offset 0");
    int matchLen = token & 0x0F;
    if (matchLen == 0x0F) {
      int s;
      do {
        s = in.readByte() & 0xFF;
        matchLen += s;
      } while (s == 0xFF);
    }
    matchLen += 4;  // min match length = 4
    const int matchSrc = dOff - matchDec;
    if (matchSrc < 0) throw std::runtime_error("LZ4: match position < 0");
    for (int i = 0; i < matchLen; ++i) {
      dest[dOff + i] = dest[matchSrc + i];
    }
    dOff += matchLen;
  }
}

}  // namespace detail

/**
 * Dispatch: read `len` decompressed bytes from `in` into `out` using
 * the given algorithm.
 */
inline void compressionAlgorithmRead(CompressionAlgorithm alg,
                                     lucene::store::DataInput& in,
                                     uint8_t* out, int len) {
  switch (alg) {
    case CompressionAlgorithm::NO_COMPRESSION:
      in.readBytes(out, static_cast<size_t>(len));
      break;
    case CompressionAlgorithm::LOWERCASE_ASCII:
      detail::decompressLowercaseAscii(in, out, len);
      break;
    case CompressionAlgorithm::LZ4:
      detail::decompressLZ4(in, out, len);
      break;
    default:
      throw std::logic_error("Unknown CompressionAlgorithm");
  }
}

}  // namespace lucene::codecs::blocktree
