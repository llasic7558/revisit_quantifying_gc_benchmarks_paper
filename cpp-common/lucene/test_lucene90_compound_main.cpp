// Phase 2 Task 7 test: Lucene90CompoundFormat + Lucene90CompoundReader
//
// Strategy:
//  1. Create a segment directory with 2-3 small sub-files containing
//     known payload bytes.
//  2. Build .cfs + .cfe using Lucene90CompoundFormat::write().
//  3. Open with getCompoundReader() and verify:
//       - listAll() returns expected names
//       - fileLength(name) matches
//       - openInput(name) reads back the original bytes

#include "codecs/lucene90/Lucene90CompoundFormat.hpp"
#include "codecs/lucene90/Lucene90CompoundReader.hpp"
#include "index/IndexFileNames.hpp"
#include "index/SegmentInfo.hpp"
#include "IOException.hpp"
#include "store/IndexInput.hpp"
#include "store/IOContext.hpp"
#include "store/IndexOutput.hpp"
#include "store/NIOFSDirectory.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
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
using namespace lucene::codecs;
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

// Write a small sub-file containing `payload` bytes to `dir`.
static void writeSubFile(std::shared_ptr<NIOFSDirectory> dir,
                         const std::string& name,
                         const std::vector<uint8_t>& payload) {
  auto out = dir->createOutput(name, IOContext::DEFAULT_CTX());
  out->writeBytes(payload.data(), payload.size());
  out->close();
}

// Read back all bytes from an IndexInput (from current pos to end).
static std::vector<uint8_t> readAll(lucene::store::IndexInput& in) {
  int64_t len = in.length() - in.getFilePointer();
  std::vector<uint8_t> buf(static_cast<size_t>(len));
  in.readBytes(buf.data(), buf.size());
  return buf;
}

// ---------------------------------------------------------------------------
// Test 1: basic round-trip with 2 sub-files
// ---------------------------------------------------------------------------

static void test_roundtrip_basic() {
  auto path = make_scratch_dir("test_compound_t1");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  const std::string segName = "_0";
  std::array<uint8_t, 16> segId = makeId(0x42);
  SegmentInfo::Version ver{9, 7, 0};

  auto si = std::make_shared<SegmentInfo>(
      dir, ver, std::optional<SegmentInfo::Version>(ver),
      segName, /*maxDoc=*/10, /*isCompoundFile=*/true,
      /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});

  // Create sub-files.
  const std::string fnm = segName + ".fnm";
  const std::string fdx = segName + ".fdx";
  const std::vector<uint8_t> fnmPayload = {0xAA, 0xBB, 0xCC, 0xDD};
  const std::vector<uint8_t> fdxPayload = {0x11, 0x22, 0x33, 0x44, 0x55};
  writeSubFile(dir, fnm, fnmPayload);
  writeSubFile(dir, fdx, fdxPayload);

  si->setFiles(std::set<std::string>{fnm, fdx});

  // Write compound files.
  Lucene90CompoundFormat fmt;
  fmt.write(*dir, *si, IOContext::DEFAULT_CTX());

  // Open compound reader.
  auto cDir = fmt.getCompoundReader(*dir, *si, IOContext::DEFAULT_CTX());

  // listAll should return both names (with segment prefix).
  auto listed = cDir->listAll();
  assert(listed.size() == 2 && "listAll should return 2 entries");
  // Should contain segName + ".fnm" and segName + ".fdx"
  bool hasFnm = false, hasFdx = false;
  for (const auto& n : listed) {
    if (n == fnm) hasFnm = true;
    if (n == fdx) hasFdx = true;
  }
  assert(hasFnm && "listAll should include .fnm");
  assert(hasFdx && "listAll should include .fdx");

  // fileLength.
  assert(cDir->fileLength(fnm) == static_cast<int64_t>(fnmPayload.size()));
  assert(cDir->fileLength(fdx) == static_cast<int64_t>(fdxPayload.size()));

  // openInput and read bytes.
  auto fnmIn = cDir->openInput(fnm, IOContext::DEFAULT_CTX());
  auto fnmRead = readAll(*fnmIn);
  assert(fnmRead == fnmPayload && ".fnm bytes should match");

  auto fdxIn = cDir->openInput(fdx, IOContext::DEFAULT_CTX());
  auto fdxRead = readAll(*fdxIn);
  assert(fdxRead == fdxPayload && ".fdx bytes should match");

  cDir->close();
  dir->close();
  fs::remove_all(path);

  std::printf("  test_roundtrip_basic: PASS\n");
}

// ---------------------------------------------------------------------------
// Test 2: 3 sub-files (stress alignment)
// ---------------------------------------------------------------------------

static void test_roundtrip_three_files() {
  auto path = make_scratch_dir("test_compound_t2");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  const std::string segName = "_1";
  std::array<uint8_t, 16> segId = makeId(0x99);
  SegmentInfo::Version ver{9, 7, 0};

  auto si = std::make_shared<SegmentInfo>(
      dir, ver, std::optional<SegmentInfo::Version>(ver),
      segName, /*maxDoc=*/5, /*isCompoundFile=*/true,
      /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});

  // Three sub-files with different sizes to exercise alignment.
  const std::string f1 = segName + ".a";
  const std::string f2 = segName + ".b";
  const std::string f3 = segName + ".c";

  // 1 byte, 7 bytes, 13 bytes — all prime or awkward relative to 8-byte align.
  const std::vector<uint8_t> pay1 = {0x01};
  const std::vector<uint8_t> pay2 = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70};
  const std::vector<uint8_t> pay3 = {0xA0, 0xA1, 0xA2, 0xA3,
                                      0xA4, 0xA5, 0xA6, 0xA7,
                                      0xA8, 0xA9, 0xAA, 0xAB, 0xAC};

  writeSubFile(dir, f1, pay1);
  writeSubFile(dir, f2, pay2);
  writeSubFile(dir, f3, pay3);

  si->setFiles(std::set<std::string>{f1, f2, f3});

  Lucene90CompoundFormat fmt;
  fmt.write(*dir, *si, IOContext::DEFAULT_CTX());

  auto cDir = fmt.getCompoundReader(*dir, *si, IOContext::DEFAULT_CTX());

  auto listed = cDir->listAll();
  assert(listed.size() == 3 && "should have 3 entries");

  assert(cDir->fileLength(f1) == static_cast<int64_t>(pay1.size()));
  assert(cDir->fileLength(f2) == static_cast<int64_t>(pay2.size()));
  assert(cDir->fileLength(f3) == static_cast<int64_t>(pay3.size()));

  auto r1 = readAll(*cDir->openInput(f1, IOContext::DEFAULT_CTX()));
  auto r2 = readAll(*cDir->openInput(f2, IOContext::DEFAULT_CTX()));
  auto r3 = readAll(*cDir->openInput(f3, IOContext::DEFAULT_CTX()));
  assert(r1 == pay1 && "f1 bytes match");
  assert(r2 == pay2 && "f2 bytes match");
  assert(r3 == pay3 && "f3 bytes match");

  cDir->close();
  dir->close();
  fs::remove_all(path);

  std::printf("  test_roundtrip_three_files: PASS\n");
}

// ---------------------------------------------------------------------------
// Test 3: openInput on missing file throws
// ---------------------------------------------------------------------------

static void test_missing_file_throws() {
  auto path = make_scratch_dir("test_compound_t3");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  const std::string segName = "_2";
  std::array<uint8_t, 16> segId = makeId(0x11);
  SegmentInfo::Version ver{9, 7, 0};

  auto si = std::make_shared<SegmentInfo>(
      dir, ver, std::optional<SegmentInfo::Version>(ver),
      segName, /*maxDoc=*/1, /*isCompoundFile=*/true,
      /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});

  const std::string f = segName + ".xyz";
  writeSubFile(dir, f, {0xDE, 0xAD});
  si->setFiles(std::set<std::string>{f});

  Lucene90CompoundFormat fmt;
  fmt.write(*dir, *si, IOContext::DEFAULT_CTX());

  auto cDir = fmt.getCompoundReader(*dir, *si, IOContext::DEFAULT_CTX());

  bool threw = false;
  try {
    cDir->openInput(segName + ".missing", IOContext::DEFAULT_CTX());
  } catch (const std::exception&) {
    threw = true;
  }
  assert(threw && "openInput on missing file should throw");

  cDir->close();
  dir->close();
  fs::remove_all(path);

  std::printf("  test_missing_file_throws: PASS\n");
}

// ---------------------------------------------------------------------------
// Test 4: empty compound (0 sub-files)
// ---------------------------------------------------------------------------

static void test_empty_compound() {
  auto path = make_scratch_dir("test_compound_t4");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  const std::string segName = "_3";
  std::array<uint8_t, 16> segId = makeId(0x00);
  SegmentInfo::Version ver{9, 7, 0};

  auto si = std::make_shared<SegmentInfo>(
      dir, ver, std::optional<SegmentInfo::Version>(ver),
      segName, /*maxDoc=*/0, /*isCompoundFile=*/true,
      /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});

  si->setFiles(std::set<std::string>{});  // no sub-files

  Lucene90CompoundFormat fmt;
  fmt.write(*dir, *si, IOContext::DEFAULT_CTX());

  auto cDir = fmt.getCompoundReader(*dir, *si, IOContext::DEFAULT_CTX());
  assert(cDir->listAll().empty() && "empty compound should list nothing");

  cDir->close();
  dir->close();
  fs::remove_all(path);

  std::printf("  test_empty_compound: PASS\n");
}

// ---------------------------------------------------------------------------
// Test 5: unsupported mutations throw + close is idempotent
// ---------------------------------------------------------------------------

static void test_unsupported_and_close() {
  auto path = make_scratch_dir("test_compound_t5");
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  const std::string segName = "_4";
  std::array<uint8_t, 16> segId = makeId(0x55);
  SegmentInfo::Version ver{9, 7, 0};

  auto si = std::make_shared<SegmentInfo>(
      dir, ver, std::optional<SegmentInfo::Version>(ver),
      segName, /*maxDoc=*/1, /*isCompoundFile=*/true,
      /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      segId,
      std::map<std::string, std::string>{});

  const std::string f = segName + ".tim";
  writeSubFile(dir, f, {0xCA, 0xFE});
  si->setFiles(std::set<std::string>{f});

  Lucene90CompoundFormat fmt;
  fmt.write(*dir, *si, IOContext::DEFAULT_CTX());

  auto cDir = fmt.getCompoundReader(*dir, *si, IOContext::DEFAULT_CTX());

  // createOutput should throw UnsupportedOperationException.
  bool threwCreate = false;
  try {
    cDir->createOutput("foo", IOContext::DEFAULT_CTX());
  } catch (const lucene::UnsupportedOperationException&) {
    threwCreate = true;
  }
  assert(threwCreate && "createOutput should throw UnsupportedOperationException");

  // deleteFile should throw UnsupportedOperationException.
  bool threwDelete = false;
  try {
    cDir->deleteFile("foo");
  } catch (const lucene::UnsupportedOperationException&) {
    threwDelete = true;
  }
  assert(threwDelete && "deleteFile should throw UnsupportedOperationException");

  // rename should throw UnsupportedOperationException.
  bool threwRename = false;
  try {
    cDir->rename("foo", "bar");
  } catch (const lucene::UnsupportedOperationException&) {
    threwRename = true;
  }
  assert(threwRename && "rename should throw UnsupportedOperationException");

  // close() twice — second call must be idempotent (no throw).
  cDir->close();
  cDir->close();  // must not throw

  dir->close();
  fs::remove_all(path);

  std::printf("  test_unsupported_and_close: PASS\n");
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  std::printf("test_lucene90_compound_main:\n");
  test_roundtrip_basic();
  test_roundtrip_three_files();
  test_missing_file_throws();
  test_empty_compound();
  test_unsupported_and_close();
  std::printf("test_lucene90_compound_main: all 5 tests passed\n");
  return 0;
}
