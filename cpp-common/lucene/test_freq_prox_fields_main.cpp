/**
 * Phase 5 Task 9 — FreqProxFields adapter test.
 *
 * Test plan:
 *  1. Set up: ByteBlockPool/IntBlockPool/Counter, FreqProxTermsWriter with one
 *     field "contents" (DOCS_AND_FREQS_AND_POSITIONS).
 *  2. Drive doc 0: add("foo") pos=0, add("foo") pos=1, add("bar") pos=2 → finish().
 *  3. Drive doc 1: add("foo") pos=0, add("baz") pos=1 → finish().
 *  4. Construct FreqProxFields from the per-field writer.
 *  5. Walk:
 *     - fields.size() == 1  (one field: "contents")
 *     - fields.terms("contents") != null
 *     - terms iterator returns 3 terms in sorted order: bar, baz, foo
 *     - For "bar":  docFreq()==1, totalTermFreq()==1.  Postings: doc0, freq=1, pos=2
 *     - For "baz":  docFreq()==1, totalTermFreq()==1.  Postings: doc1, freq=1, pos=1
 *     - For "foo":  docFreq()==2, totalTermFreq()==3.
 *                   Postings: doc0 freq=2 positions=[0,1]; doc1 freq=1 position=[0]
 */

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "index/DocValuesType.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInvertState.hpp"
#include "index/FreqProxFields.hpp"
#include "index/FreqProxPostingsArray.hpp"
#include "index/FreqProxTermsWriter.hpp"
#include "index/FreqProxTermsWriterPerField.hpp"
#include "index/IndexOptions.hpp"
#include "index/PostingsEnum.hpp"
#include "index/Terms.hpp"
#include "index/TermsEnum.hpp"
#include "util/ByteBlockPool.hpp"
#include "util/Counter.hpp"
#include "util/IntBlockPool.hpp"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static lucene::BytesRef makeRef(const char* s) {
  lucene::BytesRef ref;
  ref.length = static_cast<int>(std::strlen(s));
  ref.bytes.assign(reinterpret_cast<const uint8_t*>(s),
                   reinterpret_cast<const uint8_t*>(s) + ref.length);
  ref.offset = 0;
  return ref;
}

#define CHECK(cond, msg)                                                        \
  do {                                                                          \
    if (!(cond)) {                                                              \
      std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));   \
      return 1;                                                                 \
    }                                                                           \
  } while (0)

// Compare BytesRef against C string.
static bool refEq(const lucene::BytesRef* ref, const char* s) {
  if (!ref) return false;
  size_t len = std::strlen(s);
  if (static_cast<size_t>(ref->length) != len) return false;
  return std::memcmp(ref->bytes.data() + ref->offset,
                     reinterpret_cast<const uint8_t*>(s), len) == 0;
}

// ---------------------------------------------------------------------------
// Build shared writer + field setup
// ---------------------------------------------------------------------------

static lucene::index::FieldInfo makeFieldInfo(
    const std::string& name,
    lucene::index::IndexOptions opts =
        lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS) {
  return lucene::index::FieldInfo(
      name,
      /*number=*/0,
      /*storeTermVector=*/false,
      /*omitNorms=*/false,
      /*storePayloads=*/false,
      opts,
      lucene::index::DocValuesType::NONE,
      /*dvGen=*/-1,
      /*attributes=*/std::map<std::string, std::string>{},
      /*pointDimensionCount=*/0,
      /*pointIndexDimensionCount=*/0,
      /*pointNumBytes=*/0,
      /*vectorDimension=*/0);
}

// ===========================================================================
// Test 1 — basic FreqProxFields construction and field enumeration
// ===========================================================================

static int test_fields_construction() {
  auto counter  = lucene::util::Counter::newCounter();
  auto writer   = std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
  auto fi  = makeFieldInfo("contents");
  lucene::index::FieldInvertState fis("contents");

  auto perFieldBase = writer->addField(fis, fi);
  auto* pf = dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());
  CHECK(pf != nullptr, "addField should return FreqProxTermsWriterPerField");

  auto foo = makeRef("foo");
  auto bar = makeRef("bar");
  auto baz = makeRef("baz");

  // --- doc 0 ---
  fis.position = 0;  pf->add(foo, 0);
  fis.position = 1;  pf->add(foo, 0);
  fis.position = 2;  pf->add(bar, 0);
  pf->finish();

  // --- doc 1 ---
  fis.position = 0;  pf->add(foo, 1);
  fis.position = 1;  pf->add(baz, 1);
  pf->finish();

  // Build FreqProxFields.
  std::vector<std::shared_ptr<lucene::index::FreqProxTermsWriterPerField>> fields{
      std::static_pointer_cast<lucene::index::FreqProxTermsWriterPerField>(
          perFieldBase)};
  lucene::index::FreqProxFields fpf(fields);

  CHECK(fpf.size() == 1, "should have 1 field");

  auto fieldNames = fpf.names();
  CHECK(fieldNames.size() == 1, "names() should return 1 entry");
  CHECK(fieldNames[0] == "contents", "field name should be 'contents'");

  // terms("missing") → null
  CHECK(fpf.terms("missing") == nullptr, "missing field should return nullptr");

  // terms("contents") → non-null
  auto t = fpf.terms("contents");
  CHECK(t != nullptr, "terms('contents') should not be null");
  CHECK(t->hasFreqs(),     "hasFreqs should be true");
  CHECK(t->hasPositions(), "hasPositions should be true");
  CHECK(!t->hasOffsets(),  "hasOffsets should be false for DOCS_AND_FREQS_AND_POSITIONS");

  std::printf("test_fields_construction: PASS\n");
  return 0;
}

// ===========================================================================
// Test 2 — TermsEnum iteration in sorted order
// ===========================================================================

static int test_terms_enum_order() {
  auto counter  = lucene::util::Counter::newCounter();
  auto writer   = std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
  auto fi  = makeFieldInfo("contents");
  lucene::index::FieldInvertState fis("contents");

  auto perFieldBase = writer->addField(fis, fi);
  auto* pf = dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto foo = makeRef("foo");
  auto bar = makeRef("bar");
  auto baz = makeRef("baz");

  fis.position = 0;  pf->add(foo, 0);
  fis.position = 1;  pf->add(foo, 0);
  fis.position = 2;  pf->add(bar, 0);
  pf->finish();
  fis.position = 0;  pf->add(foo, 1);
  fis.position = 1;  pf->add(baz, 1);
  pf->finish();

  std::vector<std::shared_ptr<lucene::index::FreqProxTermsWriterPerField>> fields{
      std::static_pointer_cast<lucene::index::FreqProxTermsWriterPerField>(
          perFieldBase)};
  lucene::index::FreqProxFields fpf(fields);

  auto t  = fpf.terms("contents");
  CHECK(t != nullptr, "terms('contents') must not be null");

  auto te = t->iterator();
  CHECK(te != nullptr, "TermsEnum must not be null");

  // Expect: bar, baz, foo (sorted order)
  const lucene::BytesRef* term;

  term = te->next();
  CHECK(refEq(term, "bar"), "first term should be 'bar'");

  term = te->next();
  CHECK(refEq(term, "baz"), "second term should be 'baz'");

  term = te->next();
  CHECK(refEq(term, "foo"), "third term should be 'foo'");

  term = te->next();
  CHECK(term == nullptr, "should be exhausted after 3 terms");

  std::printf("test_terms_enum_order: PASS\n");
  return 0;
}

// ===========================================================================
// Test 3 — docFreq + totalTermFreq for each term
// ===========================================================================

static int test_term_stats() {
  auto counter  = lucene::util::Counter::newCounter();
  auto writer   = std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
  auto fi  = makeFieldInfo("contents");
  lucene::index::FieldInvertState fis("contents");

  auto perFieldBase = writer->addField(fis, fi);
  auto* pf = dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto foo = makeRef("foo");
  auto bar = makeRef("bar");
  auto baz = makeRef("baz");

  fis.position = 0;  pf->add(foo, 0);
  fis.position = 1;  pf->add(foo, 0);
  fis.position = 2;  pf->add(bar, 0);
  pf->finish();
  fis.position = 0;  pf->add(foo, 1);
  fis.position = 1;  pf->add(baz, 1);
  pf->finish();

  std::vector<std::shared_ptr<lucene::index::FreqProxTermsWriterPerField>> fields{
      std::static_pointer_cast<lucene::index::FreqProxTermsWriterPerField>(
          perFieldBase)};
  lucene::index::FreqProxFields fpf(fields);

  auto te = fpf.terms("contents")->iterator();

  // "bar": docFreq=1, totalTermFreq=1
  te->next();  // bar
  CHECK(te->docFreq()        == 1, "bar docFreq should be 1");
  CHECK(te->totalTermFreq()  == 1, "bar totalTermFreq should be 1");

  // "baz": docFreq=1, totalTermFreq=1
  te->next();  // baz
  CHECK(te->docFreq()        == 1, "baz docFreq should be 1");
  CHECK(te->totalTermFreq()  == 1, "baz totalTermFreq should be 1");

  // "foo": docFreq=2, totalTermFreq=3
  te->next();  // foo
  CHECK(te->docFreq()        == 2, "foo docFreq should be 2");
  CHECK(te->totalTermFreq()  == 3, "foo totalTermFreq should be 3");

  std::printf("test_term_stats: PASS\n");
  return 0;
}

// ===========================================================================
// Test 4 — PostingsEnum for "foo" (positions, two docs)
// ===========================================================================

static int test_foo_postings() {
  auto counter  = lucene::util::Counter::newCounter();
  auto writer   = std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
  auto fi  = makeFieldInfo("contents");
  lucene::index::FieldInvertState fis("contents");

  auto perFieldBase = writer->addField(fis, fi);
  auto* pf = dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto foo = makeRef("foo");
  auto bar = makeRef("bar");
  auto baz = makeRef("baz");

  fis.position = 0;  pf->add(foo, 0);
  fis.position = 1;  pf->add(foo, 0);
  fis.position = 2;  pf->add(bar, 0);
  pf->finish();
  fis.position = 0;  pf->add(foo, 1);
  fis.position = 1;  pf->add(baz, 1);
  pf->finish();

  std::vector<std::shared_ptr<lucene::index::FreqProxTermsWriterPerField>> fields{
      std::static_pointer_cast<lucene::index::FreqProxTermsWriterPerField>(
          perFieldBase)};
  lucene::index::FreqProxFields fpf(fields);

  auto te = fpf.terms("contents")->iterator();

  // Skip to "foo" (3rd term in sorted order: bar, baz, foo)
  te->next();  // bar
  te->next();  // baz
  te->next();  // foo

  // Request positions.
  auto pe = te->postings(nullptr, lucene::index::PostingsEnum::POSITIONS);
  CHECK(pe != nullptr, "postings() should not return null for foo");

  // doc 0, freq=2, positions=[0,1]
  int d0 = pe->nextDoc();
  CHECK(d0 == 0, "foo: first doc should be 0");
  CHECK(pe->freq() == 2, "foo: freq in doc 0 should be 2");

  int p0 = pe->nextPosition();
  CHECK(p0 == 0, "foo: first position in doc 0 should be 0");
  int p1 = pe->nextPosition();
  CHECK(p1 == 1, "foo: second position in doc 0 should be 1");

  // doc 1, freq=1, position=[0]
  int d1 = pe->nextDoc();
  CHECK(d1 == 1, "foo: second doc should be 1");
  CHECK(pe->freq() == 1, "foo: freq in doc 1 should be 1");

  int p2 = pe->nextPosition();
  CHECK(p2 == 0, "foo: position in doc 1 should be 0");

  // Exhausted.
  int end = pe->nextDoc();
  CHECK(end == lucene::DocIdSetIterator::NO_MORE_DOCS,
        "foo: should be exhausted after doc 1");

  std::printf("test_foo_postings: PASS\n");
  return 0;
}

// ===========================================================================
// Test 5 — PostingsEnum for "bar" (single doc)
// ===========================================================================

static int test_bar_postings() {
  auto counter  = lucene::util::Counter::newCounter();
  auto writer   = std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
  auto fi  = makeFieldInfo("contents");
  lucene::index::FieldInvertState fis("contents");

  auto perFieldBase = writer->addField(fis, fi);
  auto* pf = dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto foo = makeRef("foo");
  auto bar = makeRef("bar");
  auto baz = makeRef("baz");

  fis.position = 0;  pf->add(foo, 0);
  fis.position = 1;  pf->add(foo, 0);
  fis.position = 2;  pf->add(bar, 0);
  pf->finish();
  fis.position = 0;  pf->add(foo, 1);
  fis.position = 1;  pf->add(baz, 1);
  pf->finish();

  std::vector<std::shared_ptr<lucene::index::FreqProxTermsWriterPerField>> fields{
      std::static_pointer_cast<lucene::index::FreqProxTermsWriterPerField>(
          perFieldBase)};
  lucene::index::FreqProxFields fpf(fields);

  auto te = fpf.terms("contents")->iterator();

  // "bar" is the first in sorted order.
  te->next();  // bar

  auto pe = te->postings(nullptr, lucene::index::PostingsEnum::POSITIONS);

  int d0 = pe->nextDoc();
  CHECK(d0 == 0, "bar: only doc should be 0");
  CHECK(pe->freq() == 1, "bar: freq in doc 0 should be 1");

  int p0 = pe->nextPosition();
  CHECK(p0 == 2, "bar: position in doc 0 should be 2");

  int end = pe->nextDoc();
  CHECK(end == lucene::DocIdSetIterator::NO_MORE_DOCS,
        "bar: should be exhausted after doc 0");

  std::printf("test_bar_postings: PASS\n");
  return 0;
}

// ===========================================================================
// Test 6 — PostingsEnum for "baz" (single doc, in doc 1)
// ===========================================================================

static int test_baz_postings() {
  auto counter  = lucene::util::Counter::newCounter();
  auto writer   = std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
  auto fi  = makeFieldInfo("contents");
  lucene::index::FieldInvertState fis("contents");

  auto perFieldBase = writer->addField(fis, fi);
  auto* pf = dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto foo = makeRef("foo");
  auto bar = makeRef("bar");
  auto baz = makeRef("baz");

  fis.position = 0;  pf->add(foo, 0);
  fis.position = 1;  pf->add(foo, 0);
  fis.position = 2;  pf->add(bar, 0);
  pf->finish();
  fis.position = 0;  pf->add(foo, 1);
  fis.position = 1;  pf->add(baz, 1);
  pf->finish();

  std::vector<std::shared_ptr<lucene::index::FreqProxTermsWriterPerField>> fields{
      std::static_pointer_cast<lucene::index::FreqProxTermsWriterPerField>(
          perFieldBase)};
  lucene::index::FreqProxFields fpf(fields);

  auto te = fpf.terms("contents")->iterator();

  te->next();  // bar
  te->next();  // baz

  auto pe = te->postings(nullptr, lucene::index::PostingsEnum::POSITIONS);

  int d0 = pe->nextDoc();
  CHECK(d0 == 1, "baz: only doc should be 1");
  CHECK(pe->freq() == 1, "baz: freq in doc 1 should be 1");

  int p0 = pe->nextPosition();
  CHECK(p0 == 1, "baz: position in doc 1 should be 1");

  int end = pe->nextDoc();
  CHECK(end == lucene::DocIdSetIterator::NO_MORE_DOCS,
        "baz: should be exhausted after doc 1");

  std::printf("test_baz_postings: PASS\n");
  return 0;
}

// ===========================================================================
// Test 7 — seekCeil
// ===========================================================================

static int test_seekceil() {
  auto counter  = lucene::util::Counter::newCounter();
  auto writer   = std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
  auto fi  = makeFieldInfo("contents");
  lucene::index::FieldInvertState fis("contents");

  auto perFieldBase = writer->addField(fis, fi);
  auto* pf = dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto foo = makeRef("foo");
  auto bar = makeRef("bar");
  auto baz = makeRef("baz");

  fis.position = 0; pf->add(foo, 0);
  fis.position = 1; pf->add(bar, 0);
  fis.position = 2; pf->add(baz, 0);
  pf->finish();

  std::vector<std::shared_ptr<lucene::index::FreqProxTermsWriterPerField>> fields{
      std::static_pointer_cast<lucene::index::FreqProxTermsWriterPerField>(
          perFieldBase)};
  lucene::index::FreqProxFields fpf(fields);

  auto te = fpf.terms("contents")->iterator();

  // Seek to "baz" — FOUND
  auto baz2 = makeRef("baz");
  auto status = te->seekCeil(baz2);
  CHECK(status == lucene::index::SeekStatus::FOUND, "seekCeil('baz') should return FOUND");
  CHECK(refEq(te->term(), "baz"), "term after seekCeil('baz') should be 'baz'");

  // Seek to "cat" — NOT_FOUND (cat > baz, cat < foo)
  auto cat = makeRef("cat");
  status = te->seekCeil(cat);
  CHECK(status == lucene::index::SeekStatus::NOT_FOUND,
        "seekCeil('cat') should return NOT_FOUND");
  CHECK(refEq(te->term(), "foo"), "positioned after seekCeil('cat') should be 'foo'");

  // Seek to "zzz" — END
  auto zzz = makeRef("zzz");
  status = te->seekCeil(zzz);
  CHECK(status == lucene::index::SeekStatus::END, "seekCeil('zzz') should return END");

  std::printf("test_seekceil: PASS\n");
  return 0;
}

// ===========================================================================
// Test 8 — FreqProxDocsEnum (no positions)
// ===========================================================================

static int test_docs_enum() {
  auto counter  = lucene::util::Counter::newCounter();
  auto writer   = std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
  auto fi  = makeFieldInfo("body", lucene::index::IndexOptions::DOCS_AND_FREQS);
  lucene::index::FieldInvertState fis("body", lucene::index::IndexOptions::DOCS_AND_FREQS);

  auto perFieldBase = writer->addField(fis, fi);
  auto* pf = dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());
  CHECK(!pf->hasProx, "DOCS_AND_FREQS should not have positions");

  auto foo = makeRef("foo");

  fis.position = 0;  pf->add(foo, 0);
  fis.position = 1;  pf->add(foo, 0);
  pf->finish();
  fis.position = 0;  pf->add(foo, 1);
  pf->finish();

  std::vector<std::shared_ptr<lucene::index::FreqProxTermsWriterPerField>> fields{
      std::static_pointer_cast<lucene::index::FreqProxTermsWriterPerField>(
          perFieldBase)};
  lucene::index::FreqProxFields fpf(fields);

  auto te = fpf.terms("body")->iterator();
  te->next();  // foo

  // Request freqs only (no positions).
  auto pe = te->postings(nullptr, lucene::index::PostingsEnum::FREQS);
  CHECK(pe != nullptr, "postings(FREQS) should not be null");

  int d0 = pe->nextDoc();
  CHECK(d0 == 0, "docs_enum: first doc should be 0");
  CHECK(pe->freq() == 2, "docs_enum: freq in doc 0 should be 2");

  int d1 = pe->nextDoc();
  CHECK(d1 == 1, "docs_enum: second doc should be 1");
  CHECK(pe->freq() == 1, "docs_enum: freq in doc 1 should be 1");

  int end = pe->nextDoc();
  CHECK(end == lucene::DocIdSetIterator::NO_MORE_DOCS,
        "docs_enum: should be exhausted after doc 1");

  std::printf("test_docs_enum: PASS\n");
  return 0;
}

// ===========================================================================
// main
// ===========================================================================

int main() {
  int rc = 0;
  rc |= test_fields_construction();
  rc |= test_terms_enum_order();
  rc |= test_term_stats();
  rc |= test_foo_postings();
  rc |= test_bar_postings();
  rc |= test_baz_postings();
  rc |= test_seekceil();
  rc |= test_docs_enum();

  if (rc == 0) {
    std::printf("ALL TESTS PASSED\n");
  } else {
    std::printf("SOME TESTS FAILED\n");
  }
  return rc;
}
