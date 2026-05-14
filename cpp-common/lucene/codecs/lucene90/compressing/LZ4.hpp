#pragma once

// C++ port of org.apache.lucene.util.compress.LZ4 (Lucene 9.7.0).
//
// Phase 2 Task 21 (decompressor).
// Phase 4 Task 9 (FastCompressionHashTable + compress/compressWithDictionary).
//
// https://github.com/lz4/lz4/tree/dev/lib
// http://fastcompression.blogspot.fr/p/lz4.html
//
// Self-contained — does NOT link against any system lz4 library.
// Uses the same byte layout as Lucene's own LZ4 compressor so it
// round-trips correctly with data written by Lucene's StoredFields codec.

#include <cstdint>
#include <memory>
#include <vector>

#include "../../../store/DataInput.hpp"
#include "../../../store/DataOutput.hpp"

namespace lucene::codecs::lucene90::compressing {

/**
 * LZ4 compression and decompression routines.
 *
 * https://github.com/lz4/lz4/tree/dev/lib
 * http://fastcompression.blogspot.fr/p/lz4.html
 */
class LZ4 {
 public:
  LZ4() = delete;

  /** Minimum length of a back-reference match. */
  static constexpr int MIN_MATCH = 4;

  /** Maximum supported distance between two strings. */
  static constexpr int MAX_DISTANCE = 1 << 16;

  /** The last 5 bytes must be encoded as literals. */
  static constexpr int LAST_LITERALS = 5;

  /** Hash table memory usage constant for fast compression. */
  static constexpr int MEMORY_USAGE = 14;

  /**
   * Simple lossy hash table that only stores the last occurrence for each hash
   * on 2^14 bytes of memory.
   */
  class FastCompressionHashTable {
   public:
    FastCompressionHashTable();

    /**
     * Reset this hash table to compress the given content.
     * bytes: the content to compress
     * off: offset where the content starts
     * len: length of the content to compress
     */
    void reset(const uint8_t* bytes, int32_t off, int32_t len);

    /**
     * Initialize dictLen bytes to be used as a dictionary.
     */
    void initDictionary(int32_t dictLen);

    /**
     * Advance the cursor to off and return an index that stored the same 4 bytes.
     * This may only be called on strictly increasing sequences of offsets.
     * Returns -1 if no other index could be found.
     */
    int32_t get(int32_t off);

    /**
     * Return an index less than off and storing the same 4 bytes.
     * Unlike get(), it doesn't need to be called on increasing offsets.
     * Returns -1 if no other index could be found.
     */
    int32_t previous(int32_t off);

   private:
    const uint8_t* bytes_ = nullptr;
    int32_t base_ = 0;
    int32_t lastOff_ = 0;
    int32_t end_ = 0;
    int32_t hashLog_ = 0;
    std::vector<int16_t> hashTable16_;
    std::vector<int32_t> hashTable32_;
    bool use32Bit_ = false;
  };

  /**
   * Decompress at least {@code decompressedLen} bytes into
   * {@code dest[dOff .. dOff+decompressedLen)}.
   *
   * dest must be large enough to hold all decompressed data.
   * If the data was compressed with a preset dictionary the dictionary bytes
   * must already be present in dest[dOff-dictLen .. dOff).
   *
   * Returns the end position (dOff + decompressedLen) after decompression.
   *
   * Java: LZ4.decompress(DataInput, int, byte[], int)
   */
  static int decompress(lucene::store::DataInput& compressed,
                        int decompressedLen,
                        uint8_t* dest,
                        int dOff);

  /**
   * Compress bytes[off:off+len] into out using at most 16kB of memory.
   * ht shouldn't be shared across threads but can safely be reused.
   */
  static void compress(const uint8_t* bytes, int32_t off, int32_t len,
                       lucene::store::DataOutput& out,
                       FastCompressionHashTable& ht);

  /**
   * Compress bytes[dictOff+dictLen:dictOff+dictLen+len] into out using at most 16kB
   * of memory. bytes[dictOff:dictOff+dictLen] will be used as a dictionary.
   * dictLen must not be greater than MAX_DISTANCE (64kB), the maximum window size.
   * ht shouldn't be shared across threads but can safely be reused.
   */
  static void compressWithDictionary(const uint8_t* bytes, int32_t dictOff,
                                      int32_t dictLen, int32_t len,
                                      lucene::store::DataOutput& out,
                                      FastCompressionHashTable& ht);
};

}  // namespace lucene::codecs::lucene90::compressing
