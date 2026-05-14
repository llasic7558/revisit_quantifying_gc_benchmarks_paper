#include "Weight.hpp"
#include "Scorer.hpp"
#include "LeafCollector.hpp"
#include "DocIdSetIterator.hpp"
#include <cstdio>
#include <memory>
#include <vector>
#include <utility>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)
#define CHECK_EQ(a, b) do { if ((a) != (b)) { \
    std::fprintf(stderr, "FAIL line %d: %s != %s\n", __LINE__, #a, #b); failures++; }} while (0)

// A trivial iterator that walks a fixed list of doc ids.
class VectorDISI : public lucene::DocIdSetIterator {
public:
    explicit VectorDISI(std::vector<int> docs) : docs_(std::move(docs)) {}
    int docID() const override {
        if (cur_ < 0) return -1;
        if (cur_ >= static_cast<int>(docs_.size())) return NO_MORE_DOCS;
        return docs_[static_cast<size_t>(cur_)];
    }
    int nextDoc() override { ++cur_; return docID(); }
    int64_t cost() const override { return static_cast<int64_t>(docs_.size()); }
private:
    std::vector<int> docs_;
    int cur_ = -1;
};

// A Scorer that scores every doc at a constant.
class ConstScorer : public lucene::Scorer {
public:
    ConstScorer(std::vector<int> docs, float score)
        : lucene::Scorer(nullptr), it_(std::move(docs)), fixed_(score) {}
    lucene::DocIdSetIterator& iterator() override { return it_; }
    float score() override { return fixed_; }
private:
    VectorDISI it_;
    float fixed_;
};

class VectorCollector : public lucene::LeafCollector {
public:
    void setScorer(lucene::Scorer& s) override { scorer_ = &s; }
    void collect(int doc) override {
        collected_.push_back({doc, scorer_ ? scorer_->score() : 0.0f});
    }
    struct Hit { int doc; float score; };
    std::vector<Hit> collected_;
    lucene::Scorer* scorer_ = nullptr;
};

int main() {
    auto scorer = std::make_shared<ConstScorer>(std::vector<int>{1, 3, 5, 7, 9}, 2.5f);
    lucene::DefaultBulkScorer bulk(scorer);

    VectorCollector col;
    bulk.scoreAll(col);

    CHECK_EQ(col.collected_.size(), static_cast<size_t>(5));
    if (col.collected_.size() == 5) {
        CHECK_EQ(col.collected_[0].doc, 1);
        CHECK_EQ(col.collected_[4].doc, 9);
        CHECK(col.collected_[2].score == 2.5f);
    }

    // Bounded range: score docs in [3, 8) should collect 3, 5, 7.
    auto scorer2 = std::make_shared<ConstScorer>(std::vector<int>{1, 3, 5, 7, 9}, 1.0f);
    lucene::DefaultBulkScorer bulk2(scorer2);
    VectorCollector col2;
    bulk2.score(col2, 3, 8);

    CHECK_EQ(col2.collected_.size(), static_cast<size_t>(3));
    if (col2.collected_.size() == 3) {
        CHECK_EQ(col2.collected_[0].doc, 3);
        CHECK_EQ(col2.collected_[2].doc, 7);
    }

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
