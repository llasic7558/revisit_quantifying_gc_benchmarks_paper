// Phase 4 Task 5 — test_skip_writer_main.cpp
//
// Round-trip test for MultiLevelSkipListWriter + Lucene90SkipWriter.
//
// Strategy:
//   1. Create an in-memory IndexOutput (VecIndexOut) that buffers bytes
//      and tracks a file pointer.
//   2. Write skip data via Lucene90SkipWriter::bufferSkip() + writeSkip().
//   3. Feed the resulting bytes to Lucene90SkipReader via a VecIn IndexInput.
//   4. Assert that skipTo() returns the expected doc counts and file pointers.
//
// We test:
//   - No-pos, no-pay skip list (simplest case).
//   - With-pos skip list (fieldHasPositions=true, no pay).
//   - Multi-level skip list (df large enough for 2 levels).
//   - resetSkip() + re-use for a second term on the same writer.

#include "codecs/lucene90/Lucene90SkipWriter.hpp"
#include "codecs/lucene90/Lucene90SkipReader.hpp"
#include "store/DataOutput.hpp"
#include "store/IndexInput.hpp"
#include "store/IndexOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#include <stdexcept>
#include <utility>

// ============================================================================
// In-memory I/O helpers
// ============================================================================

namespace {

// ---------------------------------------------------------------------------
// VecIndexOut — in-memory IndexOutput backed by a vector<uint8_t>.
// Tracks getFilePointer() so the writer can read it.
// ---------------------------------------------------------------------------
class VecIndexOut : public lucene::store::IndexOutput {
 public:
  std::vector<uint8_t> buf;
  int64_t startOffset = 0;  // Simulates a non-zero base file pointer.

  explicit VecIndexOut(int64_t baseOffset = 0)
      : lucene::store::IndexOutput("VecIndexOut", "VecIndexOut"),
        startOffset(baseOffset) {}

  void writeByte(uint8_t b) override { buf.push_back(b); }
  void writeBytes(const uint8_t* src, size_t n) override {
    buf.insert(buf.end(), src, src + n);
  }
  int64_t getFilePointer() const override {
    return startOffset + static_cast<int64_t>(buf.size());
  }
  int64_t getChecksum() const override { return 0; }
  void close() override {}

  // Advance the logical offset without writing bytes (simulates writing
  // postings before the skip is collected).
  void advance(int64_t n) { startOffset += n; }
};

// ---------------------------------------------------------------------------
// VecIn — in-memory IndexInput backed by a vector<uint8_t>.
// ---------------------------------------------------------------------------
class VecIn : public lucene::store::IndexInput {
 public:
  const std::vector<uint8_t>* src;
  size_t pos_ = 0;
  size_t base_ = 0;
  size_t len_ = 0;

  explicit VecIn(const std::vector<uint8_t>& s, std::string name = "test")
      : lucene::store::IndexInput(std::move(name)),
        src(&s), pos_(0), base_(0), len_(s.size()) {}

 public:
  // Ctor for slice/clone (also used by make_shared)
  VecIn(const std::vector<uint8_t>& s,
        size_t base, size_t len, std::string name)
      : lucene::store::IndexInput(std::move(name)),
        src(&s), pos_(base), base_(base), len_(len) {}


  uint8_t readByte() override {
    if (pos_ >= base_ + len_) throw lucene::EOFException("VecIn EOF");
    return (*src)[pos_++];
  }
  void readBytes(uint8_t* dst, size_t n) override {
    if (pos_ + n > base_ + len_) throw lucene::EOFException("VecIn EOF");
    std::memcpy(dst, src->data() + pos_, n);
    pos_ += n;
  }
  int64_t getFilePointer() const override { return static_cast<int64_t>(pos_); }
  void seek(int64_t p) override { pos_ = static_cast<size_t>(p); }
  int64_t length() const override { return static_cast<int64_t>(len_); }
  std::shared_ptr<lucene::store::IndexInput> slice(
      const std::string& desc, int64_t offset, int64_t sliceLen) override {
    return std::make_shared<VecIn>(*src,
                                   static_cast<size_t>(offset),
                                   static_cast<size_t>(sliceLen),
                                   desc);
  }
  std::shared_ptr<lucene::store::DataInput> clone() const override {
    auto c = std::make_shared<VecIn>(*src, base_, len_, resourceDescription);
    c->pos_ = pos_;
    return c;
  }
  void close() override {}
};

}  // namespace

// ============================================================================
// Tests
// ============================================================================

// ---------------------------------------------------------------------------
// test_no_pos_single_level()
//
// Build a 1-level skip list with 3 skip entries (no pos, no pay).
//
// blockSize=128, df = 3*128 = 384.
// bufferSkip calls at numDocs=128, 256, 384.
//
// Expected skip format (level 0 only, 3 entries):
//   entry 0: vint(doc0), vlong(docPtrDelta0), vint(0=impactsLen)
//   entry 1: vint(doc1-doc0), vlong(docPtrDelta1), vint(0)
//   entry 2: vint(doc2-doc1), vlong(docPtrDelta2), vint(0)
//
// No level-length table needed (single level).
// ---------------------------------------------------------------------------
static void test_no_pos_single_level() {
  const int32_t BLOCK = 128;
  const int32_t MAX_LEVELS = 4;
  const int32_t DF = 3 * BLOCK;  // 384

  // docOut starts at offset 0. We'll advance its file pointer to simulate
  // writing posting blocks.
  VecIndexOut docOut(0);
  // Skip output stream
  VecIndexOut skipOut;

  lucene::codecs::lucene90::Lucene90SkipWriter writer(
      MAX_LEVELS, BLOCK, DF, &docOut, nullptr, nullptr);
  writer.setField(/*hasPos=*/false, /*hasOffsets=*/false, /*hasPayloads=*/false);
  writer.resetSkip();

  // Block 0: docs [0..127], last doc = 127, doc pointer after block = 1000
  docOut.advance(1000);  // docOut now at fp=1000
  writer.bufferSkip(/*doc=*/127, /*numDocs=*/128,
                    /*docFP=*/0, /*posFP=*/0,
                    /*posBufferUpto=*/0, /*payloadByteUpto=*/0, /*payFP=*/0);

  // Block 1: docs [128..255], last doc = 255, doc pointer after block = 2000
  docOut.advance(1000);  // fp=2000
  writer.bufferSkip(/*doc=*/255, /*numDocs=*/256,
                    0, 0, 0, 0, 0);

  // Block 2: docs [256..383], last doc = 383, doc pointer after block = 3000
  docOut.advance(1000);  // fp=3000
  writer.bufferSkip(/*doc=*/383, /*numDocs=*/384,
                    0, 0, 0, 0, 0);

  int64_t skipPointer = writer.writeSkip(skipOut);
  assert(skipPointer == 0 && "skip starts at fp=0 in a fresh skipOut");

  // Feed to reader
  auto stream = std::make_shared<VecIn>(skipOut.buf);

  lucene::codecs::lucene90::Lucene90SkipReader reader(
      stream, MAX_LEVELS, /*hasPos=*/false, /*hasOffsets=*/false, /*hasPayloads=*/false);

  // df=384 → trim(384)=383 (384%128==0, so trim subtracts 1)
  // numberOfSkipLevels: 383/128=2, log_8(2)=0, so 1+0=1 → 1 level
  reader.init(skipPointer, /*docBase=*/0,
              /*posBase=*/0, /*payBase=*/0, /*df=*/DF);

  // skipTo(200): should skip past doc 127 (entry 0) and stop before entry 1 (doc 255)
  {
    int result = reader.skipTo(200);
    // After entry 0 loaded: lastDoc=127, docPointer=1000, numSkipped=128
    // After entry 1 loaded: numSkipped=256, skipDoc=255. 200 <= 255 → step down.
    // result = 256 - 128 - 1 = 127
    assert(result == 127 && "skipTo(200) should return 127");
    assert(reader.getDoc() == 127 && "lastDoc should be 127");
    assert(reader.getDocPointer() == 1000 && "docPointer should be 1000");
  }

  std::printf("  test_no_pos_single_level: PASSED\n");
}

// ---------------------------------------------------------------------------
// test_with_pos_single_level()
//
// Same as above but with positions (no payloads).
// Adds posPointerDelta + posBufferUpto to each entry.
// ---------------------------------------------------------------------------
static void test_with_pos_single_level() {
  const int32_t BLOCK = 128;
  const int32_t MAX_LEVELS = 4;
  const int32_t DF = 2 * BLOCK;  // 256

  VecIndexOut docOut(0);
  VecIndexOut posOut(0);
  VecIndexOut skipOut;

  lucene::codecs::lucene90::Lucene90SkipWriter writer(
      MAX_LEVELS, BLOCK, DF, &docOut, &posOut, nullptr);
  writer.setField(/*hasPos=*/true, /*hasOffsets=*/false, /*hasPayloads=*/false);
  writer.resetSkip();

  // Block 0: docFP→500, posFP→800, posBufferUpto=10
  docOut.advance(500);
  posOut.advance(800);
  writer.bufferSkip(127, BLOCK, 0, /*posFP=*/800, /*posBufferUpto=*/10, 0, 0);

  // Block 1: docFP→1000, posFP→1600, posBufferUpto=20
  docOut.advance(500);
  posOut.advance(800);
  writer.bufferSkip(255, 2 * BLOCK, 0, /*posFP=*/1600, /*posBufferUpto=*/20, 0, 0);

  int64_t skipPointer = writer.writeSkip(skipOut);
  assert(skipPointer == 0);

  auto stream = std::make_shared<VecIn>(skipOut.buf);
  lucene::codecs::lucene90::Lucene90SkipReader reader(
      stream, MAX_LEVELS, /*hasPos=*/true, /*hasOffsets=*/false, /*hasPayloads=*/false);

  // df=256 → trim(256)=255 (256%128==0 → subtract 1 → 255)
  reader.init(skipPointer, 0, 0, 0, DF);

  // skipTo(150): loads entry 0 (doc=127), then sees 255 ≥ 150 → done
  {
    int result = reader.skipTo(150);
    // loadNextSkip(0) → setLast(lastDoc=0,docPtr=0,posPtr=0,posBuf=0)
    //                  → numSkipped=128, skipDoc=127
    //   127 < 150 → loadNextSkip again
    // loadNextSkip(0) → setLast(lastDoc=127,docPtr=500,posPtr=800,posBuf=10)
    //                  → numSkipped=256, skipDoc=255
    //   150 ≤ 255 → step down
    // result = 256-128-1 = 127
    assert(result == 127);
    assert(reader.getDoc() == 127);
    assert(reader.getDocPointer() == 500);
    assert(reader.getPosPointer() == 800);
    assert(reader.getPosBufferUpto() == 10);
  }

  std::printf("  test_with_pos_single_level: PASSED\n");
}

// ---------------------------------------------------------------------------
// test_two_level_skip()
//
// Build a 2-level skip list. blockSize=128, skipMultiplier=8.
//
// Use df=1025 (not 1024). Reasoning:
//   - Writer: df=1025 → numberOfSkipLevels = 1 + log(1025/128, 8) = 1 + log(8,8) = 2.
//   - Reader: trim(1025) = 1025 (1025%128==1 ≠ 0) → 1025/128=8 → log(8,8)=1 → 2 levels.
//   Both writer and reader agree on 2 levels.
//   Using df=1024 would cause trim(1024)=1023, 1023/128=7, log(7,8)=0 → 1 level in
//   reader but 2 levels written — format mismatch.
//
// Skip entries: 8 calls at numDocs=128,256,...,1024.
// Level-1 entry is written at numDocs=1024 (8th entry, since (1024/128)%8==0).
//
// After writeSkip() the layout is:
//   [level1Length : vlong] [level1 data] [level0 data]
// ---------------------------------------------------------------------------
static void test_two_level_skip() {
  const int32_t BLOCK = 128;
  const int32_t MAX_LEVELS = 4;
  // df=1025: writer gets 2 levels; trim(1025)=1025 so reader also gets 2 levels.
  const int32_t DF = 8 * BLOCK + 1;  // 1025

  VecIndexOut docOut(0);
  VecIndexOut skipOut;

  lucene::codecs::lucene90::Lucene90SkipWriter writer(
      MAX_LEVELS, BLOCK, DF, &docOut, nullptr, nullptr);
  writer.setField(false, false, false);
  writer.resetSkip();

  // Write 8 skip entries at block boundaries; the 8th also produces a level-1 entry.
  // Each advance is a fixed 1000 bytes so cumulative fp after i entries = i * 1000.
  for (int32_t i = 1; i <= 8; ++i) {
    int32_t doc  = i * BLOCK - 1;  // 127, 255, ..., 1023
    int32_t docs = i * BLOCK;      // 128, 256, ..., 1024
    docOut.advance(1000);           // uniform: fp = i * 1000
    writer.bufferSkip(doc, docs, 0, 0, 0, 0, 0);
  }

  int64_t skipPointer = writer.writeSkip(skipOut);
  assert(skipPointer == 0);

  // skipTo(900): should land at doc=767 (entry 6, numDocs=768, fp=6000)
  // because entry 7 has doc=895, and 900>895, so we load entry 7 too, landing lastDoc=895.
  // Actually: entry for numDocs=896 would be doc=895. Let's trace:
  //   We have entries: doc=127(fp=1000), 255(fp=2000), ..., 1023(fp=8000).
  //   skipTo(900):
  //     L1 check: skipDoc_[1]=0 initially; at level 0, target=900 > skipDoc_[0]=0.
  //     Load entries until skipDoc[0] >= 900.
  //     Entry 7 (numDocs=896): doc=895, fp=7000. 900 > 895 → continue.
  //     Entry 8 (numDocs=1024): doc=1023, fp=8000. 900 ≤ 1023 → stop.
  //     lastDoc = 895, docPtr = 7000. result = 1024 - 128 - 1 = 895 (or similar).
  {
    auto stream = std::make_shared<VecIn>(skipOut.buf);
    lucene::codecs::lucene90::Lucene90SkipReader reader(
        stream, MAX_LEVELS, false, false, false);
    reader.init(skipPointer, 0, 0, 0, DF);

    int result = reader.skipTo(900);
    (void)result;
    assert(reader.getDoc() == 895);
    assert(reader.getDocPointer() == 7000LL);
  }

  // Full exhaustion: skipTo(9999) — should land at the last valid entry (doc=1023, fp=8000)
  {
    auto stream2 = std::make_shared<VecIn>(skipOut.buf);
    lucene::codecs::lucene90::Lucene90SkipReader reader2(
        stream2, MAX_LEVELS, false, false, false);
    reader2.init(skipPointer, 0, 0, 0, DF);

    int result = reader2.skipTo(9999);
    (void)result;
    assert(reader2.getDoc() == 1023);
    assert(reader2.getDocPointer() == 8000LL);
  }

  std::printf("  test_two_level_skip: PASSED\n");
}

// ---------------------------------------------------------------------------
// test_reset_and_reuse()
//
// Verify that resetSkip() + bufferSkip() for a second term works correctly.
// The writer is reused for a new term with different file pointers.
// ---------------------------------------------------------------------------
static void test_reset_and_reuse() {
  const int32_t BLOCK = 128;
  const int32_t MAX_LEVELS = 4;
  const int32_t DF = 2 * BLOCK;  // 256

  VecIndexOut docOut(0);
  VecIndexOut skipOut;

  lucene::codecs::lucene90::Lucene90SkipWriter writer(
      MAX_LEVELS, BLOCK, DF, &docOut, nullptr, nullptr);
  writer.setField(false, false, false);

  // ---- Term 1 ----
  writer.resetSkip();
  docOut.advance(500);
  writer.bufferSkip(127, BLOCK, 0, 0, 0, 0, 0);
  docOut.advance(500);
  writer.bufferSkip(255, 2 * BLOCK, 0, 0, 0, 0, 0);
  int64_t skipPtr1 = writer.writeSkip(skipOut);

  // ---- Term 2 ----
  writer.resetSkip();
  // docOut is now at fp=1000; term 2 starts here.
  int64_t term2DocBase = docOut.getFilePointer();  // 1000
  docOut.advance(300);  // fp→1300
  writer.bufferSkip(127, BLOCK, 0, 0, 0, 0, 0);
  docOut.advance(300);  // fp→1600
  writer.bufferSkip(255, 2 * BLOCK, 0, 0, 0, 0, 0);
  int64_t skipPtr2 = writer.writeSkip(skipOut);

  assert(skipPtr2 > skipPtr1 && "second term skip must start after first");

  // Read term 2's skip data
  auto stream = std::make_shared<VecIn>(skipOut.buf);
  lucene::codecs::lucene90::Lucene90SkipReader reader(
      stream, MAX_LEVELS, false, false, false);
  reader.init(skipPtr2, term2DocBase, 0, 0, DF);

  {
    int result = reader.skipTo(200);
    (void)result;
    // Entry 0 for term 2: docPtr=1000+300=1300 (base 1000, delta 300)
    // Entry 1 for term 2: docPtr=1000+300+300=1600
    // skipTo(200): loads entry 0 (doc=127,ptr=1300), then entry 1 (doc=255,ptr=1600)
    // 200 ≤ 255 → done. lastDoc=127, docPtr=1300.
    assert(reader.getDoc() == 127);
    assert(reader.getDocPointer() == 1300LL);
  }

  std::printf("  test_reset_and_reuse: PASSED\n");
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main() {
  std::printf("test_skip_writer_main:\n");

  test_no_pos_single_level();
  test_with_pos_single_level();
  test_two_level_skip();
  test_reset_and_reuse();

  std::printf("test_skip_writer_main: all 4 tests passed\n");
  return 0;
}
