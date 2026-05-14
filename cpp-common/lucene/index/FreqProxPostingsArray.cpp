#include "FreqProxPostingsArray.hpp"

#include <algorithm>
#include <memory>

namespace lucene::index {

FreqProxPostingsArray::FreqProxPostingsArray(int32_t size, bool writeFreqs, bool writeProx,
                                             bool writeOffsets)
    : ParallelPostingsArray(size),
      writeFreqs(writeFreqs),
      writeProx(writeProx),
      writeOffsets(writeOffsets),
      termFreqs(writeFreqs ? size : 0, 0),
      lastDocIDs(size, 0),
      lastDocCodes(size, 0),
      lastPositions(writeProx ? size : 0, 0),
      lastOffsets(writeOffsets ? size : 0, 0) {}

int32_t FreqProxPostingsArray::bytesPerPosting() const {
  // Base: 3 * 4 bytes for textStarts, addressOffset, byteStarts
  int32_t bytes = ParallelPostingsArray::BYTES_PER_POSTING;

  // lastDocIDs (always 4 bytes)
  bytes += 4;

  // lastDocCodes (always 4 bytes)
  bytes += 4;

  // lastPositions (4 bytes if writeProx)
  if (writeProx) {
    bytes += 4;
  }

  // lastOffsets (4 bytes if writeOffsets, which implies writeProx)
  if (writeOffsets) {
    bytes += 4;
  }

  // termFreqs (4 bytes if writeFreqs)
  if (writeFreqs) {
    bytes += 4;
  }

  return bytes;
}

std::shared_ptr<ParallelPostingsArray> FreqProxPostingsArray::newInstance(int32_t newSize) {
  return std::make_shared<FreqProxPostingsArray>(newSize, writeFreqs, writeProx, writeOffsets);
}

void FreqProxPostingsArray::copyTo(ParallelPostingsArray& to, int32_t numToCopy) {
  // First copy base arrays via parent
  ParallelPostingsArray::copyTo(to, numToCopy);

  // Cast to FreqProxPostingsArray to access our arrays
  auto& toFreq = dynamic_cast<FreqProxPostingsArray&>(to);

  // Always copy these
  std::copy_n(lastDocIDs.begin(), numToCopy, toFreq.lastDocIDs.begin());
  std::copy_n(lastDocCodes.begin(), numToCopy, toFreq.lastDocCodes.begin());

  // Conditionally copy optional arrays
  if (writeProx && !toFreq.lastPositions.empty()) {
    std::copy_n(lastPositions.begin(), numToCopy, toFreq.lastPositions.begin());
  }

  if (writeOffsets && !toFreq.lastOffsets.empty()) {
    std::copy_n(lastOffsets.begin(), numToCopy, toFreq.lastOffsets.begin());
  }

  if (writeFreqs && !toFreq.termFreqs.empty()) {
    std::copy_n(termFreqs.begin(), numToCopy, toFreq.termFreqs.begin());
  }
}

}  // namespace lucene::index
