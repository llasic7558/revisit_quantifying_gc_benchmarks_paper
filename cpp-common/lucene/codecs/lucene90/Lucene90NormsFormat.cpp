// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90NormsFormat.

#include "Lucene90NormsFormat.hpp"

#include <memory>

#include "Lucene90NormsProducer.hpp"
#include "../SegmentReadState.hpp"
#include "../NormsProducer.hpp"

namespace lucene::codecs::lucene90 {

std::shared_ptr<lucene::codecs::NormsProducer> Lucene90NormsFormat::normsProducer(
    const lucene::codecs::SegmentReadState& state) {
  return std::make_shared<Lucene90NormsProducer>(
      state,
      DATA_CODEC,
      DATA_EXTENSION,
      METADATA_CODEC,
      METADATA_EXTENSION);
}

}  // namespace lucene::codecs::lucene90
