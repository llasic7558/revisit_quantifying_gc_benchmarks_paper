#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/FST.java (static inner class BytesReader)
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "../../store/DataInput.hpp"

#include <cstdint>

namespace lucene::util::fst {

/**
 * Abstract DataInput that supports random positioning — used to read FST byte storage.
 *
 * Java: FST.BytesReader (static inner class) extends DataInput.
 */
class BytesReader : public lucene::store::DataInput {
 public:
  ~BytesReader() override = default;

  /** Get current read position. */
  virtual int64_t getPosition() const = 0;

  /** Set current read position. */
  virtual void setPosition(int64_t pos) = 0;

  /** Returns true if this reader reads bytes in reverse order. */
  virtual bool reversed() const = 0;
};

}  // namespace lucene::util::fst
