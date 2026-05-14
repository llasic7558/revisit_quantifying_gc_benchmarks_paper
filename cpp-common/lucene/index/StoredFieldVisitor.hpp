#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "FieldInfo.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.StoredFieldVisitor.
// Expert: low-level access to stored field values.
// TODO(Phase 2 Task 3): wire into StoredFields abstraction once ported.

namespace lucene::index {

class StoredFieldVisitor {
 public:
  /** Enumeration of possible return values for needsField. */
  enum class Status {
    /** YES: the field should be visited. */
    YES,
    /** NO: don't visit this field, but continue processing fields for this document. */
    NO,
    /** STOP: don't visit this field and stop processing any other fields for this document. */
    STOP
  };

  virtual ~StoredFieldVisitor() = default;

  /** Process a binary field. */
  virtual void binaryField(const FieldInfo& fieldInfo, const std::vector<uint8_t>& value) {}

  /** Process a string field. */
  virtual void stringField(const FieldInfo& fieldInfo, const std::string& value) {}

  /** Process an int numeric field. */
  virtual void intField(const FieldInfo& fieldInfo, int value) {}

  /** Process a long numeric field. */
  virtual void longField(const FieldInfo& fieldInfo, int64_t value) {}

  /** Process a float numeric field. */
  virtual void floatField(const FieldInfo& fieldInfo, float value) {}

  /** Process a double numeric field. */
  virtual void doubleField(const FieldInfo& fieldInfo, double value) {}

  /**
   * Hook before processing a field. Returns a Status indicating whether the
   * field should be visited, skipped, or iteration stopped entirely.
   */
  virtual Status needsField(const FieldInfo& fieldInfo) = 0;
};

}  // namespace lucene::index
