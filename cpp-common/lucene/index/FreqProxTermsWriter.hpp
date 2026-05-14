#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "FieldInfo.hpp"
#include "FieldInvertState.hpp"
#include "TermsHash.hpp"
#include "TermsHashPerField.hpp"
#include "../codecs/FieldsConsumer.hpp"
#include "../codecs/NormsProducer.hpp"
#include "../codecs/SegmentWriteState.hpp"
#include "../util/ByteBlockPool.hpp"
#include "../util/Counter.hpp"

namespace lucene::index {

/**
 * Concrete TermsHash that creates FreqProxTermsWriterPerField children and
 * orchestrates flushing via FreqProxFields → FieldsConsumer.
 *
 * Phase 5 Task 9: flush() is now fully wired up.
 *
 * Mirrors org.apache.lucene.index.FreqProxTermsWriter (Lucene 9.7.0).
 */
class FreqProxTermsWriter : public TermsHash {
 public:
  /**
   * @param bytesUsed    shared RAM counter (may be null for tests)
   * @param termBytePool shared term-text pool; if null a fresh one is created
   * @param termVectors  chained secondary TermsHash for term vectors; null in Phase 5
   */
  FreqProxTermsWriter(std::shared_ptr<lucene::util::Counter>        bytesUsed,
                      std::shared_ptr<lucene::util::ByteBlockPool>  termBytePool,
                      std::shared_ptr<TermsHash>                    termVectors);

  // -----------------------------------------------------------------------
  // TermsHash abstract interface
  // -----------------------------------------------------------------------

  /**
   * Create a FreqProxTermsWriterPerField for the given field.
   * If a secondary nextTermsHash is present, also creates its per-field child
   * and chains it to the returned object.
   */
  std::shared_ptr<TermsHashPerField> addField(
      FieldInvertState& invertState, FieldInfo& fieldInfo) override;

  /**
   * Flush all accumulated postings through the FieldsConsumer.
   * Filters fieldsToFlush to FreqProxTermsWriterPerField instances, sorts by
   * field name, builds a FreqProxFields, and calls consumer->write().
   * After write, calls reset() to clear pools.
   *
   * @param fieldsToFlush   map from field name → TermsHashPerField (may include
   *                        non-FreqProx per-fields; those are skipped)
   * @param consumer        the codec consumer that accepts the Fields
   * @param state           segment write state (passed through to consumer)
   * @param norms           norms producer (passed through to consumer)
   */
  void flush(std::map<std::string, std::shared_ptr<TermsHashPerField>> fieldsToFlush,
             std::shared_ptr<lucene::codecs::FieldsConsumer>           consumer,
             lucene::codecs::SegmentWriteState&                        state,
             std::shared_ptr<lucene::codecs::NormsProducer>            norms);
};

}  // namespace lucene::index
