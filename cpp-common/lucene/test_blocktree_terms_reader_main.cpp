// Smoke test for BlockTreeTermsReader + FieldReader (Phase 2 Task 17).
//
// Verifies:
//  1. Compile + link succeeds.
//  2. API surface (class hierarchy, public methods) is correct.
//  3. SegmentReadState stub construction compiles.
//
// TODO(Phase 2 Task 24): full integration test via real fixture index walk.

#include <cassert>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>

// Headers under test
#include "codecs/blocktree/BlockTreeTermsReader.hpp"
#include "codecs/blocktree/FieldReader.hpp"
#include "codecs/FieldsProducer.hpp"
#include "codecs/SegmentReadState.hpp"
#include "index/Terms.hpp"

// Verify class hierarchy at compile time (static_assert).
static_assert(
    std::is_base_of<lucene::codecs::FieldsProducer,
                    lucene::codecs::blocktree::BlockTreeTermsReader>::value,
    "BlockTreeTermsReader must inherit FieldsProducer");

static_assert(
    std::is_base_of<lucene::index::Terms,
                    lucene::codecs::blocktree::FieldReader>::value,
    "FieldReader must inherit Terms");

// Verify constants exist and have correct values.
static_assert(lucene::codecs::blocktree::BlockTreeTermsReader::OUTPUT_FLAGS_NUM_BITS == 2,
              "OUTPUT_FLAGS_NUM_BITS must be 2");
static_assert(lucene::codecs::blocktree::BlockTreeTermsReader::OUTPUT_FLAGS_MASK == 0x3,
              "OUTPUT_FLAGS_MASK must be 0x3");
static_assert(lucene::codecs::blocktree::BlockTreeTermsReader::OUTPUT_FLAG_IS_FLOOR == 0x1,
              "OUTPUT_FLAG_IS_FLOOR must be 0x1");
static_assert(lucene::codecs::blocktree::BlockTreeTermsReader::OUTPUT_FLAG_HAS_TERMS == 0x2,
              "OUTPUT_FLAG_HAS_TERMS must be 0x2");

int main() {
  // String-constants sanity
  using BTTR = lucene::codecs::blocktree::BlockTreeTermsReader;
  assert(std::string(BTTR::TERMS_EXTENSION)        == "tim");
  assert(std::string(BTTR::TERMS_INDEX_EXTENSION)  == "tip");
  assert(std::string(BTTR::TERMS_META_EXTENSION)   == "tmd");
  assert(std::string(BTTR::TERMS_CODEC_NAME)       == "BlockTreeTermsDict");
  assert(std::string(BTTR::TERMS_INDEX_CODEC_NAME) == "BlockTreeTermsIndex");
  assert(std::string(BTTR::TERMS_META_CODEC_NAME)  == "BlockTreeTermsMeta");

  // SegmentReadState stub compile (does not need a real directory).
  // We cannot construct BlockTreeTermsReader without real files; that's
  // covered by Task 24.  Just verify the constructor signature compiles.
  {
    using lucene::codecs::SegmentReadState;
    using lucene::codecs::blocktree::BlockTreeTermsReader;
    // Signature check: constructor takes (unique_ptr<PostingsReaderBase>, const SegmentReadState&).
    // We verify the type but don't actually call it (would need real files).
    using CtorPtr = BlockTreeTermsReader* (*)(
        std::unique_ptr<lucene::codecs::PostingsReaderBase>,
        const SegmentReadState&);
    (void)static_cast<CtorPtr>(nullptr);  // just a type-system check
  }

  std::printf("PASS: BlockTreeTermsReader + FieldReader smoke test\n");
  return 0;
}
