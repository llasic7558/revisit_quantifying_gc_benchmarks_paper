#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/Outputs.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Specialised for BytesRef output type (single concrete subclass used by lusearch).
// Java generic Outputs<T> -> C++ abstract Outputs<BytesRef>.

#include "../../BytesRef.hpp"
#include "../../store/DataInput.hpp"
#include "../../store/DataOutput.hpp"

#include <cstdint>
#include <string>

namespace lucene::util::fst {

/**
 * Represents the outputs for an FST, providing the basic algebra required for
 * building and traversing the FST.
 *
 * Specialised for output type = lucene::BytesRef (Java: Outputs<BytesRef>).
 */
class Outputs {
 public:
  virtual ~Outputs() = default;

  /** Return longest common prefix of output1 and output2. */
  virtual lucene::BytesRef common(const lucene::BytesRef& output1,
                                  const lucene::BytesRef& output2) = 0;

  /** Subtract prefix inc from output; returns remainder. */
  virtual lucene::BytesRef subtract(const lucene::BytesRef& output,
                                    const lucene::BytesRef& inc) = 0;

  /** Concatenate prefix and output. */
  virtual lucene::BytesRef add(const lucene::BytesRef& prefix,
                               const lucene::BytesRef& output) = 0;

  /** Encode an output value into a DataOutput. */
  virtual void write(const lucene::BytesRef& output,
                     lucene::store::DataOutput& out) = 0;

  /** Encode a final-node output value (default: delegates to write). */
  virtual void writeFinalOutput(const lucene::BytesRef& output,
                                lucene::store::DataOutput& out) {
    write(output, out);
  }

  /** Decode an output value previously written with write(). */
  virtual lucene::BytesRef read(lucene::store::DataInput& in) = 0;

  /** Skip an output written with write(); default reads and discards. */
  virtual void skipOutput(lucene::store::DataInput& in) { read(in); }

  /** Decode a final-node output (default: delegates to read). */
  virtual lucene::BytesRef readFinalOutput(lucene::store::DataInput& in) {
    return read(in);
  }

  /** Skip a final-node output (default: delegates to skipOutput). */
  virtual void skipFinalOutput(lucene::store::DataInput& in) {
    skipOutput(in);
  }

  /**
   * The canonical NO_OUTPUT sentinel.  Pointer equality (address) is used to
   * detect "no output" — all methods must return this exact object, not a copy,
   * when the output is empty.
   */
  virtual const lucene::BytesRef& getNoOutput() = 0;

  virtual std::string outputToString(const lucene::BytesRef& output) = 0;

  virtual int64_t ramBytesUsed(const lucene::BytesRef& output) = 0;
};

}  // namespace lucene::util::fst
