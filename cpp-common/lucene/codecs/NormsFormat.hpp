#pragma once

#include <memory>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.NormsFormat.
// Encodes/decodes per-document score normalization values.
// Read-side only: normsConsumer (write) is deferred to Phase 4.

namespace lucene::codecs {

class NormsProducer;
struct SegmentReadState;

class NormsFormat {
 public:
  virtual ~NormsFormat() = default;

  /**
   * Returns a NormsProducer to read norms from the index.
   * By the time this call returns, it must hold open any files it will need.
   */
  virtual std::shared_ptr<NormsProducer> normsProducer(
      const SegmentReadState& state) = 0;
};

}  // namespace lucene::codecs
