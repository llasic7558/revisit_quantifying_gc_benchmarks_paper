// Phase 4 Task 11 — test_stored_fields_writer_main.cpp
//
// Round-trip test: write stored fields with Lucene90CompressingStoredFieldsWriter,
// read them back with Lucene90CompressingStoredFieldsReader, assert values match.
//
// Tests:
//   1. Write 5 docs, each with 2 string fields ("path" and "contents").
//   2. Flush triggers with chunkSize=512, maxDocsPerChunk=4, so doc 4 forces a
//      dirty chunk via finish().
//   3. Read back each of the 5 docs and verify field values exactly.
//   4. Also write a doc with an int, a long, a float, and a double field,
//      verify numeric round-trip.

#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.hpp"
#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsReader.hpp"
#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsFormat.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInfos.hpp"
#include "index/SegmentInfo.hpp"
#include "index/StoredFieldVisitor.hpp"
#include "index/DocValuesType.hpp"
#include "index/IndexOptions.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IOContext.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace lucene;
using namespace lucene::codecs;
using namespace lucene::codecs::lucene90::compressing;
using namespace lucene::index;
using namespace lucene::store;

// =============================================================================
// Pass / Fail helpers
// =============================================================================

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const char* name) {
  if (cond) { std::printf("  PASS  %s\n", name); ++g_pass; }
  else       { std::printf("  FAIL  %s\n", name); ++g_fail; }
}

// =============================================================================
// Capturing StoredFieldVisitor
// =============================================================================

struct CapturedField {
  std::string fieldName;
  enum class Kind { String, Int, Long, Float, Double, Binary } kind;
  std::string strVal;
  int         intVal   = 0;
  int64_t     longVal  = 0;
  float       floatVal = 0.0f;
  double      doubleVal = 0.0;
};

class CapturingVisitor : public StoredFieldVisitor {
 public:
  std::vector<CapturedField> fields;

  Status needsField(const FieldInfo& fi) override {
    return Status::YES;
  }

  void stringField(const FieldInfo& fi, const std::string& v) override {
    CapturedField f;
    f.fieldName = fi.getName();
    f.kind = CapturedField::Kind::String;
    f.strVal = v;
    fields.push_back(f);
  }
  void intField(const FieldInfo& fi, int v) override {
    CapturedField f;
    f.fieldName = fi.getName();
    f.kind = CapturedField::Kind::Int;
    f.intVal = v;
    fields.push_back(f);
  }
  void longField(const FieldInfo& fi, int64_t v) override {
    CapturedField f;
    f.fieldName = fi.getName();
    f.kind = CapturedField::Kind::Long;
    f.longVal = v;
    fields.push_back(f);
  }
  void floatField(const FieldInfo& fi, float v) override {
    CapturedField f;
    f.fieldName = fi.getName();
    f.kind = CapturedField::Kind::Float;
    f.floatVal = v;
    fields.push_back(f);
  }
  void doubleField(const FieldInfo& fi, double v) override {
    CapturedField f;
    f.fieldName = fi.getName();
    f.kind = CapturedField::Kind::Double;
    f.doubleVal = v;
    fields.push_back(f);
  }
};

// =============================================================================
// Helpers: make a minimal FieldInfo / SegmentInfo
// =============================================================================

static FieldInfo makeFieldInfo(const std::string& name, int number) {
  return FieldInfo(
      name, number,
      /*storeTermVector=*/false,
      /*omitNorms=*/false,
      /*storePayloads=*/false,
      IndexOptions::NONE,
      DocValuesType::NONE,
      /*dvGen=*/-1,
      /*attributes=*/{},
      /*pointDimensionCount=*/0,
      /*pointIndexDimensionCount=*/0,
      /*pointNumBytes=*/0,
      /*vectorDimension=*/0);
}

static std::array<uint8_t, 16> makeId(uint8_t seed) {
  std::array<uint8_t, 16> id{};
  for (int i = 0; i < 16; ++i) id[static_cast<size_t>(i)] = static_cast<uint8_t>(seed + i);
  return id;
}

static std::shared_ptr<SegmentInfo> makeSegInfo(
    const std::string& name, int maxDoc,
    lucene::store::Directory& dir) {
  std::array<uint8_t, 16> id = makeId(0);
  SegmentInfo::Version v{9, 7, 0};
  // Use a no-op deleter so the shared_ptr doesn't try to delete the stack/local dir
  return std::make_shared<SegmentInfo>(
      std::shared_ptr<lucene::store::Directory>(&dir, [](lucene::store::Directory*){}),
      v, v, name, maxDoc, /*isCompoundFile=*/false, /*codec=*/nullptr,
      std::map<std::string,std::string>{},
      id,
      std::map<std::string,std::string>{});
}

// =============================================================================
// Test 1: String fields round-trip
// =============================================================================

static void test_string_fields(lucene::store::NIOFSDirectory& dir) {
  std::printf("--- test_string_fields ---\n");

  const std::string segName = "_strtest";
  const std::string suffix  = "";
  const std::string formatName = "Lucene90StoredFields";
  const IOContext   ctx;

  // Build FieldInfos: field 0="path", field 1="contents"
  std::vector<FieldInfo> fiVec;
  fiVec.push_back(makeFieldInfo("path", 0));
  fiVec.push_back(makeFieldInfo("contents", 1));
  FieldInfos fis(fiVec);

  const FieldInfo& fiPath     = *fis.fieldInfo("path");
  const FieldInfo& fiContents = *fis.fieldInfo("contents");

  auto si = makeSegInfo(segName, 5, dir);

  // -----------------------------------------------------------------------
  // Write
  // -----------------------------------------------------------------------
  {
    Lucene90CompressingStoredFieldsWriter writer(
        dir, *si, suffix, ctx, formatName,
        CompressionMode::BEST_SPEED,
        /*chunkSize=*/512, /*maxDocsPerChunk=*/4, /*blockShift=*/10);

    const std::vector<std::string> paths = {
        "/doc0/path", "/doc1/path", "/doc2/path", "/doc3/path", "/doc4/path"
    };
    const std::vector<std::string> contents = {
        "hello world", "foo bar baz", "lucene stored fields",
        "chunk boundary test", "fifth document here"
    };

    for (int i = 0; i < 5; ++i) {
      writer.startDocument();
      writer.writeField(fiPath, paths[i]);
      writer.writeField(fiContents, contents[i]);
      writer.finishDocument();
    }

    writer.finish(fis, 5);
    writer.close();
  }

  // -----------------------------------------------------------------------
  // Read back
  // -----------------------------------------------------------------------
  {
    Lucene90CompressingStoredFieldsReader reader(
        dir, *si, suffix, fis, ctx, formatName, CompressionMode::BEST_SPEED);

    const std::vector<std::string> paths = {
        "/doc0/path", "/doc1/path", "/doc2/path", "/doc3/path", "/doc4/path"
    };
    const std::vector<std::string> contents = {
        "hello world", "foo bar baz", "lucene stored fields",
        "chunk boundary test", "fifth document here"
    };

    for (int docID = 0; docID < 5; ++docID) {
      CapturingVisitor vis;
      reader.visitDocument(docID, vis);

      char label[64];
      std::snprintf(label, sizeof(label), "doc%d has 2 fields", docID);
      check(vis.fields.size() == 2, label);

      if (vis.fields.size() == 2) {
        std::snprintf(label, sizeof(label), "doc%d field[0] name=path", docID);
        check(vis.fields[0].fieldName == "path", label);
        std::snprintf(label, sizeof(label), "doc%d field[0] kind=String", docID);
        check(vis.fields[0].kind == CapturedField::Kind::String, label);
        std::snprintf(label, sizeof(label), "doc%d field[0] value correct", docID);
        check(vis.fields[0].strVal == paths[docID], label);

        std::snprintf(label, sizeof(label), "doc%d field[1] name=contents", docID);
        check(vis.fields[1].fieldName == "contents", label);
        std::snprintf(label, sizeof(label), "doc%d field[1] value correct", docID);
        check(vis.fields[1].strVal == contents[docID], label);
      }
    }

    reader.close();
  }
}

// =============================================================================
// Test 2: Numeric fields round-trip
// =============================================================================

static void test_numeric_fields(lucene::store::NIOFSDirectory& dir) {
  std::printf("--- test_numeric_fields ---\n");

  const std::string segName = "_numtest";
  const std::string suffix  = "";
  const std::string formatName = "Lucene90StoredFields";
  const IOContext   ctx;

  // Fields: 0=myInt, 1=myLong, 2=myFloat, 3=myDouble
  std::vector<FieldInfo> fiVec;
  fiVec.push_back(makeFieldInfo("myInt",    0));
  fiVec.push_back(makeFieldInfo("myLong",   1));
  fiVec.push_back(makeFieldInfo("myFloat",  2));
  fiVec.push_back(makeFieldInfo("myDouble", 3));
  FieldInfos fis(fiVec);

  const FieldInfo& fiInt    = *fis.fieldInfo("myInt");
  const FieldInfo& fiLong   = *fis.fieldInfo("myLong");
  const FieldInfo& fiFloat  = *fis.fieldInfo("myFloat");
  const FieldInfo& fiDouble = *fis.fieldInfo("myDouble");

  auto si = makeSegInfo(segName, 1, dir);

  const int     expectedInt    = -42;
  const int64_t expectedLong   = 1234567890123LL;
  const float   expectedFloat  = 3.14f;
  const double  expectedDouble = 2.718281828;

  // -----------------------------------------------------------------------
  // Write
  // -----------------------------------------------------------------------
  {
    Lucene90CompressingStoredFieldsWriter writer(
        dir, *si, suffix, ctx, formatName,
        CompressionMode::BEST_SPEED,
        /*chunkSize=*/512, /*maxDocsPerChunk=*/4, /*blockShift=*/10);

    writer.startDocument();
    writer.writeField(fiInt,    expectedInt);
    writer.writeField(fiLong,   expectedLong);
    writer.writeField(fiFloat,  expectedFloat);
    writer.writeField(fiDouble, expectedDouble);
    writer.finishDocument();

    writer.finish(fis, 1);
    writer.close();
  }

  // -----------------------------------------------------------------------
  // Read back
  // -----------------------------------------------------------------------
  {
    Lucene90CompressingStoredFieldsReader reader(
        dir, *si, suffix, fis, ctx, formatName, CompressionMode::BEST_SPEED);

    CapturingVisitor vis;
    reader.visitDocument(0, vis);

    check(vis.fields.size() == 4, "numeric doc has 4 fields");
    if (vis.fields.size() == 4) {
      check(vis.fields[0].kind    == CapturedField::Kind::Int,    "field[0] is int");
      check(vis.fields[0].intVal  == expectedInt,                 "field[0] int value");
      check(vis.fields[1].kind    == CapturedField::Kind::Long,   "field[1] is long");
      check(vis.fields[1].longVal == expectedLong,                "field[1] long value");
      check(vis.fields[2].kind    == CapturedField::Kind::Float,  "field[2] is float");
      check(std::fabs(vis.fields[2].floatVal - expectedFloat) < 1e-5f, "field[2] float value");
      check(vis.fields[3].kind    == CapturedField::Kind::Double, "field[3] is double");
      check(std::fabs(vis.fields[3].doubleVal - expectedDouble) < 1e-9, "field[3] double value");
    }

    reader.close();
  }
}

// =============================================================================
// main
// =============================================================================

int main() {
  try {
    fs::path tmpDir = fs::temp_directory_path() / "test_stored_fields_writer";
    fs::remove_all(tmpDir);
    fs::create_directories(tmpDir);

    NIOFSDirectory dir(tmpDir.string());

    test_string_fields(dir);
    test_numeric_fields(dir);

    dir.close();
    fs::remove_all(tmpDir);

    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;

  } catch (const std::exception& e) {
    std::fprintf(stderr, "EXCEPTION: %s\n", e.what());
    return 1;
  }
}
