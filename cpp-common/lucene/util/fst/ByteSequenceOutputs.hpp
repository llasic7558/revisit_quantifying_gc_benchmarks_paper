#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/ByteSequenceOutputs.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "Outputs.hpp"

#include <string>

namespace lucene::util::fst {

/**
 * An FST Outputs implementation where each output is a sequence of bytes.
 *
 * Singleton — use getSingleton() to obtain the instance.
 *
 * Java source: ByteSequenceOutputs extends Outputs<BytesRef>.
 */
class ByteSequenceOutputs final : public Outputs {
 public:
  /** Return the singleton instance. */
  static ByteSequenceOutputs& getSingleton();

  ByteSequenceOutputs(const ByteSequenceOutputs&) = delete;
  ByteSequenceOutputs& operator=(const ByteSequenceOutputs&) = delete;

  lucene::BytesRef common(const lucene::BytesRef& output1,
                          const lucene::BytesRef& output2) override;

  lucene::BytesRef subtract(const lucene::BytesRef& output,
                            const lucene::BytesRef& inc) override;

  lucene::BytesRef add(const lucene::BytesRef& prefix,
                       const lucene::BytesRef& output) override;

  void write(const lucene::BytesRef& output,
             lucene::store::DataOutput& out) override;

  void skipOutput(lucene::store::DataInput& in) override;

  lucene::BytesRef read(lucene::store::DataInput& in) override;

  const lucene::BytesRef& getNoOutput() override;

  std::string outputToString(const lucene::BytesRef& output) override;

  int64_t ramBytesUsed(const lucene::BytesRef& output) override;

  std::string toString() const;

 private:
  ByteSequenceOutputs() = default;

  // The canonical empty-bytes sentinel.
  static const lucene::BytesRef NO_OUTPUT;
};

}  // namespace lucene::util::fst
