#pragma once

#include <cstdint>
#include <stdexcept>

#include "util/Attribute.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * The start and end character offset of a Token.
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.OffsetAttribute
 * (Lucene 9.7.0).
 */
class OffsetAttribute : public virtual lucene::util::Attribute {
 public:
  virtual ~OffsetAttribute() = default;

  /**
   * Returns the start offset (position of the first character of this token
   * in the source text).
   */
  virtual int32_t startOffset() const = 0;

  /**
   * Returns the end offset (one past the last character of this token in the
   * source text).
   */
  virtual int32_t endOffset() const = 0;

  /**
   * Sets both offsets at once.
   * @throws std::invalid_argument if startOffset < 0 or endOffset < startOffset.
   */
  virtual void setOffset(int32_t startOffset, int32_t endOffset) = 0;
};

}  // namespace lucene::analysis::tokenattributes
