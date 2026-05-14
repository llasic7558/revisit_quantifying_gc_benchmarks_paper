#pragma once

// C++ port of org.apache.lucene.codecs.lucene90.compressing.StoredFieldsInts
// (Lucene 9.7.0).
//
// Packed-integer encoding for per-document metadata stored inside each
// compressing stored-fields chunk (numStoredFields array and offsets array).
//
// Phase 2 Task 23.

#include <cstdint>
#include <vector>

#include "../../../store/DataInput.hpp"
#include "../../../store/DataOutput.hpp"

namespace lucene::codecs::lucene90::compressing {

class StoredFieldsInts {
 public:
  StoredFieldsInts() = delete;

  /**
   * Read {@code count} integers into values[offset .. offset+count-1].
   * Values are returned as int64_t (unsigned 32-bit stored in low 32 bits).
   *
   * Mirrors StoredFieldsInts.readInts(IndexInput, int, long[], int).
   */
  static void readInts(lucene::store::DataInput& in,
                       int count,
                       std::vector<int64_t>& values,
                       int offset);

  /**
   * Write {@code count} integers from values[start .. start+count-1] to out.
   * Chooses the most compact encoding (bpv=0,8,16,32).
   *
   * Mirrors StoredFieldsInts.writeInts(int[], int, int, DataOutput).
   */
  static void writeInts(const int32_t* values, int start, int count,
                        lucene::store::DataOutput& out);

 private:
  static constexpr int BLOCK_SIZE           = 128;
  static constexpr int BLOCK_SIZE_MINUS_ONE = BLOCK_SIZE - 1;

  static void readInts8(lucene::store::DataInput& in,
                        int count,
                        std::vector<int64_t>& values,
                        int offset);

  static void readInts16(lucene::store::DataInput& in,
                         int count,
                         std::vector<int64_t>& values,
                         int offset);

  static void readInts32(lucene::store::DataInput& in,
                         int count,
                         std::vector<int64_t>& values,
                         int offset);

  static void writeInts8(lucene::store::DataOutput& out,
                         int count, const int32_t* values, int offset);
  static void writeInts16(lucene::store::DataOutput& out,
                          int count, const int32_t* values, int offset);
  static void writeInts32(lucene::store::DataOutput& out,
                          int count, const int32_t* values, int offset);
};

}  // namespace lucene::codecs::lucene90::compressing
