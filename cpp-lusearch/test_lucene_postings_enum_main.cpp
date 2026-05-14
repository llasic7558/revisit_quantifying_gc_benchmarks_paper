#include "LucenePostingsEnum.hpp"
#include "index/PostingsEnum.hpp"
#include "BytesRef.hpp"

#include <cassert>
#include <cstdio>
#include <limits>
#include <memory>
#include <vector>
#include <utility>

namespace {

class MockInnerEnum : public lucene::index::PostingsEnum {
 public:
  std::vector<std::pair<int, int>> docFreqs;  // (docID, freq)
  size_t cur_ = std::numeric_limits<size_t>::max();

  int docID() const override {
    if (cur_ == std::numeric_limits<size_t>::max()) return -1;
    if (cur_ >= docFreqs.size()) return NO_MORE_DOCS;
    return docFreqs[cur_].first;
  }
  int nextDoc() override {
    cur_ = (cur_ == std::numeric_limits<size_t>::max()) ? 0 : cur_ + 1;
    return docID();
  }
  int advance(int target) override {
    while (nextDoc() < target && docID() != NO_MORE_DOCS) {}
    return docID();
  }
  int freq() const override { return docFreqs[cur_].second; }
  int64_t cost() const override { return static_cast<int64_t>(docFreqs.size()); }
  int nextPosition() override { return -1; }
  int startOffset() const override { return -1; }
  int endOffset() const override { return -1; }
  const lucene::BytesRef* getPayload() const override { return nullptr; }
};

}  // namespace

int main() {
  auto inner = std::make_unique<MockInnerEnum>();
  inner->docFreqs = {{1, 3}, {5, 2}, {7, 1}};
  cpplusearch::LucenePostingsEnum adapter(std::move(inner));

  assert(adapter.docId() == -1);
  assert(adapter.nextDoc() == 1);
  assert(adapter.docId()   == 1);
  assert(adapter.freq()    == 3);
  assert(adapter.nextDoc() == 5);
  assert(adapter.freq()    == 2);
  assert(adapter.nextDoc() == 7);
  assert(adapter.freq()    == 1);
  assert(adapter.nextDoc() == cpplusearch::PostingsEnum::NO_MORE_DOCS);
  assert(adapter.cost() == 3);

  std::printf("test_lucene_postings_enum_main: 10 tests passed\n");
  return 0;
}
