// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90PostingsFormat.
// Phase 2 Task 14: constants + stub fieldsProducer (BlockTreeTermsReader pending Task 17).
// Phase 2 Task 24: wire fieldsProducer → BlockTreeTermsReader.

#include "Lucene90PostingsFormat.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

#include "../blocktree/BlockTreeTermsReader.hpp"
#include "../FieldsProducer.hpp"
#include "../SegmentReadState.hpp"
#include "Lucene90PostingsReader.hpp"

namespace lucene::codecs::lucene90 {

// Default min/max block sizes from Java Lucene90BlockTreeTermsWriter.
static constexpr int DEFAULT_MIN_BLOCK_SIZE = 25;
static constexpr int DEFAULT_MAX_BLOCK_SIZE = 48;

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

Lucene90PostingsFormat::Lucene90PostingsFormat()
    : lucene::codecs::PostingsFormat("Lucene90"),
      minTermBlockSize_(DEFAULT_MIN_BLOCK_SIZE),
      maxTermBlockSize_(DEFAULT_MAX_BLOCK_SIZE) {}

Lucene90PostingsFormat::Lucene90PostingsFormat(int minTermBlockSize,
                                               int maxTermBlockSize)
    : lucene::codecs::PostingsFormat("Lucene90"),
      minTermBlockSize_(minTermBlockSize),
      maxTermBlockSize_(maxTermBlockSize) {
  if (minTermBlockSize < 2) {
    throw std::invalid_argument("minTermBlockSize must be >= 2 (got " +
                                std::to_string(minTermBlockSize) + ")");
  }
  if (maxTermBlockSize <= minTermBlockSize) {
    throw std::invalid_argument(
        "maxTermBlockSize (" + std::to_string(maxTermBlockSize) +
        ") must be > minTermBlockSize (" + std::to_string(minTermBlockSize) +
        ")");
  }
}

// ---------------------------------------------------------------------------
// fieldsProducer — wired in Phase 2 Task 24 (was stub until Task 17/24)
// ---------------------------------------------------------------------------

std::shared_ptr<lucene::codecs::FieldsProducer>
Lucene90PostingsFormat::fieldsProducer(
    const lucene::codecs::SegmentReadState& state) {
  auto postingsReader = std::make_unique<Lucene90PostingsReader>(state);
  return std::make_shared<lucene::codecs::blocktree::BlockTreeTermsReader>(
      std::move(postingsReader), state);
}

}  // namespace lucene::codecs::lucene90
