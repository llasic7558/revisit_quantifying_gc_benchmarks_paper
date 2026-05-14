#pragma once

#include <cstdint>
#include <string>

#include "util/Attribute.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * The term text of a Token.
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.CharTermAttribute
 * (Lucene 9.7.0).
 */
class CharTermAttribute : public virtual lucene::util::Attribute {
 public:
  virtual ~CharTermAttribute() = default;

  /**
   * Copies length bytes from buffer+offset into the internal term buffer,
   * replacing any existing content. Sets length() accordingly.
   */
  virtual void copyBuffer(const char* buffer, int32_t offset,
                          int32_t length) = 0;

  /**
   * Returns the internal term buffer (may be larger than length()).
   * Callers may write directly into this buffer; call setLength() afterwards.
   */
  virtual char* buffer() = 0;
  virtual const char* buffer() const = 0;

  /**
   * Grows the term buffer to at least newSize bytes, preserving content.
   * Returns the (possibly new) buffer pointer.
   */
  virtual char* resizeBuffer(int32_t newSize) = 0;

  /** Number of valid bytes in buffer(). */
  virtual int32_t length() const = 0;

  /** Truncates (or extends) the valid length to the given value. */
  virtual CharTermAttribute& setLength(int32_t length) = 0;

  /** Resets length to 0 (does NOT free the buffer). */
  virtual CharTermAttribute& setEmpty() = 0;

  /** Appends a single character. */
  virtual CharTermAttribute& append(char c) = 0;

  /** Appends a std::string. */
  virtual CharTermAttribute& append(const std::string& s) = 0;

  /**
   * Returns a std::string copy of buffer[0..length).
   * (Named toString to match the Java API; does NOT override operator<<.)
   */
  virtual std::string toString() const = 0;
};

}  // namespace lucene::analysis::tokenattributes
