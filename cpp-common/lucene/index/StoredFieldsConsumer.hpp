#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.StoredFieldsConsumer.
//
// Wraps Lucene90CompressingStoredFieldsWriter with per-document lifecycle:
// startDocument -> writeField* -> finishDocument
//
// Dispatches writeField calls to typed overloads based on IndexableField value type.
//
// Phase 5 Task 10.

#include <cstdint>
#include <memory>

namespace lucene::store {
class Directory;
class IOContext;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
class FieldInfo;
class IndexableField;
}  // namespace lucene::index

namespace lucene::codecs {
struct SegmentWriteState;
class StoredFieldsWriter;
}  // namespace lucene::codecs

namespace lucene::codecs::lucene90::compressing {
class Lucene90CompressingStoredFieldsWriter;
}  // namespace lucene::codecs::lucene90::compressing

namespace lucene::index {

class StoredFieldsConsumer {
 public:
  /**
   * Creates a new StoredFieldsConsumer.
   * Constructs a Lucene90CompressingStoredFieldsWriter internally.
   *
   * @param directory Directory to write to
   * @param si SegmentInfo for the segment being written
   * @param context IOContext for file operations
   */
  StoredFieldsConsumer(lucene::store::Directory& directory,
                       const lucene::index::SegmentInfo& si,
                       const lucene::store::IOContext& context);

  ~StoredFieldsConsumer();

  /**
   * Called before writing the stored fields of a document.
   *
   * @param docID the document ID (must be >= 0)
   */
  void startDocument(int32_t docID);

  /**
   * Write a stored field for the current document.
   * Dispatches to the appropriate writeField overload based on field value type.
   *
   * @param fieldInfo the field metadata
   * @param field the IndexableField providing the value
   */
  void writeField(const FieldInfo& fieldInfo, const IndexableField& field);

  /**
   * Called after all fields for the document have been written.
   */
  void finishDocument();

  /**
   * Called at segment finish time to fill any gaps up to maxDoc.
   * Adds empty documents as needed.
   *
   * @param maxDoc the maximum document ID
   */
  void finish(int32_t maxDoc);

  /**
   * Flush any remaining buffered data and close the writer.
   *
   * @param state SegmentWriteState (passed to finish())
   */
  void flush(lucene::codecs::SegmentWriteState& state);

  /**
   * Abort writing, closing the writer without proper finalization.
   */
  void abort();

 private:
  std::unique_ptr<lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsWriter>
      writer_;
  int32_t lastDoc_ = -1;
};

}  // namespace lucene::index
