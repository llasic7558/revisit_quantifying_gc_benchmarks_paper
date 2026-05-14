// Phase 2 Task 6 test: Lucene90FieldInfosFormat round-trip.
//
// Strategy: build FieldInfo objects, call write() to emit a .fnm file into a
// temp NIOFSDirectory, then call read() to parse it back, and verify every
// field survives the round-trip.

#include "codecs/lucene90/Lucene90FieldInfosFormat.hpp"
#include "codecs/lucene90/Lucene90SegmentInfoFormat.hpp"
#include "index/DocValuesType.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInfos.hpp"
#include "index/IndexOptions.hpp"
#include "index/SegmentInfo.hpp"
#include "store/IOContext.hpp"
#include "store/NIOFSDirectory.hpp"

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
#include <utility>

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

// Build a minimal SegmentInfo (no real .si file needed for field infos tests;
// we only need getName() and getId() for the .fnm header).
static std::shared_ptr<SegmentInfo> makeSegInfo(
    std::shared_ptr<NIOFSDirectory> dir,
    const std::string& name,
    const std::array<uint8_t, 16>& id) {
  SegmentInfo::Version ver{9, 7, 0};
  auto si = std::make_shared<SegmentInfo>(
      dir,
      ver,
      std::optional<SegmentInfo::Version>(ver),
      name,
      /*maxDoc=*/10,
      /*isCompoundFile=*/false,
      /*codec=*/nullptr,
      std::map<std::string, std::string>{},
      id,
      std::map<std::string, std::string>{});
  si->setFiles(std::set<std::string>{});
  return si;
}

// ---------------------------------------------------------------------------
// Test 1: 2-field round-trip exercising TextField and numeric DV field.
// ---------------------------------------------------------------------------
static void test_roundtrip_two_fields() {
  auto path = make_scratch_dir("test_lucene90_fi_fmt_t1");
  auto dir  = std::make_shared<NIOFSDirectory>(path.string());
  auto id   = makeId(0xAB);
  auto si   = makeSegInfo(dir, "_0", id);

  // Field 0: indexed text field (DOCS_AND_FREQS_AND_POSITIONS, no DV).
  FieldInfo f0(
      "body",
      /*number=*/0,
      /*storeTermVector=*/true,
      /*omitNorms=*/false,
      /*storePayloads=*/false,
      IndexOptions::DOCS_AND_FREQS_AND_POSITIONS,
      DocValuesType::NONE,
      /*dvGen=*/-1,
      /*attributes=*/{},
      /*pointDimensionCount=*/0,
      /*pointIndexDimensionCount=*/0,
      /*pointNumBytes=*/0,
      /*vectorDimension=*/0,
      /*softDeletesField=*/false);

  // Field 1: numeric DV only (not indexed).
  FieldInfo f1(
      "id",
      /*number=*/1,
      /*storeTermVector=*/false,
      /*omitNorms=*/false,
      /*storePayloads=*/false,
      IndexOptions::NONE,
      DocValuesType::NUMERIC,
      /*dvGen=*/-1,
      /*attributes=*/{{"mykey", "myval"}},
      /*pointDimensionCount=*/0,
      /*pointIndexDimensionCount=*/0,
      /*pointNumBytes=*/0,
      /*vectorDimension=*/0,
      /*softDeletesField=*/false);

  std::vector<FieldInfo> fields;
  fields.push_back(f0);
  fields.push_back(f1);
  auto infos = std::make_shared<FieldInfos>(std::move(fields));

  Lucene90FieldInfosFormat fmt;
  fmt.write(*dir, *si, /*segmentSuffix=*/"", *infos, IOContext::DEFAULT_CTX());

  // Verify .fnm file was created.
  auto files = dir->listAll();
  bool found = false;
  for (const auto& f : files) {
    if (f == "_0.fnm") { found = true; break; }
  }
  assert(found && "_0.fnm should have been created");

  // Read back.
  auto readInfos = fmt.read(*dir, *si, /*segmentSuffix=*/"", IOContext::DEFAULT_CTX());

  assert(readInfos != nullptr);
  assert(readInfos->size() == 2);

  const FieldInfo* r0 = readInfos->fieldInfo("body");
  assert(r0 != nullptr);
  assert(r0->getFieldNumber() == 0);
  assert(r0->getIndexOptions() == IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);
  assert(r0->getDocValuesType() == DocValuesType::NONE);
  assert(r0->getDocValuesGen() == -1);
  assert(r0->hasVectors() == true);
  assert(r0->omitsNorms() == false);
  assert(r0->hasNorms() == true);   // indexed + not omitNorms
  assert(r0->hasPayloads() == false);
  assert(!r0->isSoftDeletesField());

  const FieldInfo* r1 = readInfos->fieldInfo("id");
  assert(r1 != nullptr);
  assert(r1->getFieldNumber() == 1);
  assert(r1->getIndexOptions() == IndexOptions::NONE);
  assert(r1->getDocValuesType() == DocValuesType::NUMERIC);
  assert(r1->getDocValuesGen() == -1);
  assert(r1->attributes().at("mykey") == "myval");
  assert(!r1->isSoftDeletesField());

  // Aggregate flags.
  assert(readInfos->hasNorms()     == true);   // body has norms
  assert(readInfos->hasDocValues() == true);   // id has DV
  assert(readInfos->hasFreq()      == true);   // body indexed DOCS_AND_FREQS_AND_POSITIONS
  assert(readInfos->hasProx()      == true);   // positions
  assert(readInfos->hasVectors()   == true);   // body term vectors

  dir->close();
  fs::remove_all(path);

  std::printf("  test_roundtrip_two_fields: PASS\n");
}

// ---------------------------------------------------------------------------
// Test 2: soft-deletes field + payload field + point field.
// ---------------------------------------------------------------------------
static void test_roundtrip_special_fields() {
  auto path = make_scratch_dir("test_lucene90_fi_fmt_t2");
  auto dir  = std::make_shared<NIOFSDirectory>(path.string());
  auto id   = makeId(0xCD);
  auto si   = makeSegInfo(dir, "_1", id);

  // Field 0: soft-deletes marker (not indexed, SORTED_SET DV).
  FieldInfo f0(
      "__soft_delete",
      /*number=*/0,
      /*storeTermVector=*/false,
      /*omitNorms=*/false,
      /*storePayloads=*/false,
      IndexOptions::NONE,
      DocValuesType::SORTED_SET,
      /*dvGen=*/3,
      /*attributes=*/{},
      0, 0, 0, 0,
      /*softDeletesField=*/true);

  // Field 1: indexed with payloads (DOCS_AND_FREQS_AND_POSITIONS, no DV).
  FieldInfo f1(
      "payload_field",
      /*number=*/1,
      /*storeTermVector=*/false,
      /*omitNorms=*/false,
      /*storePayloads=*/true,
      IndexOptions::DOCS_AND_FREQS_AND_POSITIONS,
      DocValuesType::NONE,
      /*dvGen=*/-1,
      /*attributes=*/{},
      0, 0, 0, 0,
      /*softDeletesField=*/false);

  // Field 2: point values (1D, 8 bytes per value — e.g., LongPoint).
  FieldInfo f2(
      "long_point",
      /*number=*/2,
      /*storeTermVector=*/false,
      /*omitNorms=*/false,
      /*storePayloads=*/false,
      IndexOptions::NONE,
      DocValuesType::NONE,
      /*dvGen=*/-1,
      /*attributes=*/{},
      /*pointDimensionCount=*/1,
      /*pointIndexDimensionCount=*/1,
      /*pointNumBytes=*/8,
      /*vectorDimension=*/0,
      /*softDeletesField=*/false);

  std::vector<FieldInfo> fields;
  fields.push_back(f0);
  fields.push_back(f1);
  fields.push_back(f2);
  auto infos = std::make_shared<FieldInfos>(std::move(fields));

  Lucene90FieldInfosFormat fmt;
  fmt.write(*dir, *si, /*segmentSuffix=*/"", *infos, IOContext::DEFAULT_CTX());

  auto readInfos = fmt.read(*dir, *si, /*segmentSuffix=*/"", IOContext::DEFAULT_CTX());

  assert(readInfos != nullptr);
  assert(readInfos->size() == 3);

  // soft-deletes field.
  const FieldInfo* r0 = readInfos->fieldInfo("__soft_delete");
  assert(r0 != nullptr);
  assert(r0->isSoftDeletesField() == true);
  assert(r0->getDocValuesType() == DocValuesType::SORTED_SET);
  assert(r0->getDocValuesGen() == 3);

  // payload field.
  const FieldInfo* r1 = readInfos->fieldInfo("payload_field");
  assert(r1 != nullptr);
  assert(r1->hasPayloads() == true);
  assert(r1->getIndexOptions() == IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);

  // point field.
  const FieldInfo* r2 = readInfos->fieldInfo("long_point");
  assert(r2 != nullptr);
  assert(r2->getPointDimensionCount() == 1);
  assert(r2->getPointIndexDimensionCount() == 1);
  assert(r2->getPointNumBytes() == 8);
  assert(readInfos->hasPointValues() == true);

  // hasPayloads aggregate.
  assert(readInfos->hasPayloads() == true);

  dir->close();
  fs::remove_all(path);

  std::printf("  test_roundtrip_special_fields: PASS\n");
}

// ---------------------------------------------------------------------------
// Test 3: wrong segmentID rejected.
// ---------------------------------------------------------------------------
static void test_wrong_segment_id() {
  auto path = make_scratch_dir("test_lucene90_fi_fmt_t3");
  auto dir  = std::make_shared<NIOFSDirectory>(path.string());
  auto id   = makeId(0x55);
  auto si   = makeSegInfo(dir, "_2", id);

  // Write a single minimal field.
  FieldInfo f0(
      "text",
      0, false, false, false,
      IndexOptions::DOCS,
      DocValuesType::NONE, -1, {}, 0, 0, 0, 0, false);
  std::vector<FieldInfo> fields;
  fields.push_back(std::move(f0));
  auto infos = std::make_shared<FieldInfos>(std::move(fields));

  Lucene90FieldInfosFormat fmt;
  fmt.write(*dir, *si, "", *infos, IOContext::DEFAULT_CTX());

  // Build a second SegmentInfo with a different ID but same name.
  auto wrongId = makeId(0xFF);
  auto siWrong = makeSegInfo(dir, "_2", wrongId);

  bool threw = false;
  try {
    fmt.read(*dir, *siWrong, "", IOContext::DEFAULT_CTX());
  } catch (const std::exception&) {
    threw = true;
  }
  assert(threw && "should throw on wrong segmentID");

  dir->close();
  fs::remove_all(path);

  std::printf("  test_wrong_segment_id: PASS\n");
}

// ---------------------------------------------------------------------------
// Test 4: all DocValuesType variants survive round-trip.
// ---------------------------------------------------------------------------
static void test_all_docvalues_types() {
  auto path = make_scratch_dir("test_lucene90_fi_fmt_t4");
  auto dir  = std::make_shared<NIOFSDirectory>(path.string());
  auto id   = makeId(0x11);
  auto si   = makeSegInfo(dir, "_3", id);

  // One field per DocValuesType (except NONE, which we already test above).
  struct DVCase { std::string name; int num; DocValuesType dvt; };
  std::vector<DVCase> cases = {
    {"f_numeric",        0, DocValuesType::NUMERIC},
    {"f_binary",         1, DocValuesType::BINARY},
    {"f_sorted",         2, DocValuesType::SORTED},
    {"f_sorted_numeric", 3, DocValuesType::SORTED_NUMERIC},
    {"f_sorted_set",     4, DocValuesType::SORTED_SET},
  };

  std::vector<FieldInfo> fields;
  for (const auto& c : cases) {
    fields.emplace_back(
        c.name, c.num, false, false, false,
        IndexOptions::NONE,
        c.dvt, -1, std::map<std::string,std::string>{}, 0, 0, 0, 0, false);
  }
  auto infos = std::make_shared<FieldInfos>(std::move(fields));

  Lucene90FieldInfosFormat fmt;
  fmt.write(*dir, *si, "", *infos, IOContext::DEFAULT_CTX());

  auto readInfos = fmt.read(*dir, *si, "", IOContext::DEFAULT_CTX());
  assert(readInfos != nullptr);
  assert(readInfos->size() == static_cast<int>(cases.size()));

  for (const auto& c : cases) {
    const FieldInfo* fi = readInfos->fieldInfo(c.name);
    assert(fi != nullptr);
    assert(fi->getDocValuesType() == c.dvt);
  }

  assert(readInfos->hasDocValues() == true);

  dir->close();
  fs::remove_all(path);

  std::printf("  test_all_docvalues_types: PASS\n");
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  std::printf("test_lucene90_field_infos_format_main:\n");
  test_roundtrip_two_fields();
  test_roundtrip_special_fields();
  test_wrong_segment_id();
  test_all_docvalues_types();
  std::printf("test_lucene90_field_infos_format_main: all 4 tests passed\n");
  return 0;
}
