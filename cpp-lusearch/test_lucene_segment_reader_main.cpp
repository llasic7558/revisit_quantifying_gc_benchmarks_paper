#include "LuceneSegmentReader.hpp"
#include "LuceneTerms.hpp"
#include "PostingsEnum.hpp"
#include "Term.hpp"

#include "store/NIOFSDirectory.hpp"
#include "index/SegmentInfos.hpp"
#include "codecs/lucene95/Lucene95Codec.hpp"

#include <cassert>
#include <cstdio>
#include <memory>
#include <string>

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: test_lucene_segment_reader <fixture-dir>\n");
    return 2;
  }
  std::string fixtureDir = argv[1];

  auto dir = std::make_shared<lucene::store::NIOFSDirectory>(fixtureDir);

  auto codec = std::make_shared<lucene::codecs::lucene95::Lucene95Codec>();
  auto codecResolver = [&codec](const std::string&) {
    return std::static_pointer_cast<lucene::codecs::Codec>(codec);
  };
  auto sis = lucene::index::SegmentInfos::readLatestCommit(dir, codecResolver);
  assert(sis->size() == 1);

  auto sci = sis->info(0);
  auto seg = cpplusearch::LuceneSegmentReader::open(dir, sci);

  // tiny_index has 3 docs, 2 fields ("contents", "path").
  assert(seg->maxDoc() == 3);
  assert(seg->numDocs() == 3);

  auto contentsTerms = seg->terms("contents");
  assert(contentsTerms);
  assert(contentsTerms->size() > 0);

  // "the" appears in docs 0 and 1 (analyzed by StandardAnalyzer — docFreq=2).
  lucene::BytesRef the(std::string("the"));
  auto pe = contentsTerms->postings(the);
  assert(pe);
  int seen = 0;
  while (pe->nextDoc() != cpplusearch::PostingsEnum::NO_MORE_DOCS) ++seen;
  assert(seen == 2);

  // path field: each doc's path is its full token (StringField — no analysis).
  auto pathTerms = seg->terms("path");
  assert(pathTerms);
  assert(pathTerms->size() == 3);

  // contents is a TextField — has norms.
  uint8_t n0 = seg->normForDoc("contents", 0);
  assert(n0 != 0);

  // path is a StringField — typically omits norms by default in Lucene 9. Either
  // a non-zero byte (if norms enabled) or 0 (if omitted) is acceptable; just
  // confirm the call doesn't throw.
  (void)seg->normForDoc("path", 0);

  // Out-of-range docId: should return 0, not throw.
  uint8_t oob = seg->normForDoc("contents", 100);
  assert(oob == 0);

  // tiny_index's FixtureBuilder.java set d1.path = "doc1", d2.path = "doc2", d3.path = "doc3".
  auto p0 = seg->storedField(0, "path");
  assert(p0.has_value());
  assert(*p0 == "doc1");

  auto p1 = seg->storedField(1, "path");
  assert(p1.has_value() && *p1 == "doc2");

  auto missing = seg->storedField(0, "no_such_field");
  assert(!missing.has_value());

  std::printf("test_lucene_segment_reader_main: 11 tests passed\n");
  return 0;
}
