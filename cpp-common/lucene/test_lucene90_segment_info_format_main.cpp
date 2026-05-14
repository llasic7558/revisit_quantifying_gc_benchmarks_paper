// Phase 2 Task 5 test: Lucene90SegmentInfoFormat round-trip.
//
// Strategy: create a SegmentInfo with known fields, call write() to emit a
// .si file into a temp NIOFSDirectory, then call read() to parse it back,
// and verify every field survives the round-trip.

#include "codecs/lucene90/Lucene90SegmentInfoFormat.hpp"
#include "index/SegmentInfo.hpp"
#include "index/IndexFileNames.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IOContext.hpp"

#include <array>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <optional>

namespace fs = std::filesystem;

using namespace lucene::index;
using namespace lucene::store;
using namespace lucene::codecs::lucene90;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static std::array<uint8_t, 16> makeId(uint8_t fill) {
  std::array<uint8_t, 16> id{};
  id.fill(fill);
  return id;
}

static fs::path make_scratch_dir(const char* tag) {
  fs::path base = fs::temp_directory_path() / tag;
  fs::remove_all(base);
  fs::create_directories(base);
  return base;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

// Test 1: basic round-trip with minVersion present.
static void test_roundtrip_with_min_version() {
  auto path = make_scratch_dir("test_lucene90_si_fmt_t1");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  std::array<uint8_t, 16> segId = makeId(0xAB);
  SegmentInfo::Version ver{9, 7, 0};
  SegmentInfo::Version minVer{9, 6, 0};
  std::map<std::string, std::string> diag{{"source", "flush"}, {"lucene.version", "9.7.0"}};
  std::map<std::string, std::string> attrs{{"attr.key", "attr.val"}};

  // Build source SegmentInfo.
  auto si = std::make_shared<SegmentInfo>(
      dir,
      ver,
      std::optional<SegmentInfo::Version>(minVer),
      "_0",
      /*maxDoc=*/100,
      /*isCompoundFile=*/false,
      /*codec=*/nullptr,
      diag,
      segId,
      attrs);
  // .si only includes the .si file itself (plus any extras).
  // We set the files before writing (write() will call addFile for _0.si, but
  // setFiles must be called before addFile, so initialize the set first).
  si->setFiles(std::set<std::string>{});  // empty; write() will call si.addFile

  Lucene90SegmentInfoFormat fmt;
  fmt.write(dir, *si, IOContext::DEFAULT_CTX());

  // Verify the .si file was created.
  std::string siFileName = IndexFileNames::segmentFileName("_0", "", "si");
  auto files = dir->listAll();
  bool found = false;
  for (const auto& f : files) {
    if (f == siFileName) { found = true; break; }
  }
  assert(found && "_0.si file should have been created");

  // Read back.
  std::vector<uint8_t> segIdVec(segId.begin(), segId.end());
  auto readSi = fmt.read(dir, "_0", segIdVec, IOContext::DEFAULT_CTX());

  assert(readSi != nullptr);
  assert(readSi->getName() == "_0");
  assert(readSi->maxDoc() == 100);
  assert(!readSi->getUseCompoundFile());

  // Version
  assert(readSi->getVersion().major == 9);
  assert(readSi->getVersion().minor == 7);
  assert(readSi->getVersion().bugfix == 0);

  // MinVersion
  assert(readSi->getMinVersion().has_value());
  assert(readSi->getMinVersion()->major == 9);
  assert(readSi->getMinVersion()->minor == 6);
  assert(readSi->getMinVersion()->bugfix == 0);

  // Segment ID
  assert(readSi->getId() == segId);

  // Diagnostics
  assert(readSi->getDiagnostics().at("source") == "flush");
  assert(readSi->getDiagnostics().at("lucene.version") == "9.7.0");

  // Attributes
  assert(readSi->getAttribute("attr.key") == "attr.val");

  // Codec is null (caller sets it).
  assert(readSi->getCodec() == nullptr);

  dir->close();
  fs::remove_all(path);

  std::printf("  test_roundtrip_with_min_version: PASS\n");
}

// Test 2: round-trip without minVersion (minVersion == null).
static void test_roundtrip_no_min_version() {
  auto path = make_scratch_dir("test_lucene90_si_fmt_t2");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  std::array<uint8_t, 16> segId = makeId(0xCD);
  SegmentInfo::Version ver{9, 7, 0};

  auto si = std::make_shared<SegmentInfo>(
      dir,
      ver,
      std::optional<SegmentInfo::Version>(std::nullopt),  // no minVersion
      "_1",
      /*maxDoc=*/250,
      /*isCompoundFile=*/true,
      /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});
  si->setFiles(std::set<std::string>{});

  Lucene90SegmentInfoFormat fmt;
  fmt.write(dir, *si, IOContext::DEFAULT_CTX());

  std::vector<uint8_t> segIdVec(segId.begin(), segId.end());
  auto readSi = fmt.read(dir, "_1", segIdVec, IOContext::DEFAULT_CTX());

  assert(readSi != nullptr);
  assert(readSi->getName() == "_1");
  assert(readSi->maxDoc() == 250);
  assert(readSi->getUseCompoundFile());

  // minVersion should be absent
  assert(!readSi->getMinVersion().has_value());

  // Empty diagnostics + attributes
  assert(readSi->getDiagnostics().empty());
  assert(readSi->getAttributes().empty());

  dir->close();
  fs::remove_all(path);

  std::printf("  test_roundtrip_no_min_version: PASS\n");
}

// Test 3: files set survives round-trip.
static void test_roundtrip_files_set() {
  auto path = make_scratch_dir("test_lucene90_si_fmt_t3");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  std::array<uint8_t, 16> segId = makeId(0x11);
  SegmentInfo::Version ver{9, 7, 0};

  auto si = std::make_shared<SegmentInfo>(
      dir,
      ver,
      std::optional<SegmentInfo::Version>(ver),
      "_2",
      /*maxDoc=*/42,
      /*isCompoundFile=*/false,
      /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});
  // Set a non-empty files set (write() will also call addFile("_2.si")).
  si->setFiles(std::set<std::string>{"_2.fdx", "_2.fdt"});

  Lucene90SegmentInfoFormat fmt;
  fmt.write(dir, *si, IOContext::DEFAULT_CTX());

  std::vector<uint8_t> segIdVec(segId.begin(), segId.end());
  auto readSi = fmt.read(dir, "_2", segIdVec, IOContext::DEFAULT_CTX());

  assert(readSi != nullptr);
  assert(readSi->maxDoc() == 42);

  // The files set written includes _2.si (added by write) + _2.fdx + _2.fdt
  const auto& readFiles = readSi->files();
  assert(readFiles.count("_2.si") == 1);
  assert(readFiles.count("_2.fdx") == 1);
  assert(readFiles.count("_2.fdt") == 1);

  dir->close();
  fs::remove_all(path);

  std::printf("  test_roundtrip_files_set: PASS\n");
}

// Test 4: wrong segmentID triggers CorruptIndexException.
static void test_wrong_segment_id() {
  auto path = make_scratch_dir("test_lucene90_si_fmt_t4");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  std::array<uint8_t, 16> segId = makeId(0x55);
  SegmentInfo::Version ver{9, 7, 0};

  auto si = std::make_shared<SegmentInfo>(
      dir, ver, std::optional<SegmentInfo::Version>(ver),
      "_3", 10, false, nullptr,
      std::map<std::string, std::string>{}, segId,
      std::map<std::string, std::string>{});
  si->setFiles(std::set<std::string>{});

  Lucene90SegmentInfoFormat fmt;
  fmt.write(dir, *si, IOContext::DEFAULT_CTX());

  // Use a wrong segmentID.
  std::array<uint8_t, 16> wrongId = makeId(0xFF);
  std::vector<uint8_t> wrongIdVec(wrongId.begin(), wrongId.end());

  bool threw = false;
  try {
    fmt.read(dir, "_3", wrongIdVec, IOContext::DEFAULT_CTX());
  } catch (const std::exception&) {
    threw = true;
  }
  assert(threw && "should throw on wrong segmentID");

  dir->close();
  fs::remove_all(path);

  std::printf("  test_wrong_segment_id: PASS\n");
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  std::printf("test_lucene90_segment_info_format_main:\n");
  test_roundtrip_with_min_version();
  test_roundtrip_no_min_version();
  test_roundtrip_files_set();
  test_wrong_segment_id();
  std::printf("test_lucene90_segment_info_format_main: all 4 tests passed\n");
  return 0;
}
