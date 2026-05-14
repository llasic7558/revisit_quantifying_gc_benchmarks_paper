// Minimal smoke test for codecs/blocktree/Stats.
// Phase 2 Task 16.

#include "codecs/blocktree/Stats.hpp"

#include <cassert>
#include <cstdio>
#include <string>

int main() {
  using lucene::codecs::blocktree::Stats;

  // --- 1. Construct with segment + field names. ---
  Stats s("_0", "contents");
  assert(s.segment == "_0");
  assert(s.field == "contents");

  // --- 2. All counters start at zero. ---
  assert(s.totalTermCount == 0);
  assert(s.totalBlockCount == 0);
  assert(s.floorBlockCount == 0);
  assert(s.nonFloorBlockCount == 0);
  assert(s.floorSubBlockCount == 0);
  assert(s.mixedBlockCount == 0);
  assert(s.termsOnlyBlockCount == 0);
  assert(s.subBlocksOnlyBlockCount == 0);
  assert(s.totalBlockSuffixBytes == 0);
  assert(s.totalBlockStatsBytes == 0);
  assert(s.totalUncompressedBlockSuffixBytes == 0);
  assert(s.totalBlockOtherBytes == 0);
  assert(s.indexNumBytes == 0);

  // blockCountByPrefixLen initialized to 10 zeros.
  assert(static_cast<int>(s.blockCountByPrefixLen.size()) == 10);

  // --- 3. Set some counters and verify toString is non-empty. ---
  s.totalTermCount    = 1234;
  s.totalTermBytes    = 9876;
  s.totalBlockCount   = 42;
  s.termsOnlyBlockCount = 30;
  s.subBlocksOnlyBlockCount = 5;
  s.mixedBlockCount   = 7;
  s.floorBlockCount   = 10;
  s.floorSubBlockCount = 15;
  s.nonFloorBlockCount = 27;
  s.totalBlockSuffixBytes = 50000;
  s.totalUncompressedBlockSuffixBytes = 60000;
  s.totalBlockStatsBytes = 1000;
  s.totalBlockOtherBytes = 2000;
  s.indexNumBytes = 4096;
  s.compressionAlgorithms[0] = 20;
  s.compressionAlgorithms[2] = 22;
  s.blockCountByPrefixLen[2] = 10;
  s.blockCountByPrefixLen[4] = 32;

  const std::string result = s.toString();
  assert(!result.empty());

  // Spot-check that key substrings appear.
  assert(result.find("1234 terms") != std::string::npos);
  assert(result.find("42 blocks") != std::string::npos);
  assert(result.find("index FST") != std::string::npos);
  assert(result.find("by prefix length") != std::string::npos);

  // --- 4. Zero-block case: no histogram section. ---
  Stats s2("_1", "body");
  const std::string r2 = s2.toString();
  assert(!r2.empty());
  assert(r2.find("by prefix length") == std::string::npos);

  std::puts("PASS: blocktree/Stats");
  return 0;
}
