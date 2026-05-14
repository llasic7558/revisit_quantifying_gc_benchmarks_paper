#pragma once

#include <memory>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.StoredFieldsWriter.
// Abstract API for writing stored fields.

namespace lucene::index {
class FieldInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs {

class MergeState;

class StoredFieldsWriter {
 public:
  virtual ~StoredFieldsWriter();

  /**
   * Called before writing the stored fields of the document.
   * writeField will be called for each stored field.
   * Note that this is called even if the document has no stored fields.
   */
  virtual void startDocument() = 0;

  /** Called when a document and all its fields have been added. */
  virtual void finishDocument() {}

  /** Writes a stored field value. Called for each field in the document. */
  virtual void writeField(const lucene::index::FieldInfo& info, int value) = 0;

  /** Writes a stored long value. */
  virtual void writeField(const lucene::index::FieldInfo& info, int64_t value) = 0;

  /** Writes a stored float value. */
  virtual void writeField(const lucene::index::FieldInfo& info, float value) = 0;

  /** Writes a stored double value. */
  virtual void writeField(const lucene::index::FieldInfo& info, double value) = 0;

  /** Writes a stored binary value. */
  virtual void writeField(const lucene::index::FieldInfo& info, const uint8_t* value,
                          size_t len) = 0;

  /** Writes a stored string value. */
  virtual void writeField(const lucene::index::FieldInfo& info,
                          const std::string& value) = 0;

  /**
   * Called before close(), passing in the number of documents that were written.
   * A Codec should check that this is the case.
   */
  virtual void finish(const lucene::index::FieldInfos& fieldInfos, int32_t numDocs) = 0;

  /**
   * Merges in the stored fields from the readers in mergeState.
   * The default implementation throws UnsupportedOperationException.
   * Implementations can override this method for more sophisticated merging.
   * Not required for Phase 4.
   */
  virtual void merge(std::shared_ptr<MergeState> mergeState);

  /** Close this stored fields writer. */
  virtual void close() = 0;
};

}  // namespace lucene::codecs
