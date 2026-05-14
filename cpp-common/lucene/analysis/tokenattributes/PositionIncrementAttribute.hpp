#pragma once

#include <cstdint>
#include <stdexcept>

#include "util/Attribute.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * Determines the position of this token relative to the previous Token in a
 * TokenStream, used in phrase searching. The default value is 1.
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.PositionIncrementAttribute
 * (Lucene 9.7.0).
 */
class PositionIncrementAttribute : public virtual lucene::util::Attribute {
 public:
  virtual ~PositionIncrementAttribute() = default;

  /**
   * Sets the position increment. Must be >= 0.
   * @throws std::invalid_argument if positionIncrement < 0.
   */
  virtual void setPositionIncrement(int32_t positionIncrement) = 0;

  /** Returns the position increment (default: 1). */
  virtual int32_t getPositionIncrement() const = 0;
};

}  // namespace lucene::analysis::tokenattributes
