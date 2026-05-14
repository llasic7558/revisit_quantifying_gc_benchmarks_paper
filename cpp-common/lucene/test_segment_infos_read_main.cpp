// Phase 2 Task 4 test: SegmentInfo + SegmentCommitInfo + SegmentInfos round-trip.
//
// Strategy: build a minimal segments_N byte stream using SegmentInfos::write
// (test-only path), then read it back via SegmentInfos::readCommit, verifying
// all fields survive the round-trip.
//
// We do NOT exercise the .si file path (codec = null); Task 5 covers that.

#include "index/SegmentInfos.hpp"
#include "index/SegmentCommitInfo.hpp"
#include "index/SegmentInfo.hpp"
#include "codecs/CodecUtil.hpp"
#include "store/BufferedChecksumIndexInput.hpp"
#include "store/BufferedIndexOutput.hpp"
#include "store/Directory.hpp"
#include "store/IOContext.hpp"
#include "CorruptIndexException.hpp"
#include "IOException.hpp"

#include <array>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <utility>

using namespace lucene::store;
using namespace lucene::codecs;
using namespace lucene::index;

// ---------------------------------------------------------------------------
// In-memory I/O helpers (same pattern as test_codec_util_main.cpp)
// ---------------------------------------------------------------------------

class VectorOutput : public BufferedIndexOutput {
 public:
  std::vector<uint8_t> sink;
  explicit VectorOutput(std::string name) : BufferedIndexOutput(name, name) {}
  void writeInternal(int64_t pos, const uint8_t* buf, size_t len) override {
    if (static_cast<int64_t>(sink.size()) < pos + static_cast<int64_t>(len))
      sink.resize(static_cast<size_t>(pos + static_cast<int64_t>(len)));
    std::memcpy(sink.data() + pos, buf, len);
  }
  void close() override { flush(); }
};

class VectorInput : public IndexInput {
 public:
  const std::vector<uint8_t>& src;
  size_t pos_ = 0;
  explicit VectorInput(const std::vector<uint8_t>& s, std::string name = "test")
      : IndexInput(std::move(name)), src(s) {}
  uint8_t readByte() override {
    if (pos_ >= src.size()) throw lucene::EOFException("VectorInput EOF");
    return src[pos_++];
  }
  void readBytes(uint8_t* dst, size_t n) override {
    if (pos_ + n > src.size()) throw lucene::EOFException("VectorInput EOF");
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
    auto c = std::make_shared<VectorInput>(src, resourceDescription);
    c->pos_ = pos_;
    return c;
  }
  void close() override {}
};

// A minimal Directory that holds nothing on disk — just used as a handle for
// SegmentInfo construction.  readCommit will receive the ChecksumIndexInput
// directly, so Directory is only needed for the SegmentInfo dir() field.
class NullDirectory : public Directory {
 public:
  std::vector<std::string> listAll() override { return {}; }
  void deleteFile(const std::string&) override {}
  int64_t fileLength(const std::string&) override { return 0; }
  std::shared_ptr<IndexOutput> createOutput(const std::string&, const IOContext&) override {
    throw lucene::UnsupportedOperationException("NullDirectory::createOutput");
  }
  std::shared_ptr<IndexOutput> createTempOutput(const std::string&, const std::string&,
                                                  const IOContext&) override {
    throw lucene::UnsupportedOperationException("NullDirectory::createTempOutput");
  }
  void sync(const std::set<std::string>&) override {}
  void syncMetaData() override {}
  void rename(const std::string&, const std::string&) override {}
  std::shared_ptr<IndexInput> openInput(const std::string&, const IOContext&) override {
    throw lucene::UnsupportedOperationException("NullDirectory::openInput");
  }
  std::shared_ptr<Lock> obtainLock(const std::string&) override { return nullptr; }
  void close() override {}
};

// ---------------------------------------------------------------------------
// Test helpers
// ---------------------------------------------------------------------------

static std::array<uint8_t, 16> makeId(uint8_t fill) {
  std::array<uint8_t, 16> id{};
  id.fill(fill);
  return id;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

// Test 1: SegmentInfo construction and accessors.
static void test_segment_info_basic() {
  auto dir = std::make_shared<NullDirectory>();
  SegmentInfo::Version ver{9, 7, 0};
  SegmentInfo::Version minVer{9, 7, 0};
  std::array<uint8_t, 16> id = makeId(0xAB);

  SegmentInfo si(dir, ver, minVer, "_0", 100, false, nullptr,
                 {{"source", "flush"}}, id, {{"k", "v"}});

  assert(si.getName() == "_0");
  assert(si.maxDoc() == 100);
  assert(!si.getUseCompoundFile());
  assert(si.getId() == id);
  assert(si.getDiagnostics().at("source") == "flush");
  assert(si.getAttribute("k") == "v");
  assert(si.getVersion().major == 9);
  assert(si.getMinVersion().has_value());
  assert(si.getMinVersion().value().minor == 7);

  // Test putAttribute
  std::string old = si.putAttribute("k", "v2");
  assert(old == "v");
  assert(si.getAttribute("k") == "v2");

  // Test file management
  si.setFiles({"_0.si", "_0.cfs"});
  const auto& files = si.files();
  assert(files.count("_0.si") == 1);
  assert(files.count("_0.cfs") == 1);

  std::printf("  test_segment_info_basic: PASS\n");
}

// Test 2: SegmentCommitInfo construction and accessors.
static void test_segment_commit_info_basic() {
  auto dir = std::make_shared<NullDirectory>();
  SegmentInfo::Version ver{9, 7, 0};
  std::array<uint8_t, 16> siId = makeId(0x01);

  auto si = std::make_shared<SegmentInfo>(
      dir, ver, ver, "_1", 50, true, nullptr,
      std::map<std::string, std::string>{}, siId,
      std::map<std::string, std::string>{});
  si->setFiles({"_1.si", "_1.cfs"});

  std::array<uint8_t, 16> sciId = makeId(0x02);
  SegmentCommitInfo sci(si, 0, 0, -1L, -1L, -1L, sciId);

  assert(!sci.hasDeletions());
  assert(!sci.hasFieldUpdates());
  assert(sci.getDelCount() == 0);
  assert(sci.getSoftDelCount() == 0);
  assert(sci.getId().has_value());
  assert(sci.getId().value() == sciId);
  assert(sci.info == si);

  // files() aggregation: should contain si's files
  auto files = sci.files();
  assert(files.count("_1.si") == 1);
  assert(files.count("_1.cfs") == 1);

  std::printf("  test_segment_commit_info_basic: PASS\n");
}

// Test 3: SegmentInfos round-trip via write + readCommit.
static void test_segment_infos_roundtrip() {
  auto dir = std::make_shared<NullDirectory>();
  SegmentInfo::Version ver{9, 7, 0};
  std::array<uint8_t, 16> siId0 = makeId(0x10);
  std::array<uint8_t, 16> siId1 = makeId(0x20);
  std::array<uint8_t, 16> sciId0 = makeId(0x11);
  std::array<uint8_t, 16> sciId1 = makeId(0x21);

  // Build a SegmentInfos with two segments (no deletions, no updates).
  SegmentInfos sis(9);
  std::array<uint8_t, 16> sisId = makeId(0xFF);
  sis.id = sisId;
  sis.luceneVersion = "9.7.0";
  sis.version = 42;
  sis.counter = 3;
  sis.userData = {{"mykey", "myval"}};

  // Segment 0
  {
    auto si = std::make_shared<SegmentInfo>(
        dir, ver, ver, "_0", 100, false, nullptr,
        std::map<std::string, std::string>{{"source", "flush"}},
        siId0,
        std::map<std::string, std::string>{{"attr", "a"}});
    si->setFiles({"_0.si", "_0.cfs"});

    auto sci = std::make_shared<SegmentCommitInfo>(si, 0, 0, -1L, -1L, -1L, sciId0);
    sis.add(sci);
  }

  // Segment 1
  {
    auto si = std::make_shared<SegmentInfo>(
        dir, ver, ver, "_1", 200, true, nullptr,
        std::map<std::string, std::string>{},
        siId1,
        std::map<std::string, std::string>{});
    si->setFiles({"_1.si", "_1.cfs"});

    auto sci = std::make_shared<SegmentCommitInfo>(si, 0, 0, -1L, -1L, -1L, sciId1);
    sis.add(sci);
  }

  // Write to in-memory buffer.
  // We need to set generation_ to a known value for the header suffix.
  // The write() method uses generation_ internally. We can access it by setting
  // it via a direct-construction approach. Since generation_ is private, we'll
  // use the write(IndexOutput&) overload and manually set the generation first.
  // We'll hack: call write(dir) which sets generation=1, then serialize using
  // the internal generation.
  //
  // Actually, write(IndexOutput&) uses generation_ which defaults to -1. We'll
  // just set generation via a helper: since there's no setter, let's trace through
  // what happens: generation_=-1, genStr computed as "0" when generation_<=0.
  // This matches segments_1 with generation=0 for the suffix -> 0-generation means
  // "segments" (no suffix). For a real generation, we need to advance it.
  //
  // Simpler: write the buffer directly with a known generation by temporarily
  // setting generation_ = 1. Since it's private, we'll expose it via the write
  // path. Let's instead just use the write(IndexOutput&) method and pass generation=1
  // in the suffix by setting sis.generation_ first.
  //
  // Since generation_ is private, I'll add a helper method or just test with
  // generation_ = -1 which will produce suffix "0" and we parse generation 0.

  VectorOutput vout("segments_test");
  sis.write(vout);
  vout.close();

  // Wrap in BufferedChecksumIndexInput for readCommit.
  auto raw = std::make_shared<VectorInput>(vout.sink, "segments_test");
  auto checkIn = std::make_shared<BufferedChecksumIndexInput>(raw);

  // readCommit with generation=0 (matches suffix "0" written above).
  auto readSis = SegmentInfos::readCommit(nullptr, checkIn, 0, nullptr);

  // Verify metadata
  assert(readSis->id == sisId);
  assert(readSis->version == 42);
  assert(readSis->counter == 3);
  assert(readSis->luceneVersion == "9.7.0");
  assert(readSis->indexCreatedVersionMajor == 9);
  assert(readSis->userData.at("mykey") == "myval");
  assert(readSis->size() == 2);

  // Verify segment 0
  {
    auto& sci = *readSis->info(0);
    assert(sci.info->getName() == "_0");
    assert(sci.info->getId() == siId0);
    assert(!sci.hasDeletions());
    assert(!sci.hasFieldUpdates());
    assert(sci.getDelCount() == 0);
    assert(sci.getSoftDelCount() == 0);
    assert(sci.getId().has_value());
    assert(sci.getId().value() == sciId0);
  }

  // Verify segment 1
  {
    auto& sci = *readSis->info(1);
    assert(sci.info->getName() == "_1");
    assert(sci.info->getId() == siId1);
    assert(sci.getDelCount() == 0);
    assert(sci.getId().has_value());
    assert(sci.getId().value() == sciId1);
  }

  std::printf("  test_segment_infos_roundtrip: PASS\n");
}

// Test 4: SegmentInfos with deletions and fieldInfos files.
static void test_segment_infos_with_updates() {
  auto dir = std::make_shared<NullDirectory>();
  SegmentInfo::Version ver{9, 7, 0};
  std::array<uint8_t, 16> siId = makeId(0x30);
  std::array<uint8_t, 16> sciId = makeId(0x31);

  SegmentInfos sis(9);
  sis.id = makeId(0xEE);
  sis.luceneVersion = "9.7.0";
  sis.version = 5;
  sis.counter = 2;

  auto si = std::make_shared<SegmentInfo>(
      dir, ver, ver, "_0", 80, false, nullptr,
      std::map<std::string, std::string>{},
      siId,
      std::map<std::string, std::string>{});
  si->setFiles({"_0.si"});

  // Simulate a segment with deletions (delGen=1, delCount=3).
  auto sci = std::make_shared<SegmentCommitInfo>(si, 3, 1, 1L, -1L, -1L, sciId);
  // fieldInfos files
  sci->setFieldInfosFiles({"_0.fnm"});
  sis.add(sci);

  VectorOutput vout("seg_with_updates");
  sis.write(vout);
  vout.close();

  auto raw = std::make_shared<VectorInput>(vout.sink, "seg_with_updates");
  auto checkIn = std::make_shared<BufferedChecksumIndexInput>(raw);
  auto readSis = SegmentInfos::readCommit(nullptr, checkIn, 0, nullptr);

  assert(readSis->size() == 1);
  auto& rSci = *readSis->info(0);
  assert(rSci.hasDeletions());
  assert(rSci.getDelCount() == 3);
  assert(rSci.getSoftDelCount() == 1);
  assert(rSci.getDelGen() == 1L);

  // Verify fieldInfosFiles round-trip.
  {
    const auto& fiFiles = rSci.getFieldInfosFiles();
    assert(fiFiles.size() == 1);
    assert(fiFiles.count("_0.fnm") == 1);
  }

  std::printf("  test_segment_infos_with_updates: PASS\n");
}

// Test 5: generation helpers.
static void test_generation_helpers() {
  assert(SegmentInfos::generationFromSegmentsFileName("segments") == 0);
  assert(SegmentInfos::generationFromSegmentsFileName("segments_1") == 1);
  assert(SegmentInfos::generationFromSegmentsFileName("segments_a") == 10);
  assert(SegmentInfos::generationFromSegmentsFileName("segments_z") == 35);
  assert(SegmentInfos::generationFromSegmentsFileName("segments_10") == 36);

  std::vector<std::string> files = {"segments_1", "segments_3", "_0.si", "segments_2"};
  assert(SegmentInfos::getLastCommitGeneration(files) == 3);
  assert(SegmentInfos::getLastCommitSegmentsFileName(files) == "segments_3");

  std::printf("  test_generation_helpers: PASS\n");
}

// Test 6: SegmentInfos with no segments (empty index).
static void test_empty_segment_infos() {
  SegmentInfos sis(9);
  sis.id = makeId(0x77);
  sis.luceneVersion = "9.7.0";
  sis.version = 1;
  sis.counter = 0;

  VectorOutput vout("empty_sis");
  sis.write(vout);
  vout.close();

  auto raw = std::make_shared<VectorInput>(vout.sink, "empty_sis");
  auto checkIn = std::make_shared<BufferedChecksumIndexInput>(raw);
  auto readSis = SegmentInfos::readCommit(nullptr, checkIn, 0, nullptr);

  assert(readSis->size() == 0);
  assert(readSis->version == 1);
  assert(readSis->counter == 0);
  assert(readSis->minSegmentLuceneVersion.empty());

  std::printf("  test_empty_segment_infos: PASS\n");
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  std::printf("test_segment_infos_read_main:\n");
  test_segment_info_basic();
  test_segment_commit_info_basic();
  test_segment_infos_roundtrip();
  test_segment_infos_with_updates();
  test_generation_helpers();
  test_empty_segment_infos();
  std::printf("test_segment_infos_read_main: all 6 tests passed\n");
  return 0;
}
