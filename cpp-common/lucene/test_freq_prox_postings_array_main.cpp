#include <cassert>
#include <cstdint>
#include <memory>

#include "index/FreqProxPostingsArray.hpp"
#include "index/ParallelPostingsArray.hpp"

using namespace lucene::index;

int main() {
  // Test 1: Construct FreqProxPostingsArray(4, true, true, true) and verify array sizes
  {
    auto arr = std::make_shared<FreqProxPostingsArray>(4, true, true, true);

    assert(arr->size == 4);
    assert(arr->textStarts.size() == 4);
    assert(arr->addressOffset.size() == 4);
    assert(arr->byteStarts.size() == 4);
    assert(arr->termFreqs.size() == 4);
    assert(arr->lastDocIDs.size() == 4);
    assert(arr->lastDocCodes.size() == 4);
    assert(arr->lastPositions.size() == 4);
    assert(arr->lastOffsets.size() == 4);

    // Verify zero-initialization
    for (int i = 0; i < 4; i++) {
      assert(arr->textStarts[i] == 0);
      assert(arr->addressOffset[i] == 0);
      assert(arr->byteStarts[i] == 0);
      assert(arr->termFreqs[i] == 0);
      assert(arr->lastDocIDs[i] == 0);
      assert(arr->lastDocCodes[i] == 0);
      assert(arr->lastPositions[i] == 0);
      assert(arr->lastOffsets[i] == 0);
    }

    // Verify bytesPerPosting() matches Java formula
    // base (12) + lastDocIDs (4) + lastDocCodes (4) + lastPositions (4) + lastOffsets (4) +
    // termFreqs (4) = 32
    assert(arr->bytesPerPosting() == 32);
  }

  // Test 2: Set values and verify they persist
  {
    auto arr = std::make_shared<FreqProxPostingsArray>(4, true, true, true);

    arr->termFreqs[0] = 3;
    arr->lastDocIDs[0] = 5;
    arr->lastDocCodes[0] = 10;
    arr->lastPositions[0] = 12;
    arr->lastOffsets[0] = 20;

    arr->termFreqs[1] = 7;
    arr->lastDocIDs[1] = 15;
    arr->lastDocCodes[1] = 30;
    arr->lastPositions[1] = 42;
    arr->lastOffsets[1] = 50;

    assert(arr->termFreqs[0] == 3);
    assert(arr->lastDocIDs[0] == 5);
    assert(arr->lastDocCodes[0] == 10);
    assert(arr->lastPositions[0] == 12);
    assert(arr->lastOffsets[0] == 20);

    assert(arr->termFreqs[1] == 7);
    assert(arr->lastDocIDs[1] == 15);
    assert(arr->lastDocCodes[1] == 30);
    assert(arr->lastPositions[1] == 42);
    assert(arr->lastOffsets[1] == 50);
  }

  // Test 3: Call grow() and verify entries [0,1] are copied, [2..8) are zero
  {
    auto arr = std::make_shared<FreqProxPostingsArray>(4, true, true, true);

    // Set values for entries 0 and 1
    arr->termFreqs[0] = 3;
    arr->lastDocIDs[0] = 5;
    arr->lastDocCodes[0] = 10;
    arr->lastPositions[0] = 12;
    arr->lastOffsets[0] = 20;

    arr->termFreqs[1] = 7;
    arr->lastDocIDs[1] = 15;
    arr->lastDocCodes[1] = 30;
    arr->lastPositions[1] = 42;
    arr->lastOffsets[1] = 50;

    // Grow the array
    auto grown = arr->grow();
    auto* grownFreq = dynamic_cast<FreqProxPostingsArray*>(grown.get());
    assert(grownFreq != nullptr);

    // New size should be larger than original 4
    // Lucene uses: newSize = ArrayUtil.oversize(size + 1, bytesPerPosting())
    // which is: minSize + minSize/8 where minSize = 5
    // So newSize = 5 + 0 = 5 (integer division 5/8 = 0)
    // Actually let me recalculate: 5 + (5 >> 3) = 5 + 0 = 5
    // But realistically, let's just check it's >= size + 1
    assert(grownFreq->size >= 5);

    // Verify entries [0,1] were copied
    assert(grownFreq->termFreqs[0] == 3);
    assert(grownFreq->lastDocIDs[0] == 5);
    assert(grownFreq->lastDocCodes[0] == 10);
    assert(grownFreq->lastPositions[0] == 12);
    assert(grownFreq->lastOffsets[0] == 20);

    assert(grownFreq->termFreqs[1] == 7);
    assert(grownFreq->lastDocIDs[1] == 15);
    assert(grownFreq->lastDocCodes[1] == 30);
    assert(grownFreq->lastPositions[1] == 42);
    assert(grownFreq->lastOffsets[1] == 50);

    // Verify entries [2..original_size) are zero
    for (int i = 2; i < 4; i++) {
      assert(grownFreq->termFreqs[i] == 0);
      assert(grownFreq->lastDocIDs[i] == 0);
      assert(grownFreq->lastDocCodes[i] == 0);
      assert(grownFreq->lastPositions[i] == 0);
      assert(grownFreq->lastOffsets[i] == 0);
    }
  }

  // Test 4: Construct with writeFreqs=false and verify bytesPerPosting excludes termFreqs
  {
    auto arr = std::make_shared<FreqProxPostingsArray>(4, false, true, true);

    // termFreqs array should be empty
    assert(arr->termFreqs.empty());

    // bytesPerPosting: base (12) + lastDocIDs (4) + lastDocCodes (4) + lastPositions (4) +
    // lastOffsets (4) = 28 (no termFreqs)
    assert(arr->bytesPerPosting() == 28);
  }

  // Test 5: Construct with writeProx=false, writeOffsets=false
  {
    auto arr = std::make_shared<FreqProxPostingsArray>(4, true, false, false);

    assert(arr->lastPositions.empty());   // Not allocated if writeProx=false
    assert(arr->lastOffsets.empty());     // Not allocated if writeOffsets=false

    // bytesPerPosting: base (12) + lastDocIDs (4) + lastDocCodes (4) + termFreqs (4) = 24
    // No positions or offsets
    assert(arr->bytesPerPosting() == 24);
  }

  // Test 6: Edge case - size=0
  {
    auto arr = std::make_shared<FreqProxPostingsArray>(0, true, true, true);

    assert(arr->size == 0);
    assert(arr->textStarts.empty());
    assert(arr->termFreqs.empty());
    assert(arr->lastDocIDs.empty());

    // Grow from 0
    auto grown = arr->grow();
    auto* grownFreq = dynamic_cast<FreqProxPostingsArray*>(grown.get());
    assert(grownFreq != nullptr);
    assert(grownFreq->size > 0);
  }

  // Test 7: Edge case - size=1 grow
  {
    auto arr = std::make_shared<FreqProxPostingsArray>(1, true, true, true);

    arr->termFreqs[0] = 5;
    arr->lastDocIDs[0] = 10;

    auto grown = arr->grow();
    auto* grownFreq = dynamic_cast<FreqProxPostingsArray*>(grown.get());
    assert(grownFreq != nullptr);
    assert(grownFreq->termFreqs[0] == 5);
    assert(grownFreq->lastDocIDs[0] == 10);
  }

  return 0;
}
