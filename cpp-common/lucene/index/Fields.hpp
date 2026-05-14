#pragma once

#include <memory>
#include <string>
#include <vector>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.Fields.
// Provides Terms index per field and field name enumeration.
// TODO(Phase 2 Task 3): add full iterator(), terms(), size() implementations.

namespace lucene::index {

class Terms;

class Fields {
 public:
  virtual ~Fields() = default;

  /** Returns field names (C++ equivalent of Java's Iterable<String> iterator). */
  virtual std::vector<std::string> names() const = 0;

  /** Returns the Terms for the given field, or nullptr if not present. */
  virtual std::shared_ptr<Terms> terms(const std::string& field) = 0;

  /**
   * Returns the number of fields or -1 if unknown.
   * If >= 0, names() returns that many fields.
   */
  virtual int size() const = 0;
};

}  // namespace lucene::index
