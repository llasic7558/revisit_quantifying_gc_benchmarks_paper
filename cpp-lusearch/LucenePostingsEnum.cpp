#include "LucenePostingsEnum.hpp"
#include <memory>
#include <utility>

namespace cpplusearch {

LucenePostingsEnum::LucenePostingsEnum(std::unique_ptr<lucene::index::PostingsEnum> inner)
    : inner_(std::move(inner)) {}

int LucenePostingsEnum::docId()   const { return inner_->docID(); }
int LucenePostingsEnum::nextDoc()       { return inner_->nextDoc(); }
int LucenePostingsEnum::freq()    const { return inner_->freq(); }
int64_t LucenePostingsEnum::cost() const { return inner_->cost(); }

}  // namespace cpplusearch
