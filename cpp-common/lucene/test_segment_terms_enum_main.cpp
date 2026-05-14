// Smoke test for SegmentTermsEnum + SegmentTermsEnumFrame (Phase 2 Task 18).
//
// Tests:
//  1. Headers compile cleanly.
//  2. ByteArrayDataInput works correctly (read/rewind/position).
//  3. CompressionAlgorithm dispatch compiles + NO_COMPRESSION round-trips.
//  4. TermsEnum / SeekStatus types are complete.
//
// Full integration (seeking/iterating over a real .tim file) is deferred to
// Task 24 (fixture walk).
//
// TODO(Phase 2 Task 24): full integration via fixture walk.

#include <cassert>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <memory>

#include "codecs/blocktree/CompressionAlgorithm.hpp"
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "codecs/blocktree/SegmentTermsEnumFrame.hpp"
#include "index/TermsEnum.hpp"
#include "store/ByteArrayDataInput.hpp"

// ---------------------------------------------------------------------------
// ByteArrayDataInput smoke test
// ---------------------------------------------------------------------------

static void testByteArrayDataInput() {
  const uint8_t data[] = {0x01, 0x02, 0x03, 0x04, 0x05};
  lucene::store::ByteArrayDataInput in(data, 0, 5);

  assert(in.getPosition() == 0);
  assert(in.readByte() == 0x01);
  assert(in.getPosition() == 1);

  // readVInt: single-byte varint
  lucene::store::ByteArrayDataInput in2(data, 0, 5);
  assert(in2.readVInt() == 1);

  // rewind
  in.rewind();
  assert(in.getPosition() == 0);
  assert(in.readByte() == 0x01);

  // skipBytes
  in.rewind();
  in.skipBytes(3);
  assert(in.getPosition() == 3);
  assert(in.readByte() == 0x04);

  // readBytes
  in.rewind();
  uint8_t buf[3];
  in.readBytes(buf, 3);
  assert(buf[0] == 0x01 && buf[1] == 0x02 && buf[2] == 0x03);

  // clone
  auto cloned = in.clone();
  assert(cloned != nullptr);
}

// ---------------------------------------------------------------------------
// CompressionAlgorithm smoke test
// ---------------------------------------------------------------------------

static void testCompressionAlgorithmNoCompression() {
  const uint8_t src[] = {0xAB, 0xCD, 0xEF, 0x12};
  lucene::store::ByteArrayDataInput in(src, 0, 4);

  uint8_t out[4] = {0};
  lucene::codecs::blocktree::compressionAlgorithmRead(
      lucene::codecs::blocktree::CompressionAlgorithm::NO_COMPRESSION,
      in, out, 4);

  assert(std::memcmp(src, out, 4) == 0);
}

static void testCompressionAlgorithmByCode() {
  using CA = lucene::codecs::blocktree::CompressionAlgorithm;
  assert(lucene::codecs::blocktree::compressionAlgorithmByCode(0) == CA::NO_COMPRESSION);
  assert(lucene::codecs::blocktree::compressionAlgorithmByCode(1) == CA::LOWERCASE_ASCII);
  assert(lucene::codecs::blocktree::compressionAlgorithmByCode(2) == CA::LZ4);

  bool threw = false;
  try {
    lucene::codecs::blocktree::compressionAlgorithmByCode(99);
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  assert(threw);
}

// ---------------------------------------------------------------------------
// SeekStatus enum smoke test
// ---------------------------------------------------------------------------

static void testSeekStatus() {
  using SS = lucene::index::SeekStatus;
  SS s = SS::FOUND;
  assert(s == SS::FOUND);
  assert(s != SS::NOT_FOUND);
  assert(s != SS::END);
}

// ---------------------------------------------------------------------------
// TermsEnum interface smoke test: default impls throw
// ---------------------------------------------------------------------------

static void testTermsEnumDefaultThrow() {
  struct MinimalEnum : lucene::index::TermsEnum {
    // All methods have default implementations that throw.
  };

  MinimalEnum e;
  bool threw = false;
  try {
    e.next();
  } catch (const std::logic_error&) {
    threw = true;
  }
  assert(threw);
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  testByteArrayDataInput();
  testCompressionAlgorithmNoCompression();
  testCompressionAlgorithmByCode();
  testSeekStatus();
  testTermsEnumDefaultThrow();

  // If we got here, all smoke tests passed.
  return 0;
}
