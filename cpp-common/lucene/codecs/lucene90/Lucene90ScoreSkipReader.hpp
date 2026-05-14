// Ported from Lucene 9.7.0 Lucene90ScoreSkipReader.java (Phase 2 Task 13)
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "Lucene90SkipReader.hpp"

namespace lucene::codecs::lucene90 {

/**
 * Extends Lucene90SkipReader with per-block impact data for BlockMaxWAND
 * (score-based early termination).
 *
 * Impact data is stored as variable-length bytes per skip level. This class
 * buffers those bytes so they can be decoded lazily when getImpacts() is
 * called.
 *
 * Note: Full BlockMaxWAND wiring is deferred to Task 24. This task ports the
 * surface: readImpacts override, impactData buffer, and skipTo override.
 */
class Lucene90ScoreSkipReader : public Lucene90SkipReader {
 public:
  Lucene90ScoreSkipReader(std::shared_ptr<lucene::store::IndexInput> skipStream,
                          int maxSkipLevels,
                          bool hasPos,
                          bool hasOffsets,
                          bool hasPayloads);

  /** Override skipTo to track numberOfSkipLevels for impacts. */
  int skipTo(int target) override;

  /**
   * Returns the number of active skip levels after the last skipTo().
   * Used by the impacts consumer to know which levels carry valid data.
   */
  int getNumLevels() const { return numLevels_; }

  /**
   * Returns the raw impact bytes for the given level.
   * Length is given by getImpactDataLength(level).
   */
  const uint8_t* getImpactData(int level) const { return impactData_[level].data(); }

  /** Returns the length of the buffered impact bytes for the given level. */
  int getImpactDataLength(int level) const { return impactDataLength_[level]; }

  /**
   * Returns the doc-id upper bound for the given skip level.
   * Wraps skipDoc_ exposed via the protected base accessor.
   */
  int getDocIdUpTo(int level) const { return skipDoc_[level]; }

 protected:
  void readImpacts(int level, lucene::store::IndexInput& skipStream) override;

 private:
  std::vector<std::vector<uint8_t>> impactData_;
  std::vector<int>                  impactDataLength_;
  int                               numLevels_;
};

}  // namespace lucene::codecs::lucene90
