#pragma once

#include <string>

#include "util/Attribute.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * A Token's lexical type. The default value is "word".
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.TypeAttribute
 * (Lucene 9.7.0).
 */
class TypeAttribute : public virtual lucene::util::Attribute {
 public:
  /** The default type string. */
  static constexpr const char* DEFAULT_TYPE = "word";

  virtual ~TypeAttribute() = default;

  /** Returns this Token's lexical type. Defaults to "word". */
  virtual const std::string& type() const = 0;

  /** Sets the lexical type. */
  virtual void setType(const std::string& type) = 0;
};

}  // namespace lucene::analysis::tokenattributes
