#pragma once

// C++ port of org.apache.lucene.codecs.lucene90.DeflateWithPresetDictCompressionMode
// (Lucene 9.7.0), decompressor side only.
//
// Phase 2 Task 22.

#include <cstdint>
#include <vector>

#include "../../../store/DataInput.hpp"

namespace lucene::codecs::lucene90::compressing {

/**
 * Decompressor for Lucene's "BEST_COMPRESSION" (DeflateWithPresetDict) codec.
 *
 * On-disk format per chunk (written by DeflateWithPresetDictCompressor):
 *   dictLength   : VInt   — number of uncompressed dictionary bytes
 *   blockLength  : VInt   — uncompressed size of each sub-block
 *   dict payload : VInt(compressedLen) + compressedLen raw deflate bytes
 *   sub-block 0  : VInt(compressedLen) + compressedLen raw deflate bytes
 *   sub-block 1  : ...
 *   ...
 *
 * The Java implementation uses Inflater(true) — "nowrap" raw deflate (RFC
 * 1951, no zlib header/trailer).  We match that with inflateInit2(&zs, -15).
 *
 * decompress() reads dictLength+blockLength, decompresses the dict, then
 * decompresses sub-blocks until offset+length bytes of original data have
 * been recovered.  It writes exactly `length` bytes into dest[dOff..dOff+length).
 */
class DeflateDecompressor {
 public:
  DeflateDecompressor() = default;

  /**
   * Decompress a stored-fields chunk.
   *
   * @param in              DataInput positioned at the start of the chunk.
   * @param originalLength  Total uncompressed length of the chunk.
   * @param offset          Byte offset within the uncompressed chunk to start
   *                        reading from (0-based, >= 0, <= originalLength).
   * @param length          Number of uncompressed bytes to return
   *                        (offset+length <= originalLength).
   * @param dest            Output buffer; must hold at least dOff+length bytes.
   * @param dOff            Write offset into dest.
   *
   * Java: DeflateWithPresetDictDecompressor.decompress(DataInput, int, int, int, BytesRef)
   */
  void decompress(lucene::store::DataInput& in,
                  int originalLength,
                  int offset,
                  int length,
                  uint8_t* dest,
                  int dOff);

 private:
  // Scratch buffer for compressed bytes read from `in` before inflate.
  std::vector<uint8_t> compressed_;
  // Scratch buffer accumulating uncompressed output (dict + sub-blocks).
  std::vector<uint8_t> uncompressed_;

  /**
   * Read one compressed segment (dict or sub-block) from `in` and append its
   * decompressed bytes to uncompressed_.  `inflater` must already be
   * initialised/reset by the caller; after the call it is in a finished state
   * for this segment.
   *
   * Mirrors Java's doDecompress().
   */
  void doDecompress(lucene::store::DataInput& in,
                    void* inflater_ptr,
                    int appendUpTo);
};

}  // namespace lucene::codecs::lucene90::compressing
