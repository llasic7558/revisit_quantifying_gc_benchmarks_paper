// Unit test for FieldInfo and FieldInfos (Phase 2 Task 3).
// Tests: construction, lookup by name/number, has* accessors, and
// duplicate-name / duplicate-number validation.

#include <cassert>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

#include "index/DocValuesType.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInfos.hpp"
#include "index/IndexOptions.hpp"

using lucene::index::DocValuesType;
using lucene::index::FieldInfo;
using lucene::index::FieldInfos;
using lucene::index::IndexOptions;

static int g_tests_run = 0;
static int g_tests_passed = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    ++g_tests_run;                                                        \
    if (!(cond)) {                                                        \
      std::cerr << "FAIL [line " << __LINE__ << "]: " #cond "\n";        \
    } else {                                                              \
      ++g_tests_passed;                                                   \
    }                                                                     \
  } while (0)

#define CHECK_THROWS(stmt)                                                \
  do {                                                                    \
    ++g_tests_run;                                                        \
    bool threw = false;                                                   \
    try { stmt; } catch (const std::invalid_argument&) { threw = true; } \
    if (!threw) {                                                         \
      std::cerr << "FAIL [line " << __LINE__ << "]: expected exception\n";\
    } else {                                                              \
      ++g_tests_passed;                                                   \
    }                                                                     \
  } while (0)

// Helper: make a FieldInfo with minimal / controllable options.
static FieldInfo make_text_field(const std::string& name, int number,
                                 IndexOptions opts = IndexOptions::DOCS_AND_FREQS_AND_POSITIONS,
                                 bool omitNorms = false,
                                 bool storePayloads = false,
                                 bool storeTermVectors = false) {
  return FieldInfo(
      name, number,
      /*storeTermVector=*/storeTermVectors,
      /*omitNorms=*/omitNorms,
      /*storePayloads=*/storePayloads,
      opts,
      DocValuesType::NONE,
      /*dvGen=*/-1,
      /*attributes=*/std::map<std::string, std::string>{},
      /*pointDimensionCount=*/0,
      /*pointIndexDimensionCount=*/0,
      /*pointNumBytes=*/0,
      /*vectorDimension=*/0);
}

static FieldInfo make_stored_only(const std::string& name, int number) {
  return FieldInfo(
      name, number,
      false, false, false,
      IndexOptions::NONE,
      DocValuesType::NONE,
      -1,
      std::map<std::string, std::string>{},
      0, 0, 0, 0);
}

static FieldInfo make_numeric_dv(const std::string& name, int number) {
  return FieldInfo(
      name, number,
      false, false, false,
      IndexOptions::NONE,
      DocValuesType::NUMERIC,
      -1,
      std::map<std::string, std::string>{},
      0, 0, 0, 0);
}

int main() {
  // -----------------------------------------------------------------------
  // 1. Basic FieldInfo accessors
  // -----------------------------------------------------------------------
  {
    FieldInfo fi = make_text_field("body", 0);
    CHECK(fi.getName() == "body");
    CHECK(fi.getFieldNumber() == 0);
    CHECK(fi.getIndexOptions() == IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);
    CHECK(fi.getDocValuesType() == DocValuesType::NONE);
    CHECK(fi.getDocValuesGen() == -1);
    CHECK(!fi.omitsNorms());
    CHECK(fi.hasNorms());     // indexed + not omitNorms
    CHECK(!fi.hasPayloads());
    CHECK(!fi.hasVectors());
    CHECK(!fi.hasVectorValues());
    CHECK(!fi.isSoftDeletesField());
    CHECK(fi.getPointDimensionCount() == 0);
    CHECK(fi.getPointIndexDimensionCount() == 0);
    CHECK(fi.getPointNumBytes() == 0);
    CHECK(fi.getVectorDimension() == 0);
  }

  // -----------------------------------------------------------------------
  // 2. omitNorms field
  // -----------------------------------------------------------------------
  {
    FieldInfo fi = make_text_field("title", 1,
        IndexOptions::DOCS_AND_FREQS, /*omitNorms=*/true);
    CHECK(fi.omitsNorms());
    CHECK(!fi.hasNorms());  // indexed but norms omitted
  }

  // -----------------------------------------------------------------------
  // 3. storePayloads — needs DOCS_AND_FREQS_AND_POSITIONS
  // -----------------------------------------------------------------------
  {
    FieldInfo fi = make_text_field("pos_field", 2,
        IndexOptions::DOCS_AND_FREQS_AND_POSITIONS,
        false, /*storePayloads=*/true);
    CHECK(fi.hasPayloads());
  }

  // -----------------------------------------------------------------------
  // 4. Non-indexed (stored-only) field
  // -----------------------------------------------------------------------
  {
    FieldInfo fi = make_stored_only("stored", 3);
    CHECK(fi.getIndexOptions() == IndexOptions::NONE);
    CHECK(!fi.hasNorms());
    CHECK(!fi.hasPayloads());
    CHECK(!fi.hasVectors());
  }

  // -----------------------------------------------------------------------
  // 5. Numeric doc-values field
  // -----------------------------------------------------------------------
  {
    FieldInfo fi = make_numeric_dv("score", 4);
    CHECK(fi.getDocValuesType() == DocValuesType::NUMERIC);
  }

  // -----------------------------------------------------------------------
  // 6. FieldInfos construction and lookup
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("body", 0,
        IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS));
    infos.push_back(make_text_field("title", 1,
        IndexOptions::DOCS_AND_FREQS, /*omitNorms=*/true));
    infos.push_back(make_numeric_dv("score", 2));

    auto fis = std::make_shared<FieldInfos>(std::move(infos));

    // size
    CHECK(fis->size() == 3);

    // lookup by name
    const FieldInfo* body = fis->fieldInfo("body");
    CHECK(body != nullptr);
    CHECK(body->getName() == "body");
    CHECK(body->getFieldNumber() == 0);

    const FieldInfo* title = fis->fieldInfo("title");
    CHECK(title != nullptr);
    CHECK(title->getFieldNumber() == 1);

    const FieldInfo* score = fis->fieldInfo("score");
    CHECK(score != nullptr);
    CHECK(score->getDocValuesType() == DocValuesType::NUMERIC);

    // lookup by number
    const FieldInfo* by0 = fis->fieldInfo(0);
    CHECK(by0 != nullptr && by0->getName() == "body");

    const FieldInfo* by2 = fis->fieldInfo(2);
    CHECK(by2 != nullptr && by2->getName() == "score");

    // missing
    CHECK(fis->fieldInfo("nosuchfield") == nullptr);
    CHECK(fis->fieldInfo(99) == nullptr);

    // has* aggregates
    CHECK(fis->hasFreq());   // body and title have freqs
    CHECK(fis->hasProx());   // body has positions
    CHECK(fis->hasOffsets());// body has offsets
    CHECK(!fis->hasPayloads());
    CHECK(fis->hasNorms());  // body has norms (not omitted)
    CHECK(fis->hasDocValues());  // score has numeric DV
    CHECK(!fis->hasPointValues());
    CHECK(!fis->hasVectorValues());
  }

  // -----------------------------------------------------------------------
  // 7. FieldInfos with term vectors
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("tv_field", 0,
        IndexOptions::DOCS_AND_FREQS_AND_POSITIONS,
        false, false, /*storeTermVectors=*/true));
    FieldInfos fis(std::move(infos));
    CHECK(fis.hasVectors());
  }

  // -----------------------------------------------------------------------
  // 8. FieldInfos with payloads
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("pl_field", 0,
        IndexOptions::DOCS_AND_FREQS_AND_POSITIONS,
        false, /*storePayloads=*/true));
    FieldInfos fis(std::move(infos));
    CHECK(fis.hasPayloads());
  }

  // -----------------------------------------------------------------------
  // 9. Duplicate field name → std::invalid_argument
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("dup", 0));
    infos.push_back(make_text_field("dup", 1));  // same name, different number
    CHECK_THROWS(FieldInfos fis(std::move(infos)));
  }

  // -----------------------------------------------------------------------
  // 10. Duplicate field number → std::invalid_argument
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("aaa", 0));
    infos.push_back(make_text_field("bbb", 0));  // different name, same number
    CHECK_THROWS(FieldInfos fis(std::move(infos)));
  }

  // -----------------------------------------------------------------------
  // 11. Iterator (begin/end) over FieldInfos
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("f0", 0));
    infos.push_back(make_text_field("f1", 1));
    FieldInfos fis(std::move(infos));

    int count = 0;
    for (const auto& fi : fis) {
      (void)fi;
      ++count;
    }
    CHECK(count == 2);
  }

  // -----------------------------------------------------------------------
  // 12. FieldInfo consistency: payloads without positions → invalid_argument
  // -----------------------------------------------------------------------
  {
    CHECK_THROWS(
      FieldInfo bad("bad", 0, false, false,
                    /*storePayloads=*/true,
                    IndexOptions::DOCS_AND_FREQS,  // no positions!
                    DocValuesType::NONE, -1,
                    std::map<std::string, std::string>{},
                    0, 0, 0, 0)
    );
  }

  // -----------------------------------------------------------------------
  // 13. DOCS_AND_FREQS field: hasFreq=true, hasProx=false
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("freq_only", 0, IndexOptions::DOCS_AND_FREQS));
    FieldInfos fis(std::move(infos));
    CHECK(fis.hasFreq());
    CHECK(!fis.hasProx());
    CHECK(!fis.hasOffsets());
  }

  // -----------------------------------------------------------------------
  // 14. attributes map round-trip
  // -----------------------------------------------------------------------
  {
    std::map<std::string, std::string> attrs;
    attrs["codec"] = "Lucene90";
    FieldInfo fi("attr_field", 0, false, false, false,
                 IndexOptions::NONE, DocValuesType::NONE, -1,
                 attrs, 0, 0, 0, 0);
    CHECK(fi.getAttribute("codec") == "Lucene90");
    CHECK(fi.getAttribute("missing") == "");  // not found → empty string
  }

  // -----------------------------------------------------------------------
  // 15. DOCS-only field: hasFreq false in FieldInfos
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("docs_only", 0, IndexOptions::DOCS));
    FieldInfos fis(std::move(infos));
    // hasFreq: Java FieldInfos says hasFreq |= (indexOptions != DOCS)
    // so DOCS field does NOT contribute hasFreq
    CHECK(!fis.hasFreq());
    CHECK(!fis.hasProx());
  }

  // -----------------------------------------------------------------------
  // 16. NONE-indexed field: hasFreq true in FieldInfos (Java fidelity)
  //     Java: hasFreq |= (indexOptions != DOCS)  — NONE != DOCS is true
  // -----------------------------------------------------------------------
  {
    std::vector<FieldInfo> infos;
    infos.push_back(make_text_field("none_field", 0, IndexOptions::NONE));
    FieldInfos fis(std::move(infos));
    CHECK(fis.hasFreq());   // NONE != DOCS → contributes hasFreq (matches Java)
    CHECK(!fis.hasPostings());
  }

  // -----------------------------------------------------------------------
  // Report
  // -----------------------------------------------------------------------
  std::cout << "test_field_infos_main: " << g_tests_passed << "/" << g_tests_run
            << " tests passed\n";
  if (g_tests_passed == g_tests_run) {
    std::cout << "test_field_infos_main: all " << g_tests_passed << " tests passed\n";
    return 0;
  }
  return 1;
}
