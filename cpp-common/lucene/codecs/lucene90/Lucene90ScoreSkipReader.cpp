// Ported from Lucene 9.7.0 Lucene90ScoreSkipReader.java (Phase 2 Task 13)

#include "Lucene90ScoreSkipReader.hpp"

#include <algorithm>
#include <memory>
#include <utility>

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------
Lucene90ScoreSkipReader::Lucene90ScoreSkipReader(
    std::shared_ptr<lucene::store::IndexInput> skipStream,
    int maxSkipLevels,
    bool hasPos,
    bool hasOffsets,
    bool hasPayloads)
    : Lucene90SkipReader(std::move(skipStream), maxSkipLevels,
                         hasPos, hasOffsets, hasPayloads),
      impactData_(maxSkipLevels),
      impactDataLength_(maxSkipLevels, 0),
      numLevels_(1) {
  // Pre-allocate empty byte arrays per level
  for (int i = 0; i < maxSkipLevels; i++) {
    impactData_[i] = {};
  }
}

// ---------------------------------------------------------------------------
// skipTo() override — track numLevels after skip
// ---------------------------------------------------------------------------
int Lucene90ScoreSkipReader::skipTo(int target) {
  int result = Lucene90SkipReader::skipTo(target);
  if (numberOfSkipLevels_ > 0) {
    numLevels_ = numberOfSkipLevels_;
  } else {
    // End of postings — fill with dummy max-impact data at level 0
    numLevels_ = 1;
    impactDataLength_[0] = 0;
  }
  return result;
}

// ---------------------------------------------------------------------------
// readImpacts() override — buffer raw bytes instead of skipping them
// ---------------------------------------------------------------------------
void Lucene90ScoreSkipReader::readImpacts(int level,
                                          lucene::store::IndexInput& skipStream) {
  int length = skipStream.readVInt();
  if (static_cast<int>(impactData_[level].size()) < length) {
    impactData_[level].resize(static_cast<size_t>(length));
  }
  skipStream.readBytes(impactData_[level].data(), static_cast<size_t>(length));
  impactDataLength_[level] = length;
}

}  // namespace lucene::codecs::lucene90
