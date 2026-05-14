// Phase 2 Task 20 — smoke test for Lucene90NormsFormat + NormsProducer.
//
// Full fixture-based integration test deferred to Task 24 (requires writer side
// to produce .nvd/.nvm files).  This test verifies:
//   1. compile + link succeeds.
//   2. NormsEntry field defaults are correct.
//   3. Lucene90NormsFormat can be constructed.
//   4. IndexedDISI stub throws the expected error.
//
// TODO(Phase 2 Task 24): full integration via fixture walk.

#include <cassert>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>

#include "codecs/lucene90/Lucene90NormsFormat.hpp"
#include "codecs/lucene90/Lucene90NormsProducer.hpp"
#include "codecs/lucene90/IndexedDISI.hpp"

int main() {
  int tests_run = 0;
  int tests_passed = 0;

  // ---- Test 1: NormsEntry defaults ----------------------------------------
  {
    ++tests_run;
    lucene::codecs::lucene90::NormsEntry entry;
    assert(entry.docsWithFieldOffset == 0);
    assert(entry.docsWithFieldLength == 0);
    assert(entry.numDocsWithField == 0);
    assert(entry.bytesPerNorm == 0);
    assert(entry.normsOffset == 0);
    assert(entry.jumpTableEntryCount == 0);
    assert(entry.denseRankPower == 0);
    ++tests_passed;
    std::printf("  [PASS] NormsEntry defaults are zero-initialised\n");
  }

  // ---- Test 2: Lucene90NormsFormat construction ---------------------------
  {
    ++tests_run;
    lucene::codecs::lucene90::Lucene90NormsFormat fmt;
    // Verify string constants
    assert(std::string(lucene::codecs::lucene90::Lucene90NormsFormat::DATA_CODEC) ==
           "Lucene90NormsData");
    assert(std::string(lucene::codecs::lucene90::Lucene90NormsFormat::DATA_EXTENSION) == "nvd");
    assert(std::string(lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_CODEC) ==
           "Lucene90NormsMetadata");
    assert(std::string(lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_EXTENSION) == "nvm");
    assert(lucene::codecs::lucene90::Lucene90NormsFormat::VERSION_START == 0);
    assert(lucene::codecs::lucene90::Lucene90NormsFormat::VERSION_CURRENT == 0);
    ++tests_passed;
    std::printf("  [PASS] Lucene90NormsFormat constants are correct\n");
  }

  // ---- Test 3: IndexedDISI stub throws ------------------------------------
  {
    ++tests_run;
    bool threw = false;
    try {
      // IndexedDISI ctor always throws (stub).
      lucene::codecs::lucene90::IndexedDISI disi(
          nullptr, nullptr, 0, 0, 0);
      (void)disi;
    } catch (const std::runtime_error& e) {
      threw = true;
      std::string msg(e.what());
      assert(msg.find("sparse path not yet implemented") != std::string::npos);
    }
    assert(threw && "IndexedDISI stub should have thrown");
    ++tests_passed;
    std::printf("  [PASS] IndexedDISI stub throws std::runtime_error\n");
  }

  // ---- Test 4: IndexedDISI static factory stubs throw --------------------
  {
    ++tests_run;
    bool threw1 = false;
    bool threw2 = false;
    try {
      lucene::codecs::lucene90::IndexedDISI::createBlockSlice(
          nullptr, "docs", 0, 0, 0);
    } catch (const std::runtime_error&) {
      threw1 = true;
    }
    try {
      lucene::codecs::lucene90::IndexedDISI::createJumpTable(
          nullptr, 0, 0, 0);
    } catch (const std::runtime_error&) {
      threw2 = true;
    }
    assert(threw1 && "createBlockSlice should throw");
    assert(threw2 && "createJumpTable should throw");
    ++tests_passed;
    std::printf("  [PASS] IndexedDISI static factory stubs throw\n");
  }

  // ---- Summary -------------------------------------------------------------
  std::printf("\ntest_norms_producer_main: %d/%d tests passed\n",
              tests_passed, tests_run);
  return (tests_passed == tests_run) ? 0 : 1;
}
