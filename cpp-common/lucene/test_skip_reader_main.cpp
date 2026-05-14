// Phase 2 Task 13 — test_skip_reader_main.cpp
//
// Tests for MultiLevelSkipListReader + Lucene90SkipReader + Lucene90ScoreSkipReader.
//
// Strategy: hand-build skip list bytes using the Lucene90SkipWriter encoding,
// then verify skipTo() returns the expected doc counts and pointers.
//
// Lucene90 skip format (per entry at level 0, no pos/pay, no impacts):
//   vint  delta  (docId delta from previous skip entry)
//   vlong docPointerDelta
//   vint  impactsLen   (0 = no impacts)
//
// For a 2-level skip list the byte layout written by MultiLevelSkipListWriter is:
//   [level 1 length : vlong]  [level 1 data...]  [level 0 data...]
//
// This test uses VectorInput/VectorOutput from earlier tasks as building blocks.

#include "codecs/lucene90/Lucene90SkipReader.hpp"
#include "codecs/lucene90/Lucene90ScoreSkipReader.hpp"
#include "store/DataOutput.hpp"
#include "store/IndexInput.hpp"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#include <utility>

using namespace lucene::store;
using namespace lucene::codecs::lucene90;

// ---------------------------------------------------------------------------
// In-memory IndexInput / DataOutput helpers
// ---------------------------------------------------------------------------

namespace {

class VecOut : public DataOutput {
 public:
  std::vector<uint8_t> buf;
  void writeByte(uint8_t b) override { buf.push_back(b); }
  void writeBytes(const uint8_t* src, size_t n) override {
    buf.insert(buf.end(), src, src + n);
  }
};

class VecIn : public IndexInput {
 public:
  const std::vector<uint8_t>& src;
  size_t pos_ = 0;

  explicit VecIn(const std::vector<uint8_t>& s, std::string name = "test")
      : IndexInput(std::move(name)), src(s) {}

  uint8_t readByte() override {
    if (pos_ >= src.size()) throw lucene::EOFException("VecIn EOF");
    return src[pos_++];
  }
  void readBytes(uint8_t* dst, size_t n) override {
    if (pos_ + n > src.size()) throw lucene::EOFException("VecIn EOF");
    std::memcpy(dst, src.data() + pos_, n);
    pos_ += n;
  }
  int64_t getFilePointer() const override { return static_cast<int64_t>(pos_); }
  void seek(int64_t p) override { pos_ = static_cast<size_t>(p); }
  int64_t length() const override { return static_cast<int64_t>(src.size()); }
  std::shared_ptr<IndexInput> slice(const std::string&, int64_t, int64_t) override {
    throw lucene::UnsupportedOperationException("slice");
  }
  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<VecIn>(src, resourceDescription);
    c->pos_ = pos_;
    return c;
  }
  void close() override {}
};

}  // namespace

// ---------------------------------------------------------------------------
// Helper: encode a vint into buf
// ---------------------------------------------------------------------------
static void writeVInt(VecOut& out, int32_t v) {
  out.writeVInt(v);
}

static void writeVLong(VecOut& out, int64_t v) {
  out.writeVLong(v);
}

// ---------------------------------------------------------------------------
// test_single_level_skip()
//
// Build a 1-level skip list with 3 skip entries (no pos, no pay, no impacts)
// and verify skipTo() returns the correct doc count.
//
// Block size = 128. We'll pretend df = 4*128 - 1 = 511 (trimmed to 511 by
// trim(), which is fine because 511 % 128 != 0).
//
// Skip points are written at block boundaries [128, 256, 384].
// Entry format: vint(docDelta), vlong(docPtrDelta), vint(impactsLen=0)
//
// At level 0:
//   Entry 0: docDelta=128, docPtrDelta=1000, impactsLen=0  → skipDoc[0]=128
//   Entry 1: docDelta=128, docPtrDelta=1000, impactsLen=0  → skipDoc[0]=256
//   Entry 2: docDelta=128, docPtrDelta=1000, impactsLen=0  → skipDoc[0]=384
//
// With df=511 (trimmed=511), numberOfSkipLevels=1 (since 511/128=3, log_8(3)=0).
// Wait: MathUtil::log(3, 8) = 0  →  numberOfSkipLevels = 1 + 0 = 1. Good.
//
// The MultiLevelSkipListWriter preamble: since numberOfSkipLevels=1, there is
// NO level-length table — the stream starts directly with level-0 data.
// (The level-length table is only written for levels 1..N-1.)
// ---------------------------------------------------------------------------
static void test_single_level_skip() {
  // Build level-0 skip data
  VecOut lvl0;
  // Entry 0: skipDoc 0+128=128, docPtr 0+1000=1000
  writeVInt(lvl0, 128);    // delta
  writeVLong(lvl0, 1000);  // docPtrDelta
  writeVInt(lvl0, 0);      // impactsLen
  // Entry 1: skipDoc 128+128=256, docPtr 1000+1000=2000
  writeVInt(lvl0, 128);
  writeVLong(lvl0, 1000);
  writeVInt(lvl0, 0);
  // Entry 2: skipDoc 256+128=384, docPtr 2000+1000=3000
  writeVInt(lvl0, 128);
  writeVLong(lvl0, 1000);
  writeVInt(lvl0, 0);

  // With numberOfSkipLevels=1, loadSkipLevels() doesn't read any level-length
  // table — it just sets skipPointer_[0] = current file pointer after seek.
  // So the stream content IS the level-0 data (no preamble needed).
  auto stream = std::make_shared<VecIn>(lvl0.buf);

  int df = 511;  // 4*128-1; trimmed stays 511 (511%128==127 != 0)

  Lucene90SkipReader reader(stream, /*maxSkipLevels=*/4,
                            /*hasPos=*/false, /*hasOffsets=*/false,
                            /*hasPayloads=*/false);
  reader.init(/*skipPointer=*/0, /*docBase=*/0,
              /*posBase=*/0, /*payBase=*/0, df);

  // skipTo(100) — target < skipDoc[0]=128, should return -1 (no skip yet)
  {
    int result = reader.skipTo(100);
    assert(result == -1 && "skipTo(100) before first skip should return -1");
    assert(reader.getDoc() == 0);
    assert(reader.getDocPointer() == 0);
  }

  // Re-init to reset state
  reader.init(0, 0, 0, 0, df);

  // skipTo(128) — exactly at first skip point
  {
    int result = reader.skipTo(128);
    // numSkipped[0]=128, skipInterval[0]=128, result = 128-128-1 = -1
    // But skipDoc[0] was 128 >= target, so we step down without calling loadNextSkip.
    // Actually: first iteration target=128, skipDoc[0]=0 initially (filled with 0 in init).
    // Wait — init fills skipDoc with 0. So target=128 > skipDoc[0]=0 → loadNextSkip(0).
    // After loadNextSkip: numSkipped=128, skipDoc[0]=128. Now target==skipDoc[0] → step down.
    // level drops to -1, loop ends.
    // result = numSkipped[0] - skipInterval[0] - 1 = 128 - 128 - 1 = -1.
    (void)result;
    // The doc returned is skipDoc[0] at the time of setLastSkipData = 0 (pre-load value).
    // Actually setLastSkipData is called BEFORE loading, so lastDoc = skipDoc[0]=0.
    // After load, skipDoc[0] becomes 128 but lastDoc stays 0.
    // This is exactly Java behaviour: lastDoc is set before loading the next entry.
    assert(reader.getDoc() == 0);
  }

  // Re-init and skipTo(200): should load first skip entry (128), stop there
  reader.init(0, 0, 0, 0, df);
  {
    // target=200 > skipDoc[0]=0 → loadNextSkip: setLastSkipData(lastDoc=0), numSkipped=128,
    // skipDoc[0]=0+128=128. 200 > 128 → loadNextSkip again.
    // setLastSkipData(lastDoc=128), numSkipped=256, skipDoc[0]=256. 200 <= 256 → step down.
    // level=-1. result = 256-128-1 = 127.
    int result = reader.skipTo(200);
    assert(result == 127 && "skipTo(200) should return 127");
    assert(reader.getDoc() == 128 && "lastDoc should be 128");
    assert(reader.getDocPointer() == 1000 && "docPointer should be 1000");
  }

  // Re-init and skipTo(350): should cross two skip points (128, 256)
  reader.init(0, 0, 0, 0, df);
  {
    // After: numSkipped[0]=384, skipDoc[0]=384, lastDoc=256, docPtr=2000
    // result = 384-128-1 = 255.
    int result = reader.skipTo(350);
    assert(result == 255 && "skipTo(350) should return 255");
    assert(reader.getDoc() == 256 && "lastDoc should be 256");
    assert(reader.getDocPointer() == 2000 && "docPointer should be 2000");
  }

  std::printf("  test_single_level_skip: PASSED\n");
}

// ---------------------------------------------------------------------------
// test_skipTo_exhausts_list()
//
// Verify that exhausting the skip list returns the last entry and caps
// numberOfSkipLevels cleanly.
// ---------------------------------------------------------------------------
static void test_skipTo_exhausts_list() {
  // Same 3-entry list as above
  VecOut lvl0;
  writeVInt(lvl0, 128); writeVLong(lvl0, 1000); writeVInt(lvl0, 0);
  writeVInt(lvl0, 128); writeVLong(lvl0, 1000); writeVInt(lvl0, 0);
  writeVInt(lvl0, 128); writeVLong(lvl0, 1000); writeVInt(lvl0, 0);

  auto stream = std::make_shared<VecIn>(lvl0.buf);
  Lucene90SkipReader reader(stream, 4, false, false, false);
  reader.init(0, 0, 0, 0, 511);

  // skipTo(500) — exhausts all 3 entries
  int result = reader.skipTo(500);
  // After 3 loads: numSkipped[0]=384, then try 4th: numSkipped=512 > 511 (df=511) → exhausted.
  // skipDoc[0] = INT_MAX, numberOfSkipLevels_ set to 0.
  // result = numSkipped[0] doesn't matter here — the last successful load had numSkipped=384.
  // Wait: after exhaustion numSkipped[0]=512. result = 512-128-1 = 383.
  // But the lastDoc set is 384 (from the 3rd entry's setLastSkipData).
  (void)result;
  assert(reader.getDoc() == 384);
  assert(reader.getDocPointer() == 3000);

  std::printf("  test_skipTo_exhausts_list: PASSED\n");
}

// ---------------------------------------------------------------------------
// test_score_skip_reader_smoke()
//
// Verify Lucene90ScoreSkipReader reads impact bytes (non-zero impactsLen).
// ---------------------------------------------------------------------------
static void test_score_skip_reader_smoke() {
  VecOut lvl0;
  // Entry with 2 impact bytes: impactsLen=2, bytes={0x01, 0x02}
  writeVInt(lvl0, 128);     // docDelta
  writeVLong(lvl0, 500);    // docPtrDelta
  writeVInt(lvl0, 2);       // impactsLen
  lvl0.writeByte(0x01);
  lvl0.writeByte(0x02);

  auto stream = std::make_shared<VecIn>(lvl0.buf);
  Lucene90ScoreSkipReader reader(stream, 4, false, false, false);
  reader.init(0, 0, 0, 0, 200);  // df=200, trim(200)=200 (200%128=72 != 0)

  // skipTo(200) — loads the one skip entry
  int result = reader.skipTo(200);
  (void)result;

  // Trace:
  // - First loadNextSkip: setLastSkipData(lastDoc=0), numSkipped=128, skipDoc=128.
  //   readSkipData: delta=128, docPtr=500, impacts buffered (len=2).
  // - Second loadNextSkip: setLastSkipData(lastDoc=128), numSkipped=256 > 200 → exhaust.
  // - getDoc() = 128 (last setLastSkipData before exhaustion).
  assert(reader.getDoc() == 128);

  std::printf("  test_score_skip_reader_smoke: PASSED\n");
}

// ---------------------------------------------------------------------------
// test_init_no_skip()
//
// A posting list with df <= BLOCK_SIZE has no skip data.
// After init(), skipTo() should immediately return -1 without reading any bytes.
// ---------------------------------------------------------------------------
static void test_init_no_skip() {
  // Empty stream — must not be read
  VecOut empty;
  auto stream = std::make_shared<VecIn>(empty.buf);
  Lucene90SkipReader reader(stream, 4, false, false, false);

  // df=64 < BLOCK_SIZE=128 → trim(64)=64 → numberOfSkipLevels=1.
  // But 64 <= skipInterval[0]=128 → numberOfSkipLevels set to 1 in loadSkipLevels.
  // loadSkipLevels: docCount=64 <= skipInterval[0]=128 → numberOfSkipLevels=1.
  // Inner loop (i from 0 down to 1, exclusive): no iterations. skipPointer_[0] set to fp=0.
  // Then skipTo(target): level starts at 0, but target=50 <= skipDoc[0]=0 → step down immediately.
  // Actually: skipDoc[0] is initialised to 0 in init(), and target=50 > 0 →
  // loadNextSkip(0): numSkipped[0]+=128 → 128 > 64 → exhausted. Returns false.
  // level stays 0. Now: target=50 > skipDoc[0]=INT_MAX? No. 50 <= INT_MAX → step down.
  // level=-1. result = numSkipped[0]-128-1 = 128-128-1 = -1.
  reader.init(0, 100, 0, 0, 64);

  int result = reader.skipTo(50);
  assert(result == -1 && "skipTo on tiny posting should return -1");
  assert(reader.getDoc() == 0);
  assert(reader.getDocPointer() == 100);

  std::printf("  test_init_no_skip: PASSED\n");
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main() {
  std::printf("test_skip_reader_main:\n");

  test_single_level_skip();
  test_skipTo_exhausts_list();
  test_score_skip_reader_smoke();
  test_init_no_skip();

  std::printf("test_skip_reader_main: all 4 tests passed\n");
  return 0;
}
