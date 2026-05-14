#include "LuceneTerms.hpp"
#include "LucenePostingsEnum.hpp"
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "index/PostingsEnum.hpp"  // for FREQS flag
#include <memory>
#include <utility>

namespace cpplusearch {

LuceneTerms::LuceneTerms(std::shared_ptr<lucene::codecs::blocktree::FieldReader> field)
    : field_(std::move(field)) {}

int64_t LuceneTerms::size() const {
  return field_ ? field_->size() : 0;
}

int64_t LuceneTerms::getDocCount() const {
  return field_ ? static_cast<int64_t>(field_->getDocCount()) : 0;
}

int64_t LuceneTerms::getSumTotalTermFreq() const {
  return field_ ? field_->getSumTotalTermFreq() : 0;
}

std::shared_ptr<PostingsEnum> LuceneTerms::postings(const lucene::BytesRef& term) const {
  if (!field_) return nullptr;

  // iterator() returns shared_ptr<lucene::index::TermsEnum>; downcast to
  // SegmentTermsEnum to access postings().
  auto base_te = field_->iterator();
  if (!base_te) return nullptr;
  auto te = std::dynamic_pointer_cast<lucene::codecs::blocktree::SegmentTermsEnum>(base_te);
  if (!te) return nullptr;

  if (!te->seekExact(term)) return nullptr;

  // Request DOCS + FREQS; positions/offsets/payloads not needed for BM25.
  constexpr int FLAGS = lucene::index::PostingsEnum::FREQS;
  auto inner = te->postings(/*reuse=*/nullptr, FLAGS);
  if (!inner) return nullptr;
  return std::make_shared<LucenePostingsEnum>(std::move(inner));
}

}  // namespace cpplusearch
