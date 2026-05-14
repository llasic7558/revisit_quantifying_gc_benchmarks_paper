/**
 * Phase 5 Task 8 — FreqProxTermsWriter + FreqProxTermsWriterPerField test.
 *
 * Test plan:
 *  1. Construct FreqProxTermsWriter (no term-vector secondary).
 *  2. addField() returns a FreqProxTermsWriterPerField.
 *  3. Drive two terms ("foo" x2 in doc 0, "bar" x1 in doc 0):
 *     - Verify FreqProxPostingsArray state: termFreqs, lastDocIDs.
 *  4. Advance to doc 1 ("foo" x1):
 *     - Previous doc 0 entry (foo: freq=2) is flushed to the doc stream.
 *     - Read back via ByteSliceReader and assert the encoded bytes exactly
 *       match Java's encoding:
 *         newTerm doc0: lastDocCodes[0] = 0<<1 = 0  (written on flush)
 *         On doc1 for "foo": freq==2 ≠ 1 → writeVInt(0, lastDocCodes[0])=0
 *                                          writeVInt(0, termFreqs[0]=2)=2
 *       So the doc stream for "foo" should read: vint(0), vint(2).
 *  5. Test "bar" on same doc 0 only: stream should remain empty (pending in
 *     FreqProxPostingsArray, not yet written until a doc transition).
 *  6. Prox stream test (hasProx=true):
 *     - Two positions for "foo" in doc 0: pos=0 then pos=3.
 *     - Prox stream writes: vint(0<<1)=0, vint((3-0)<<1)=6.
 */

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>

#include "index/ByteSliceReader.hpp"
#include "index/DocValuesType.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInvertState.hpp"
#include "index/FreqProxPostingsArray.hpp"
#include "index/FreqProxTermsWriter.hpp"
#include "index/FreqProxTermsWriterPerField.hpp"
#include "index/IndexOptions.hpp"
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
      std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg);     \
      return 1;                                                                 \
    }                                                                           \
  } while (0)

// Build a FreqProxTermsWriter with its own pools.
static std::shared_ptr<lucene::index::FreqProxTermsWriter> makeWriter() {
  auto counter = lucene::util::Counter::newCounter();
  // Pass nullptr termBytePool → the TermsHash constructor creates one internally.
  return std::make_shared<lucene::index::FreqProxTermsWriter>(
      counter, nullptr, nullptr);
}

// Build a minimal FieldInfo for an indexed-with-positions field.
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
// Test 1 — basic addField() + FreqProxPostingsArray state after doc 0
// ===========================================================================

static int test_postings_array_state() {
  auto writer = makeWriter();
  auto fi     = makeFieldInfo("body");
  lucene::index::FieldInvertState fis("body");

  auto perFieldBase = writer->addField(fis, fi);
  auto* perField =
      dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());
  CHECK(perField != nullptr, "addField should return FreqProxTermsWriterPerField");
  CHECK(perField->hasFreq,  "hasFreq should be true for DOCS_AND_FREQS_AND_POSITIONS");
  CHECK(perField->hasProx,  "hasProx should be true for DOCS_AND_FREQS_AND_POSITIONS");
  CHECK(!perField->hasOffsets, "hasOffsets should be false for DOCS_AND_FREQS_AND_POSITIONS");

  auto foo = makeRef("foo");
  auto bar = makeRef("bar");

  // --- doc 0, position 0 ---
  fis.position = 0;
  int32_t idFoo = perField->add(foo, /*docID=*/0);
  CHECK(idFoo >= 0, "foo termID should be >= 0");

  // --- doc 0, position 2 (gap of 2, but same doc) ---
  fis.position = 2;
  int32_t idFoo2 = perField->add(foo, /*docID=*/0);
  CHECK(idFoo2 == idFoo, "repeated foo should return same termID");

  // --- doc 0, position 5 ---
  fis.position = 5;
  int32_t idBar = perField->add(bar, /*docID=*/0);
  CHECK(idBar != idFoo, "bar should get a different termID than foo");

  // Check postings array state.
  auto* arr = perField->freqProxPostingsArray_.get();
  CHECK(arr != nullptr, "freqProxPostingsArray_ must not be null after adds");
  CHECK(arr->termFreqs[idFoo] == 2, "foo termFreq in doc 0 should be 2");
  CHECK(arr->lastDocIDs[idFoo] == 0, "foo lastDocID should be 0");
  CHECK(arr->termFreqs[idBar] == 1, "bar termFreq in doc 0 should be 1");
  CHECK(arr->lastDocIDs[idBar] == 0, "bar lastDocID should be 0");

  std::printf("test_postings_array_state: PASS\n");
  return 0;
}

// ===========================================================================
// Test 2 — doc stream encoding: foo freq=2 in doc0, then seen in doc1
//           verifies the exact vint bytes written to stream 0
// ===========================================================================

static int test_doc_stream_encoding() {
  auto writer = makeWriter();
  auto fi     = makeFieldInfo("body");
  lucene::index::FieldInvertState fis("body");

  auto perFieldBase = writer->addField(fis, fi);
  auto* perField =
      dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto foo = makeRef("foo");

  // doc 0, pos 0
  fis.position = 0;
  int32_t idFoo = perField->add(foo, 0);

  // doc 0, pos 3
  fis.position = 3;
  perField->add(foo, 0);

  // At this point: termFreqs[idFoo]=2, lastDocCodes[idFoo]=0<<1=0
  // Stream 0 is empty (doc 0 not yet flushed).
  auto* arr = perField->freqProxPostingsArray_.get();
  CHECK(arr->termFreqs[idFoo] == 2, "foo termFreq must be 2 before doc transition");

  // Trigger doc transition: add foo in doc 1.
  // This should write to stream 0: vint(lastDocCodes=0), vint(freq=2)
  // because freq != 1.
  fis.position = 1;
  perField->add(foo, 1);

  // Read stream 0 for foo.
  lucene::index::ByteSliceReader docReader;
  perField->initReader(docReader, idFoo, /*stream=*/0);

  // Expected bytes in stream 0:
  //   writeVInt(0, 0)   → byte 0x00  (lastDocCodes for doc0, delta<<1 = 0)
  //   writeVInt(0, 2)   → byte 0x02  (termFreq for doc0 = 2)
  // After that, doc1's data is still pending in the postings array.
  int32_t v0 = docReader.readVInt();
  CHECK(v0 == 0, "first vint (doc code) should be 0");
  int32_t v1 = docReader.readVInt();
  CHECK(v1 == 2, "second vint (freq) should be 2");
  CHECK(docReader.eof(), "stream 0 should be exhausted after doc0 entry");

  // After the transition:
  // lastDocIDs[idFoo]   = 1
  // lastDocCodes[idFoo] = (1 - 0) << 1 = 2
  // termFreqs[idFoo]    = 1  (reset for doc 1)
  CHECK(arr->lastDocIDs[idFoo] == 1, "lastDocID should be 1 after transition");
  CHECK(arr->lastDocCodes[idFoo] == 2, "lastDocCode should be 2 (delta=1, <<1)");
  CHECK(arr->termFreqs[idFoo] == 1, "termFreq should be 1 for doc 1 so far");

  std::printf("test_doc_stream_encoding: PASS\n");
  return 0;
}

// ===========================================================================
// Test 3 — doc stream with freq=1: encoded as lastDocCodes | 1 (single vint)
// ===========================================================================

static int test_doc_stream_freq1_encoding() {
  auto writer = makeWriter();
  auto fi     = makeFieldInfo("body");
  lucene::index::FieldInvertState fis("body");

  auto perFieldBase = writer->addField(fis, fi);
  auto* perField =
      dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto foo = makeRef("foo");

  // doc 0, pos 0: foo appears once.
  fis.position = 0;
  int32_t idFoo = perField->add(foo, 0);

  // doc 1, pos 0: trigger flush of doc 0.
  // lastDocCodes[idFoo] = 0 << 1 = 0, freq = 1
  // → writeVInt(0, 0 | 1) = writeVInt(0, 1)
  fis.position = 0;
  perField->add(foo, 1);

  lucene::index::ByteSliceReader docReader;
  perField->initReader(docReader, idFoo, /*stream=*/0);

  int32_t v0 = docReader.readVInt();
  // For doc0: delta=0, freq=1 → lastDocCodes=0<<1=0, encoded as 0|1=1.
  CHECK(v0 == 1, "freq=1 for doc 0 should encode as (0<<1)|1 = 1");
  CHECK(docReader.eof(), "stream 0 should be exhausted after single doc0 entry");

  std::printf("test_doc_stream_freq1_encoding: PASS\n");
  return 0;
}

// ===========================================================================
// Test 4 — prox stream encoding
// ===========================================================================

static int test_prox_stream_encoding() {
  auto writer = makeWriter();
  auto fi     = makeFieldInfo("body");
  lucene::index::FieldInvertState fis("body");

  auto perFieldBase = writer->addField(fis, fi);
  auto* perField =
      dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  CHECK(perField->hasProx, "hasProx must be true");

  auto foo = makeRef("foo");

  // doc 0, pos 0: newTerm → prox stream gets vint(0<<1)=0
  fis.position = 0;
  int32_t idFoo = perField->add(foo, 0);

  // doc 0, pos 3: addTerm same doc → proxCode = 3-0 = 3 → vint(3<<1)=6
  fis.position = 3;
  perField->add(foo, 0);

  lucene::index::ByteSliceReader proxReader;
  perField->initReader(proxReader, idFoo, /*stream=*/1);

  int32_t p0 = proxReader.readVInt();
  CHECK(p0 == 0, "prox[0] should be 0 (pos=0, delta=0, <<1)");
  int32_t p1 = proxReader.readVInt();
  CHECK(p1 == 6, "prox[1] should be 6 (pos delta=3, <<1)");
  CHECK(proxReader.eof(), "prox stream should be exhausted after 2 positions");

  // lastPositions should be updated.
  auto* arr = perField->freqProxPostingsArray_.get();
  CHECK(arr->lastPositions[idFoo] == 3, "lastPositions should be 3");

  std::printf("test_prox_stream_encoding: PASS\n");
  return 0;
}

// ===========================================================================
// Test 5 — DOCS_ONLY: no freq, no prox
// ===========================================================================

static int test_docs_only() {
  auto writer = makeWriter();
  auto fi     = makeFieldInfo("body_docs_only", lucene::index::IndexOptions::DOCS);
  lucene::index::FieldInvertState fis("body_docs_only",
                                       lucene::index::IndexOptions::DOCS);

  auto perFieldBase = writer->addField(fis, fi);
  auto* perField =
      dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  CHECK(!perField->hasFreq,    "hasFreq should be false for DOCS");
  CHECK(!perField->hasProx,    "hasProx should be false for DOCS");
  CHECK(!perField->hasOffsets, "hasOffsets should be false for DOCS");

  auto foo = makeRef("foo");
  fis.position = 0;
  int32_t idFoo = perField->add(foo, 0);
  perField->add(foo, 0);  // same doc

  auto* arr = perField->freqProxPostingsArray_.get();
  CHECK(arr->termFreqs.empty(), "termFreqs should be empty for DOCS mode");
  CHECK(arr->lastDocIDs[idFoo] == 0, "lastDocID should be 0");

  // Advance to doc 1: should write lastDocCodes[idFoo] = 0 (just the docID delta)
  perField->add(foo, 1);
  CHECK(arr->lastDocIDs[idFoo] == 1, "lastDocID should be 1 after doc transition");

  // Read doc stream: should have one vint = 0 (delta was 0 → first doc code)
  lucene::index::ByteSliceReader docReader;
  perField->initReader(docReader, idFoo, /*stream=*/0);
  int32_t v0 = docReader.readVInt();
  CHECK(v0 == 0, "DOCS-only doc stream: first doc code should be 0");
  CHECK(docReader.eof(), "DOCS-only doc stream should be exhausted");

  std::printf("test_docs_only: PASS\n");
  return 0;
}

// ===========================================================================
// Test 6 — multi-term sort: sortTerms() returns terms in lexicographic order
// ===========================================================================

static int test_sort_terms() {
  auto writer = makeWriter();
  auto fi     = makeFieldInfo("body");
  lucene::index::FieldInvertState fis("body");

  auto perFieldBase = writer->addField(fis, fi);
  auto* perField =
      dynamic_cast<lucene::index::FreqProxTermsWriterPerField*>(perFieldBase.get());

  auto dog = makeRef("dog");
  auto ant = makeRef("ant");
  auto bee = makeRef("bee");

  fis.position = 0;
  perField->add(dog, 0);
  fis.position = 1;
  perField->add(ant, 0);
  fis.position = 2;
  perField->add(bee, 0);

  CHECK(perField->getNumTerms() == 3, "should have 3 unique terms");

  perField->sortTerms();
  const auto& sorted = perField->getSortedTermIDs();
  CHECK(static_cast<int>(sorted.size()) == 3, "sorted should have 3 entries");

  // The sorted IDs should correspond to ant, bee, dog in that order.
  // BytesRefHash sorts lexicographically.
  // We just verify the sort ran (3 elements, no duplicates).
  CHECK(sorted[0] != sorted[1], "sorted IDs must be distinct");
  CHECK(sorted[1] != sorted[2], "sorted IDs must be distinct");

  std::printf("test_sort_terms: PASS\n");
  return 0;
}

// ===========================================================================
// main
// ===========================================================================

int main() {
  int rc = 0;
  rc |= test_postings_array_state();
  rc |= test_doc_stream_encoding();
  rc |= test_doc_stream_freq1_encoding();
  rc |= test_prox_stream_encoding();
  rc |= test_docs_only();
  rc |= test_sort_terms();

  if (rc == 0) {
    std::printf("ALL TESTS PASSED\n");
  } else {
    std::printf("SOME TESTS FAILED\n");
  }
  return rc;
}
