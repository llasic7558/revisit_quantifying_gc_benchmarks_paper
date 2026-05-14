#pragma once

// C++ port of org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsReader
// (Lucene 9.7.0).  Read-side only.
//
// Phase 2 Task 23.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../StoredFieldsReader.hpp"
#include "Lucene90CompressingStoredFieldsFormat.hpp"

namespace lucene::store {
class Directory;
class IOContext;
class IndexInput;
class DataInput;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
class FieldInfo;
class StoredFieldVisitor;
}  // namespace lucene::index

namespace lucene::codecs::lucene90::compressing {

class FieldsIndexReader;

/**
 * Stored fields reader for Lucene90's chunk-compressed format.
 *
 * Opens three files:
 *   .fdt  — chunk data (compressed stored field payloads)
 *   .fdx  — per-document index (doc → chunk file pointer)
 *   .fdm  — segment metadata (chunkSize, dirty counts, .fdx meta)
 *
 * visitDocument(docID, visitor) decodes the chunk containing docID,
 * then walks through each stored field and calls the appropriate
 * visitor method.
 */
class Lucene90CompressingStoredFieldsReader : public lucene::codecs::StoredFieldsReader {
 public:
  // -------------------------------------------------------------------------
  // Constants (mirroring Lucene90CompressingStoredFieldsWriter)
  // -------------------------------------------------------------------------
  static constexpr const char* FIELDS_EXTENSION    = "fdt";
  static constexpr const char* INDEX_EXTENSION     = "fdx";
  static constexpr const char* META_EXTENSION      = "fdm";
  static constexpr const char* INDEX_CODEC_NAME    = "Lucene90FieldsIndex";

  // Field type bits/mask (TYPE_BITS = bitsRequired(NUMERIC_DOUBLE=5) = 3)
  static constexpr int STRING       = 0x00;
  static constexpr int BYTE_ARR     = 0x01;
  static constexpr int NUMERIC_INT  = 0x02;
  static constexpr int NUMERIC_FLOAT  = 0x03;
  static constexpr int NUMERIC_LONG   = 0x04;
  static constexpr int NUMERIC_DOUBLE = 0x05;
  static constexpr int TYPE_BITS = 3;   // bitsRequired(5) = 3
  static constexpr int TYPE_MASK = (1 << TYPE_BITS) - 1;  // 0x07

  // Long encoding markers
  static constexpr int64_t SECOND          = 1000LL;
  static constexpr int64_t HOUR            = 60LL * 60LL * SECOND;
  static constexpr int64_t DAY             = 24LL * HOUR;
  static constexpr int     SECOND_ENCODING = 0x40;
  static constexpr int     HOUR_ENCODING   = 0x80;
  static constexpr int     DAY_ENCODING    = 0xC0;

  // Format versions
  static constexpr int VERSION_START   = 1;
  static constexpr int VERSION_CURRENT = VERSION_START;
  static constexpr int META_VERSION_START = 0;

  // -------------------------------------------------------------------------
  // Construction
  // -------------------------------------------------------------------------

  /**
   * Open a stored-fields reader.
   *
   * @param d               Directory containing the segment files.
   * @param si              SegmentInfo for the segment.
   * @param segmentSuffix   Segment suffix (usually "" for normal segments).
   * @param fn              FieldInfos for the segment.
   * @param context         IOContext (READ or READONCE).
   * @param formatName      Codec format name (validated against .fdt header).
   * @param compressionMode Compression algorithm.
   */
  Lucene90CompressingStoredFieldsReader(lucene::store::Directory& d,
                                         const lucene::index::SegmentInfo& si,
                                         const std::string& segmentSuffix,
                                         const lucene::index::FieldInfos& fn,
                                         const lucene::store::IOContext& context,
                                         const std::string& formatName,
                                         CompressionMode compressionMode);

  ~Lucene90CompressingStoredFieldsReader() override;

  // Non-copyable
  Lucene90CompressingStoredFieldsReader(const Lucene90CompressingStoredFieldsReader&) = delete;
  Lucene90CompressingStoredFieldsReader& operator=(const Lucene90CompressingStoredFieldsReader&) = delete;

  // -------------------------------------------------------------------------
  // StoredFieldsReader interface
  // -------------------------------------------------------------------------

  void visitDocument(int docID, lucene::index::StoredFieldVisitor& visitor) override;

  std::shared_ptr<lucene::codecs::StoredFieldsReader> clone() const override;

  void checkIntegrity() override;

  void close() override;

  // -------------------------------------------------------------------------
  // Accessors (for merging / testing)
  // -------------------------------------------------------------------------
  int  getVersion()   const { return version_; }
  int  getChunkSize() const { return chunkSize_; }
  int  getNumDocs()   const { return numDocs_; }
  int64_t getMaxPointer()   const { return maxPointer_; }
  int64_t getNumChunks()    const { return numChunks_; }
  int64_t getNumDirtyChunks() const { return numDirtyChunks_; }
  int64_t getNumDirtyDocs()   const { return numDirtyDocs_; }

 private:
  // Private clone constructor (for clone())
  Lucene90CompressingStoredFieldsReader(const Lucene90CompressingStoredFieldsReader& src,
                                         bool /*tag*/);

  // -------------------------------------------------------------------------
  // Numeric decoding helpers (static, matching Java readZFloat/readZDouble/readTLong)
  // -------------------------------------------------------------------------
  static float    readZFloat(lucene::store::DataInput& in);
  static double   readZDouble(lucene::store::DataInput& in);
  static int64_t  readTLong(lucene::store::DataInput& in);

  // -------------------------------------------------------------------------
  // Per-field read/skip
  // -------------------------------------------------------------------------
  static void readField(lucene::store::DataInput& in,
                        lucene::index::StoredFieldVisitor& visitor,
                        const lucene::index::FieldInfo& info,
                        int bits);

  static void skipField(lucene::store::DataInput& in, int bits);

  // -------------------------------------------------------------------------
  // BlockState — cached decompressed chunk state
  // -------------------------------------------------------------------------
  struct BlockState {
    int  docBase   = 0;
    int  chunkDocs = 0;
    bool sliced    = false;

    std::vector<int64_t> offsets;          // length chunkDocs+1
    std::vector<int64_t> numStoredFields;  // length chunkDocs

    int64_t startPointer = 0;  // file pointer at which compressed data begins

    // Decompressed bytes for non-merging single-doc access
    std::vector<uint8_t> bytes;

    bool contains(int docID) const {
      return docID >= docBase && docID < docBase + chunkDocs;
    }

    void invalidate() { chunkDocs = 0; }
  };

  // -------------------------------------------------------------------------
  // Chunk reading
  // -------------------------------------------------------------------------

  /** Seek fieldsStream_ to start of chunk for docID and populate blockState_. */
  void seekToChunk(int docID);

  /**
   * Decompress and return the bytes for docID from the current chunk.
   * Fills bytes_ scratch buffer; returns (ptr, length, numStoredFields).
   */
  struct DocData {
    const uint8_t* bytes;
    int length;
    int numStoredFields;
  };
  DocData getDocData(int docID);

  // -------------------------------------------------------------------------
  // Members
  // -------------------------------------------------------------------------
  int     version_;
  int     chunkSize_;
  int     numDocs_;
  int64_t maxPointer_;
  int64_t numChunks_;
  int64_t numDirtyChunks_;
  int64_t numDirtyDocs_;
  bool    closed_;

  CompressionMode compressionMode_;

  // The FieldInfos (non-owning reference — lifetime tied to segment)
  const lucene::index::FieldInfos* fieldInfos_;

  std::shared_ptr<lucene::store::IndexInput> fieldsStream_;
  std::unique_ptr<FieldsIndexReader>         indexReader_;

  // Current decoded block
  BlockState blockState_;

  // Scratch decompression buffer
  std::vector<uint8_t> decompBuf_;
};

}  // namespace lucene::codecs::lucene90::compressing
