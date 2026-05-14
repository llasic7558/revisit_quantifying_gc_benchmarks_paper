#include "FreqProxTermsWriter.hpp"

#include <algorithm>
#include <memory>
#include <vector>
#include <utility>

#include "FreqProxFields.hpp"
#include "FreqProxTermsWriterPerField.hpp"

namespace lucene::index {

FreqProxTermsWriter::FreqProxTermsWriter(
    std::shared_ptr<lucene::util::Counter>       bytesUsed,
    std::shared_ptr<lucene::util::ByteBlockPool> termBytePool,
    std::shared_ptr<TermsHash>                   termVectors)
    : TermsHash(std::move(bytesUsed),
                std::move(termBytePool),
                std::move(termVectors)) {}

std::shared_ptr<TermsHashPerField> FreqProxTermsWriter::addField(
    FieldInvertState& invertState, FieldInfo& fieldInfo) {
  // If there is a secondary TermsHash (term vectors), chain its per-field
  // child to this one.  In Phase 5, nextTermsHash_ is always null.
  std::shared_ptr<TermsHashPerField> nextPerField;
  if (nextTermsHash_) {
    nextPerField = nextTermsHash_->addField(invertState, fieldInfo);
  }

  // Build a TermsHash wrapper that hands the already-constructed pools to
  // FreqProxTermsWriterPerField without requiring enable_shared_from_this on
  // TermsHash.  We capture the pool pointers via a thin proxy TermsHash.
  // Actually the simplest approach: pass *this by constructing a non-owning
  // shared_ptr.  Since FreqProxTermsWriterPerField immediately extracts the
  // pool shared_ptrs from the TermsHash and does NOT hold onto the TermsHash
  // pointer beyond the constructor, we can pass a no-op-deleter shared_ptr.
  auto self = std::shared_ptr<TermsHash>(this, [](TermsHash*) {});

  // Pass the caller's invertState as a shared_ptr (non-owning alias so the
  // caller retains ownership — the caller is the DefaultIndexingChain which
  // holds the canonical FieldInvertState and updates it per-token).
  return std::make_shared<FreqProxTermsWriterPerField>(
      std::shared_ptr<FieldInvertState>(&invertState, [](FieldInvertState*) {}),
      self,
      fieldInfo,
      std::move(nextPerField));
}

void FreqProxTermsWriter::flush(
    std::map<std::string, std::shared_ptr<TermsHashPerField>> fieldsToFlush,
    std::shared_ptr<lucene::codecs::FieldsConsumer>           consumer,
    lucene::codecs::SegmentWriteState&                        /*state*/,
    std::shared_ptr<lucene::codecs::NormsProducer>            norms) {
  // Collect the FreqProxTermsWriterPerField instances, sorted by field name.
  // The map is already in field-name order (std::map is sorted).
  std::vector<std::shared_ptr<FreqProxTermsWriterPerField>> allFreqProxFields;
  allFreqProxFields.reserve(fieldsToFlush.size());

  for (auto& kv : fieldsToFlush) {
    auto* perField =
        dynamic_cast<FreqProxTermsWriterPerField*>(kv.second.get());
    if (perField == nullptr) continue;
    if (perField->getNumTerms() == 0) continue;
    allFreqProxFields.push_back(
        std::static_pointer_cast<FreqProxTermsWriterPerField>(kv.second));
  }

  if (allFreqProxFields.empty()) return;

  // Build the Fields adapter and hand it to the consumer.
  auto freqProxFields =
      std::make_shared<FreqProxFields>(allFreqProxFields);
  consumer->write(freqProxFields, std::move(norms));

  // Clear accumulated state.
  reset();
}

}  // namespace lucene::index
