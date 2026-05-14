#pragma once

#include <memory>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.StoredFieldsReader.
// Abstract API for reading stored fields.
// Extends StoredFields (which is deferred) — omit that base for now.
// TODO(Phase 2 Task 3): add StoredFields base once ported.

namespace lucene::index {
class StoredFieldVisitor;
}  // namespace lucene::index

namespace lucene::codecs {

class StoredFieldsReader : public std::enable_shared_from_this<StoredFieldsReader> {
 public:
  virtual ~StoredFieldsReader() = default;

  /**
   * Visit the stored fields for the given document.
   * @param docID the document to visit
   * @param visitor receives each stored field for the document
   */
  virtual void visitDocument(int docID, lucene::index::StoredFieldVisitor& visitor) = 0;

  /** Clone this reader — creates clones of any IndexInputs used. */
  virtual std::shared_ptr<StoredFieldsReader> clone() const = 0;

  /**
   * Checks consistency of this reader.
   * Note: may be costly in terms of I/O.
   */
  virtual void checkIntegrity() = 0;

  /**
   * Returns an instance optimized for merging. This instance may not be cloned.
   * The default implementation returns this.
   */
  virtual std::shared_ptr<StoredFieldsReader> getMergeInstance() {
    return shared_from_this();
  }

  /** Close this reader. */
  virtual void close() = 0;
};

}  // namespace lucene::codecs
