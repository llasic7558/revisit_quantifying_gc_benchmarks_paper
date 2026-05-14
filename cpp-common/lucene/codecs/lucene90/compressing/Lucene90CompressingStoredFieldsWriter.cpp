// C++ port of org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsWriter
// (Lucene 9.7.0).
//
// Phase 4 Task 11.

#include "Lucene90CompressingStoredFieldsWriter.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <stdexcept>
#include <memory>

#include "FieldsIndexWriter.hpp"
#include "LZ4.hpp"
#include "StoredFieldsInts.hpp"
#include "../../CodecUtil.hpp"
#include "../../../index/FieldInfos.hpp"
#include "../../../index/FieldInfo.hpp"
#include "../../../index/IndexFileNames.hpp"
#include "../../../index/SegmentInfo.hpp"
#include "../../../store/DataOutput.hpp"
#include "../../../store/Directory.hpp"
#include "../../../store/IndexOutput.hpp"
#include "../../../store/IOContext.hpp"
#include "../../../IOException.hpp"

namespace lucene::codecs::lucene90::compressing {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

Lucene90CompressingStoredFieldsWriter::Lucene90CompressingStoredFieldsWriter(
    lucene::store::Directory& directory,
    const lucene::index::SegmentInfo& si,
    const std::string& segmentSuffix,
    const lucene::store::IOContext& context,
    const std::string& formatName,
    CompressionMode compressionMode,
    int32_t chunkSize,
    int32_t maxDocsPerChunk,
    int32_t blockShift)
    : segment_(si.getName()),
      compressionMode_(compressionMode),
      chunkSize_(chunkSize),
      maxDocsPerChunk_(maxDocsPerChunk),
      docBase_(0),
      numBufferedDocs_(0),
      numStoredFieldsInDoc_(0),
      numChunks_(0),
      numDirtyChunks_(0),
      numDirtyDocs_(0),
      closed_(false) {
  // Pre-allocate per-doc arrays
  numStoredFields_.resize(16, 0);
  endOffsets_.resize(16, 0);

  bool success = false;
  try {
    // Open .fdm metadata stream
    const std::string fdmName = lucene::index::IndexFileNames::segmentFileName(
        segment_, segmentSuffix, META_EXTENSION);
    metaStream_ = directory.createOutput(fdmName, context);
    lucene::codecs::CodecUtil::writeIndexHeader(
        *metaStream_,
        std::string(INDEX_CODEC_NAME) + "Meta",
        VERSION_CURRENT,
        si.getId().data(),
        segmentSuffix);

    // Open .fdt data stream
    const std::string fdtName = lucene::index::IndexFileNames::segmentFileName(
        segment_, segmentSuffix, FIELDS_EXTENSION);
    fieldsStream_ = directory.createOutput(fdtName, context);
    lucene::codecs::CodecUtil::writeIndexHeader(
        *fieldsStream_,
        formatName,
        VERSION_CURRENT,
        si.getId().data(),
        segmentSuffix);

    // Open the .fdx index writer
    indexWriter_ = std::make_unique<FieldsIndexWriter>(
        directory,
        segment_,
        segmentSuffix,
        INDEX_EXTENSION,
        INDEX_CODEC_NAME,
        si.getId().data(),
        blockShift,
        context);

    // Write chunkSize to meta stream (read back by Lucene90CompressingStoredFieldsReader)
    metaStream_->writeVInt(chunkSize_);

    success = true;
  } catch (...) {
    if (!success) {
      try { if (metaStream_) metaStream_->close(); } catch (...) {}
      try { if (fieldsStream_) fieldsStream_->close(); } catch (...) {}
      try { if (indexWriter_) indexWriter_->close(); } catch (...) {}
    }
    throw;
  }
}

// ---------------------------------------------------------------------------
// Destructor
// ---------------------------------------------------------------------------

Lucene90CompressingStoredFieldsWriter::~Lucene90CompressingStoredFieldsWriter() {
  try {
    close();
  } catch (...) {
    // Suppress exceptions in destructor
  }
}

// ---------------------------------------------------------------------------
// startDocument
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::startDocument() {
  // Nothing to do — fields accumulate via writeField, doc ends at finishDocument.
}

// ---------------------------------------------------------------------------
// finishDocument
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::finishDocument() {
  // Grow arrays if necessary (Java: ArrayUtil.oversize)
  if (numBufferedDocs_ == static_cast<int32_t>(numStoredFields_.size())) {
    int32_t newLength = numBufferedDocs_ + (numBufferedDocs_ >> 2) + 1;
    numStoredFields_.resize(static_cast<size_t>(newLength), 0);
    endOffsets_.resize(static_cast<size_t>(newLength), 0);
  }

  numStoredFields_[numBufferedDocs_] = numStoredFieldsInDoc_;
  numStoredFieldsInDoc_ = 0;
  endOffsets_[numBufferedDocs_] = static_cast<int32_t>(bufferedDocs_.size());
  ++numBufferedDocs_;

  if (triggerFlush()) {
    flush(false);
  }
}

// ---------------------------------------------------------------------------
// triggerFlush
// ---------------------------------------------------------------------------

bool Lucene90CompressingStoredFieldsWriter::triggerFlush() const {
  return static_cast<int32_t>(bufferedDocs_.size()) >= chunkSize_ ||
         numBufferedDocs_ >= maxDocsPerChunk_;
}

// ---------------------------------------------------------------------------
// writeHeader
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::writeHeader(
    int32_t docBase, int32_t numBufferedDocs,
    const int32_t* numStoredFields, const int32_t* lengths,
    bool sliced, bool dirtyChunk) {
  const int32_t slicedBit = sliced    ? 1 : 0;
  const int32_t dirtyBit  = dirtyChunk ? 2 : 0;

  fieldsStream_->writeVInt(docBase);
  fieldsStream_->writeVInt((numBufferedDocs << 2) | dirtyBit | slicedBit);

  // numStoredFields array
  if (numBufferedDocs == 1) {
    fieldsStream_->writeVInt(numStoredFields[0]);
  } else {
    StoredFieldsInts::writeInts(numStoredFields, 0, numBufferedDocs, *fieldsStream_);
  }

  // lengths array
  if (numBufferedDocs == 1) {
    fieldsStream_->writeVInt(lengths[0]);
  } else {
    StoredFieldsInts::writeInts(lengths, 0, numBufferedDocs, *fieldsStream_);
  }
}

// ---------------------------------------------------------------------------
// flush
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::flush(bool force) {
  assert(triggerFlush() != force);

  numChunks_++;
  if (force) {
    numDirtyChunks_++;
    numDirtyDocs_ += numBufferedDocs_;
  }

  indexWriter_->writeIndex(numBufferedDocs_, fieldsStream_->getFilePointer());

  // Transform endOffsets into lengths
  std::vector<int32_t> docLengths(static_cast<size_t>(numBufferedDocs_), 0);
  for (int32_t i = numBufferedDocs_ - 1; i > 0; --i) {
    docLengths[i] = endOffsets_[i] - endOffsets_[i - 1];
    assert(docLengths[i] >= 0);
  }
  docLengths[0] = endOffsets_[0];

  const int32_t totalBytes = static_cast<int32_t>(bufferedDocs_.size());
  const bool sliced = totalBytes >= 2 * chunkSize_;
  const bool dirtyChunk = force;

  writeHeader(docBase_, numBufferedDocs_, numStoredFields_.data(), docLengths.data(),
              sliced, dirtyChunk);

  // Compress buffered bytes using LZ4WithPresetDict format.
  // This format matches what Lucene90CompressingStoredFieldsReader expects.
  //
  // Format: VInt(dictLength), VInt(blockLength),
  //         VInt(compressedDictLen), data[compressedDictLen],
  //         [VInt(compressedBlockLen), data[compressedBlockLen]]* for each block,
  //         (all compressed data is already embedded above via the BufDataOutput).
  //
  // Actually the Java implementation writes the lengths first and then all the
  // compressed data at the end. Let us follow Java exactly.

  compressLZ4WithPresetDict(bufferedDocs_.data(), 0, totalBytes, *fieldsStream_, sliced);

  // Reset buffering state
  docBase_ += numBufferedDocs_;
  numBufferedDocs_ = 0;
  bufferedDocs_.reset();
}

// ---------------------------------------------------------------------------
// writeField overloads — each writes into bufferedDocs_
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::writeField(
    const lucene::index::FieldInfo& info, int value) {
  ++numStoredFieldsInDoc_;
  const int64_t infoAndBits =
      (static_cast<int64_t>(info.getFieldNumber()) << TYPE_BITS) | NUMERIC_INT;
  bufferedDocs_.writeVLong(infoAndBits);
  bufferedDocs_.writeZInt(static_cast<int32_t>(value));
}

void Lucene90CompressingStoredFieldsWriter::writeField(
    const lucene::index::FieldInfo& info, int64_t value) {
  ++numStoredFieldsInDoc_;
  const int64_t infoAndBits =
      (static_cast<int64_t>(info.getFieldNumber()) << TYPE_BITS) | NUMERIC_LONG;
  bufferedDocs_.writeVLong(infoAndBits);
  writeTLong(bufferedDocs_, value);
}

void Lucene90CompressingStoredFieldsWriter::writeField(
    const lucene::index::FieldInfo& info, float value) {
  ++numStoredFieldsInDoc_;
  const int64_t infoAndBits =
      (static_cast<int64_t>(info.getFieldNumber()) << TYPE_BITS) | NUMERIC_FLOAT;
  bufferedDocs_.writeVLong(infoAndBits);
  writeZFloat(bufferedDocs_, value);
}

void Lucene90CompressingStoredFieldsWriter::writeField(
    const lucene::index::FieldInfo& info, double value) {
  ++numStoredFieldsInDoc_;
  const int64_t infoAndBits =
      (static_cast<int64_t>(info.getFieldNumber()) << TYPE_BITS) | NUMERIC_DOUBLE;
  bufferedDocs_.writeVLong(infoAndBits);
  writeZDouble(bufferedDocs_, value);
}

void Lucene90CompressingStoredFieldsWriter::writeField(
    const lucene::index::FieldInfo& info, const uint8_t* bytes, size_t len) {
  ++numStoredFieldsInDoc_;
  const int64_t infoAndBits =
      (static_cast<int64_t>(info.getFieldNumber()) << TYPE_BITS) | BYTE_ARR;
  bufferedDocs_.writeVLong(infoAndBits);
  bufferedDocs_.writeVInt(static_cast<int32_t>(len));
  bufferedDocs_.writeBytes(bytes, len);
}

void Lucene90CompressingStoredFieldsWriter::writeField(
    const lucene::index::FieldInfo& info, const std::string& value) {
  ++numStoredFieldsInDoc_;
  const int64_t infoAndBits =
      (static_cast<int64_t>(info.getFieldNumber()) << TYPE_BITS) | STRING;
  bufferedDocs_.writeVLong(infoAndBits);
  bufferedDocs_.writeString(value);
}

// ---------------------------------------------------------------------------
// finish
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::finish(
    const lucene::index::FieldInfos& /*fieldInfos*/, int32_t numDocs) {
  if (numBufferedDocs_ > 0) {
    flush(true);
  } else {
    assert(bufferedDocs_.size() == 0);
  }

  if (docBase_ != numDocs) {
    throw std::runtime_error(
        "Wrote " + std::to_string(docBase_) +
        " docs, finish called with numDocs=" + std::to_string(numDocs));
  }

  indexWriter_->finish(numDocs, fieldsStream_->getFilePointer(), *metaStream_);

  metaStream_->writeVLong(numChunks_);
  metaStream_->writeVLong(numDirtyChunks_);
  metaStream_->writeVLong(numDirtyDocs_);
  lucene::codecs::CodecUtil::writeFooter(*metaStream_);
  lucene::codecs::CodecUtil::writeFooter(*fieldsStream_);
}

// ---------------------------------------------------------------------------
// close
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::close() {
  if (closed_) return;
  closed_ = true;

  try { if (metaStream_) { metaStream_->close(); metaStream_.reset(); } } catch (...) {}
  try { if (fieldsStream_) { fieldsStream_->close(); fieldsStream_.reset(); } } catch (...) {}
  try { if (indexWriter_) { indexWriter_->close(); indexWriter_.reset(); } } catch (...) {}
}

// ---------------------------------------------------------------------------
// compressLZ4WithPresetDict
//
// Mirrors LZ4WithPresetDictCompressor.compress() in Lucene 9.7.0.
//
// Format written to `out`:
//   VInt(dictLength)
//   VInt(blockLength)
//   VInt(compressed_dict_len)       ← length of compressed dict bytes
//   bytes[compressed_dict_len]
//   for each block:
//     VInt(compressed_block_len)    ← length of compressed block bytes
//     bytes[compressed_block_len]
//
// Wait - Java writes ALL lengths first, then copies all compressed data.
// Let's re-read: doCompress() writes to `compressed` (a ByteBuffersDataOutput),
// then appends VInt(compressedSize) to `out`. At the end, compressed.copyTo(out)
// writes all the actual compressed bytes.
//
// So the order on disk is:
//   VInt(dictLength)
//   VInt(blockLength)
//   VInt(len_of_compressed_dict)
//   VInt(len_of_compressed_block_0)
//   VInt(len_of_compressed_block_1)
//   ...
//   compressed_dict_bytes
//   compressed_block_0_bytes
//   compressed_block_1_bytes
//   ...
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::compressLZ4WithPresetDict(
    const uint8_t* bytes, int32_t off, int32_t len,
    lucene::store::IndexOutput& out, bool /*sliced*/) {
  // Mirrors LZ4WithPresetDictCompressor.compress() from Lucene 9.7.0.
  //
  // The format on disk (as expected by LZ4WithPresetDictDecompressor):
  //   VInt(dictLength)
  //   VInt(blockLength)
  //   VInt(compressedDictLen)
  //   VInt(compressedBlock0Len)
  //   VInt(compressedBlock1Len)
  //   ...
  //   all_compressed_data_bytes  (dict then blocks, concatenated)
  //
  // Java lays out a scratch buffer: scratch[0..dictLength) = dict bytes,
  // scratch[dictLength..dictLength+blockLength) = one block at a time.
  // Dict is compressed as plain LZ4.
  // Each block is compressed with dict as preset (compressWithDictionary).

  static constexpr int NUM_SUB_BLOCKS  = 10;
  static constexpr int DICT_SIZE_FACTOR = 2;

  // Guard: if len == 0, write empty (degenerate but valid) format
  if (len == 0) {
    out.writeVInt(0);  // dictLength=0
    out.writeVInt(0);  // blockLength=0
    out.writeVInt(0);  // compressedDictLen=0
    // No blocks
    return;
  }

  const int32_t dictLength  = std::min(LZ4::MAX_DISTANCE,
                                        len / (NUM_SUB_BLOCKS * DICT_SIZE_FACTOR));
  const int32_t blockLength = dictLength == len
      ? len
      : (len - dictLength + NUM_SUB_BLOCKS - 1) / NUM_SUB_BLOCKS;
  const int32_t effectiveBlockLength = blockLength > 0 ? blockLength : 1;

  out.writeVInt(dictLength);
  out.writeVInt(effectiveBlockLength);

  // Scratch buffer: [0..dictLength) = dict, [dictLength..+blockLength) = current block
  const int32_t scratchSize = dictLength + effectiveBlockLength;
  std::vector<uint8_t> scratch(static_cast<size_t>(scratchSize), 0);
  if (dictLength > 0) {
    std::memcpy(scratch.data(), bytes + off, static_cast<size_t>(dictLength));
  }

  // Compressed data accumulator (mirroring Java's `compressed` ByteBuffersDataOutput)
  BufDataOutput compressedBuf;
  LZ4::FastCompressionHashTable ht;

  // --- Compress dictionary (plain LZ4, no dict) ---
  {
    const int64_t sizeBefore = static_cast<int64_t>(compressedBuf.size());
    LZ4::compress(scratch.data(), 0, dictLength, compressedBuf, ht);
    out.writeVInt(static_cast<int32_t>(compressedBuf.size() - sizeBefore));
  }

  // --- Compress sub-blocks (with dict as preset) ---
  for (int32_t start = dictLength; start < len; start += effectiveBlockLength) {
    const int32_t l = std::min(effectiveBlockLength, len - start);
    std::memcpy(scratch.data() + dictLength, bytes + off + start, static_cast<size_t>(l));
    const int64_t sizeBefore = static_cast<int64_t>(compressedBuf.size());
    // compressWithDictionary(scratch, dictOff=0, dictLen, l, out, ht)
    // compresses scratch[dictLength..dictLength+l) using scratch[0..dictLength) as dict
    LZ4::compressWithDictionary(scratch.data(), 0, dictLength, l, compressedBuf, ht);
    out.writeVInt(static_cast<int32_t>(compressedBuf.size() - sizeBefore));
  }

  // Write all compressed bytes
  out.writeBytes(compressedBuf.data(), compressedBuf.size());
}

// ---------------------------------------------------------------------------
// Static encoding helpers
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsWriter::writeZFloat(
    lucene::store::DataOutput& out, float f) {
  int32_t intVal = static_cast<int32_t>(f);
  int32_t floatBits;
  std::memcpy(&floatBits, &f, sizeof(float));

  if (f == static_cast<float>(intVal) &&
      intVal >= -1 && intVal <= 0x7D &&
      floatBits != NEGATIVE_ZERO_FLOAT) {
    out.writeByte(static_cast<uint8_t>(0x80 | (1 + intVal)));
  } else if ((static_cast<uint32_t>(floatBits) >> 31) == 0) {
    // positive float: 4 bytes
    out.writeByte(static_cast<uint8_t>(static_cast<uint32_t>(floatBits) >> 24));
    out.writeShort(static_cast<int16_t>(static_cast<uint32_t>(floatBits) >> 8));
    out.writeByte(static_cast<uint8_t>(floatBits));
  } else {
    out.writeByte(static_cast<uint8_t>(0xFF));
    out.writeInt(floatBits);
  }
}

void Lucene90CompressingStoredFieldsWriter::writeZDouble(
    lucene::store::DataOutput& out, double d) {
  int32_t intVal = static_cast<int32_t>(d);
  int64_t doubleBits;
  std::memcpy(&doubleBits, &d, sizeof(double));

  if (d == static_cast<double>(intVal) &&
      intVal >= -1 && intVal <= 0x7C &&
      doubleBits != NEGATIVE_ZERO_DOUBLE) {
    out.writeByte(static_cast<uint8_t>(0x80 | (intVal + 1)));
  } else if (d == static_cast<double>(static_cast<float>(d))) {
    float fv = static_cast<float>(d);
    int32_t fbits;
    std::memcpy(&fbits, &fv, sizeof(float));
    out.writeByte(static_cast<uint8_t>(0xFE));
    out.writeInt(fbits);
  } else if ((static_cast<uint64_t>(doubleBits) >> 63) == 0) {
    // positive double: 8 bytes
    out.writeByte(static_cast<uint8_t>(static_cast<uint64_t>(doubleBits) >> 56));
    out.writeInt(static_cast<int32_t>(static_cast<uint64_t>(doubleBits) >> 24));
    out.writeShort(static_cast<int16_t>(static_cast<uint64_t>(doubleBits) >> 8));
    out.writeByte(static_cast<uint8_t>(doubleBits));
  } else {
    out.writeByte(static_cast<uint8_t>(0xFF));
    out.writeLong(doubleBits);
  }
}

void Lucene90CompressingStoredFieldsWriter::writeTLong(
    lucene::store::DataOutput& out, int64_t l) {
  int32_t header;
  if (l % SECOND != 0) {
    header = 0;
  } else if (l % DAY == 0) {
    header = DAY_ENCODING;
    l /= DAY;
  } else if (l % HOUR == 0) {
    header = HOUR_ENCODING;
    l /= HOUR;
  } else {
    header = SECOND_ENCODING;
    l /= SECOND;
  }

  // zigzag encode: (l << 1) ^ (l >> 63)
  const int64_t zigZagL = (l << 1) ^ (l >> 63);
  header |= static_cast<int32_t>(zigZagL & 0x1F);
  const int64_t upperBits = static_cast<int64_t>(static_cast<uint64_t>(zigZagL) >> 5);
  if (upperBits != 0) {
    header |= 0x20;
  }
  out.writeByte(static_cast<uint8_t>(header));
  if (upperBits != 0) {
    out.writeVLong(upperBits);
  }
}

}  // namespace lucene::codecs::lucene90::compressing
