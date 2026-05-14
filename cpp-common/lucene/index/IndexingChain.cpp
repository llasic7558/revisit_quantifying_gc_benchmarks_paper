// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.IndexingChain.
//
// Phase 5 Task 13.
// Phase 5 simplifications:
//   - No deletes / BufferedUpdates.
//   - No DocValues outside norms (throw std::runtime_error if reached).
//   - No PointsField (throw std::runtime_error if reached).
//   - No term vectors (nextTermsHash_ is null).
//   - No sorting / Sorter.DocMap.
//   - Single-threaded.

#include "IndexingChain.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <functional>
#include <utility>

#include "FieldInfo.hpp"
#include "FieldInfos.hpp"
#include "FieldInvertState.hpp"
#include "FreqProxTermsWriter.hpp"
#include "FreqProxTermsWriterPerField.hpp"
#include "IndexableField.hpp"
#include "LiveIndexWriterConfig.hpp"
#include "NormValuesWriter.hpp"
#include "SegmentInfo.hpp"
#include "StoredFieldsConsumer.hpp"
#include "TermsHashPerField.hpp"

#include "../BytesRef.hpp"
#include "../analysis/Analyzer.hpp"
#include "../analysis/TokenStream.hpp"
#include "../analysis/tokenattributes/CharTermAttribute.hpp"
#include "../analysis/tokenattributes/OffsetAttribute.hpp"
#include "../analysis/tokenattributes/PositionIncrementAttribute.hpp"
#include "../SmallFloat.hpp"
#include "../codecs/NormsConsumer.hpp"
#include "../codecs/SegmentWriteState.hpp"
#include "../codecs/blocktree/Lucene90BlockTreeTermsWriter.hpp"
#include "../codecs/lucene90/Lucene90PostingsWriter.hpp"
#include "../codecs/lucene90/Lucene90NormsConsumer.hpp"
#include "../codecs/lucene94/Lucene94FieldInfosFormat.hpp"
#include "../document/Document.hpp"
#include "../store/Directory.hpp"
#include "../store/IOContext.hpp"
#include "../util/ByteBlockPool.hpp"
#include "../util/Counter.hpp"

namespace lucene::index {

// =============================================================================
// Construction
// =============================================================================

IndexingChain::IndexingChain(
    int32_t indexCreatedVersionMajor,
    std::shared_ptr<SegmentInfo> segmentInfo,
    std::shared_ptr<lucene::store::Directory> directory,
    std::shared_ptr<FieldInfos::Builder> fieldInfosBuilder,
    std::shared_ptr<LiveIndexWriterConfig> indexWriterConfig)
    : indexCreatedVersionMajor_(indexCreatedVersionMajor),
      segmentInfo_(std::move(segmentInfo)),
      directory_(std::move(directory)),
      fieldInfosBuilder_(std::move(fieldInfosBuilder)),
      config_(std::move(indexWriterConfig)) {

  // Shared RAM counter — used for ByteBlockPool accounting.
  bytesUsed_ = lucene::util::Counter::newCounter();

  // Term-text byte pool (shared with FreqProxTermsWriter via constructor arg).
  // Phase 5: use DirectAllocator (no tracking needed; bytesUsed_ is updated
  // separately by FreqProxPostingsArray and TermsHashPerField).
  termBytePool_ = std::make_shared<lucene::util::ByteBlockPool>(
      std::make_shared<lucene::util::ByteBlockPool::DirectAllocator>());

  // FreqProxTermsWriter — writes postings.
  // null termVectors (Phase 5: no term vectors).
  freqProxTermsWriter_ = std::make_shared<FreqProxTermsWriter>(
      bytesUsed_, termBytePool_, /*termVectors=*/nullptr);

  // Stored-fields consumer — writes .fdt/.fdx/.fdm.
  storedFieldsConsumer_ = std::make_unique<StoredFieldsConsumer>(
      *directory_, *segmentInfo_, lucene::store::IOContext::DEFAULT_CTX());

  // Hash table initialised to size 2 (1-based mask).
  fieldHash_.resize(2, nullptr);
  hashMask_ = 1;
}

IndexingChain::~IndexingChain() = default;

// =============================================================================
// processDocument — main entry point per document
// =============================================================================

void IndexingChain::processDocument(int32_t docID,
                                    const lucene::document::Document& document) {
  int64_t fieldGen = nextFieldGen_++;
  maxDocSeen_ = docID + 1;  // track maxDoc

  // Per-document scratch
  docFields_.clear();

  // Phase 1: map each field to its PerField, updating field gen and resetting
  // per-doc state on first encounter.
  for (const auto& fieldPtr : document) {
    IndexableField& field = *fieldPtr;  // non-const: tokenStream() is non-const
    PerField* pf = getOrAddPerField(field.name());

    if (pf->fieldGen != fieldGen) {
      // First time this field appears in this document
      pf->fieldGen = fieldGen;
      pf->reset();
    }
    docFields_.push_back(pf);

    // Initialise FieldInfo on first encounter in this segment.
    // Note: we use the first occurrence of the field to infer IndexOptions etc.
    // Later occurrences of the same field must have the same schema (not enforced in Phase 5).
    if (pf->fieldInfo == nullptr) {
      initializeFieldInfo(*pf, field);
    }
  }

  // Phase 2: startDocument for TermsHash and StoredFieldsConsumer
  freqProxTermsWriter_->startDocument();
  storedFieldsConsumer_->startDocument(docID);

  // Phase 3: index each field.
  // Java tracks "fields seen indexed for the first time this doc" (indexedFieldCount).
  // We use a separate generation counter to detect first-time indexed fields.
  int32_t fieldIdx = 0;
  // indexedFields: unique PerFields that were seen indexed at least once this doc.
  // We use a marker: PerField::first starts true; processField sets it to false
  // after the first invert call.  We collect fields whose first-invert flag
  // was just cleared (i.e., returned indexedField == true from processField).
  std::vector<PerField*> indexedFields;

  for (const auto& fieldPtr : document) {
    IndexableField& field = *fieldPtr;  // non-const: tokenStream() is non-const
    PerField* pf = docFields_[fieldIdx++];

    bool wasFirst = processField(docID, field, *pf);
    if (wasFirst && pf->invertState != nullptr) {
      // This is the first indexed occurrence of this field in this document.
      indexedFields.push_back(pf);
    }
  }

  // Phase 4: finish each indexed field (write norm)
  for (PerField* pf : indexedFields) {
    pf->finish(docID, *this);
  }

  // Phase 5: finish stored fields and terms hash
  storedFieldsConsumer_->finishDocument();
  freqProxTermsWriter_->finishDocument(docID);
}

// =============================================================================
// initializeFieldInfo — called once per field per segment
// =============================================================================

void IndexingChain::initializeFieldInfo(PerField& pf,
                                        IndexableField& field) {
  const IndexableFieldType& ft = field.fieldType();

  // Phase 5: DocValues outside NONE not supported
  if (ft.docValuesType() != DocValuesType::NONE) {
    throw std::runtime_error(
        "DocValues not supported in Phase 5 (field: " + pf.fieldName + ")");
  }

  // Phase 5: Points not supported
  // (IndexableFieldType has no pointDimensionCount in our port — no-op)

  // Get or create FieldInfo
  FieldInfo* fi = fieldInfosBuilder_->getOrAdd(
      pf.fieldName,
      ft.indexOptions(),
      ft.storeTermVectors(),
      ft.omitNorms(),
      /*storePayloads=*/false,
      ft.docValuesType(),
      /*pointDimensionCount=*/0,
      /*pointIndexDimensionCount=*/0,
      /*pointNumBytes=*/0,
      /*vectorDimension=*/0);

  pf.fieldInfo = fi;

  // Set up inversion state if the field is indexed
  if (fi->getIndexOptions() != IndexOptions::NONE) {
    pf.invertState = std::make_unique<FieldInvertState>(
        fi->getName(), fi->getIndexOptions());

    // Wire up the per-field terms hash
    pf.termsHashPerField =
        freqProxTermsWriter_->addField(*pf.invertState, *fi);

    // Create norms writer if the field doesn't omit norms
    if (!fi->omitsNorms()) {
      pf.norms = std::make_unique<NormValuesWriter>(*fi, bytesUsed_);
    }
  }
}

// =============================================================================
// processField — index one field occurrence within a document
// =============================================================================

bool IndexingChain::processField(int32_t docID,
                                 IndexableField& field,
                                 PerField& pf) {
  const IndexableFieldType& ft = field.fieldType();
  bool indexedField = false;

  // --- Indexed fields: run the token loop ---
  if (ft.indexOptions() != IndexOptions::NONE) {
    bool isFirst = pf.first;
    if (isFirst) {
      // First occurrence in this document
      pf.invertState->reset();
      pf.first = false;
      indexedField = true;
    }
    invertTokenStream(docID, field, pf, isFirst);
  }

  // --- Stored fields ---
  if (ft.stored()) {
    storedFieldsConsumer_->writeField(*pf.fieldInfo, field);
  }

  // DocValues — Phase 5: only NONE supported (already validated in initializeFieldInfo)
  // Points — Phase 5: not supported
  // Vectors — Phase 5: not supported

  return indexedField;
}

// =============================================================================
// invertTokenStream — the token loop (mirrors Java PerField.invertTokenStream)
// =============================================================================

void IndexingChain::invertTokenStream(int32_t docID,
                                      IndexableField& field,
                                      PerField& pf,
                                      bool first) {
  // Only proceed if analyzer is available and field is tokenized
  lucene::analysis::Analyzer* analyzer = config_->getAnalyzer().get();
  const IndexableFieldType& ft = field.fieldType();
  const bool analyzed = ft.tokenized() && (analyzer != nullptr);

  // Obtain token stream.
  // Phase 5: two paths:
  //   (a) tokenized + analyzer present → ask analyzer for a token stream on the string value
  //   (b) otherwise → call field.tokenStream() which handles the not-tokenized (single-term) case
  std::shared_ptr<lucene::analysis::TokenStream> stream;

  if (analyzed) {
    // Tokenized field with an analyzer: ask the analyzer directly
    const std::string* sv = field.stringValue();
    if (sv != nullptr) {
      stream = analyzer->tokenStream(pf.fieldInfo->getName(), *sv);
    }
  }

  if (!stream) {
    // Fall back to field.tokenStream(). This handles:
    //   - StringField: not-tokenized, produces a single-term stream
    //   - Fields without an analyzer that provide their own stream
    if (analyzer == nullptr) {
      // Phase 5: no analyzer; field must produce stream from its own value.
      // If it can't, skip (nothing to invert).
      const std::string* sv = field.stringValue();
      if (sv == nullptr) return;
      throw std::runtime_error(
          "IndexingChain: no analyzer for indexed field '" + pf.fieldName + "'");
    }
    stream = field.tokenStream(*analyzer,
                               /*reuse=*/std::shared_ptr<lucene::analysis::TokenStream>());
  }

  if (!stream) {
    // Nothing to invert
    return;
  }

  // Run the token loop
  FieldInvertState& state = *pf.invertState;
  if (first) {
    state.reset();
  }

  stream->reset();

  // Obtain attribute handles before the loop (fast path: no per-token lookup).
  auto termAttr = stream->getAttribute<lucene::analysis::tokenattributes::CharTermAttribute>();
  auto posIncrAttr = stream->getAttribute<lucene::analysis::tokenattributes::PositionIncrementAttribute>();
  auto offsetAttr = stream->getAttribute<lucene::analysis::tokenattributes::OffsetAttribute>();

  while (stream->incrementToken()) {
    int32_t posIncr = posIncrAttr ? posIncrAttr->getPositionIncrement() : 1;
    state.position += posIncr;
    if (posIncr == 0) {
      state.numOverlap++;
    }
    state.lastPosition = state.position;

    int32_t startOffset = offsetAttr
        ? (state.offset + offsetAttr->startOffset())
        : state.offset;
    int32_t endOffset = offsetAttr
        ? (state.offset + offsetAttr->endOffset())
        : state.offset;
    state.lastStartOffset = startOffset;
    (void)endOffset;  // not stored in Phase 5 FieldInvertState

    state.length++;  // increment token count (mirrors Java's termFreqAttribute.getTermFrequency())

    // Add the term to the posting lists.
    if (termAttr) {
      // Build BytesRef from the term buffer contents.
      std::string termText(termAttr->buffer(), static_cast<size_t>(termAttr->length()));
      lucene::BytesRef termBytes(termText);
      pf.termsHashPerField->add(termBytes, docID);
    }
  }

  // end() — call end() then close() per new API contract
  stream->end();
  stream->close();

  // Phase 5: Analyzer does not expose getPositionIncrementGap / getOffsetGap.
  // In Java BM25 scoring, the gap is 0 by default (for WhitespaceAnalyzer).
  // No adjustment needed.
}

// =============================================================================
// PerField::finish — compute and store norm for the current document
// =============================================================================

void IndexingChain::PerField::finish(int32_t docID, IndexingChain& /*chain*/) {
  if (fieldInfo == nullptr || invertState == nullptr) return;
  if (!fieldInfo->omitsNorms() && norms != nullptr) {
    // Java BM25Similarity.computeNorm: SmallFloat.intToByte4(length).
    // The previous code path encoded 1/sqrt(length) via a homegrown
    // floatToByte315 that zeroed out for length>~10, producing CheckIndex
    // failures ("Document N has terms but norm 0"). The actual Lucene 9.x
    // BM25 encoding is just the term-count compressed via intToByte4.
    int32_t length = invertState->length;
    int64_t normValue =
        static_cast<int64_t>(lucene::SmallFloat::intToByte4(length));
    norms->addValue(docID, normValue);
  }
  termsHashPerField->finish();
}

// =============================================================================
// writeNorms — write norms for all indexed fields
// =============================================================================

void IndexingChain::writeNorms(lucene::codecs::SegmentWriteState& state) {
  // Check if any field has norms
  bool hasNorms = false;
  for (const auto& pfPtr : allFields_) {
    if (pfPtr->norms != nullptr) { hasNorms = true; break; }
  }
  if (!hasNorms) return;

  // Open the norms consumer
  lucene::codecs::lucene90::Lucene90NormsConsumer normsConsumer(
      state,
      "Lucene90NormsData",
      "nvd",
      "Lucene90NormsMetadata",
      "nvm");

  // Write norms for every field that has them (in field-number order)
  // state.fieldInfos is the final FieldInfos built during flush
  for (const FieldInfo* fi : *state.fieldInfos) {
    if (!fi->omitsNorms() && fi->getIndexOptions() != IndexOptions::NONE) {
      PerField* pf = getPerField(fi->getName());
      if (pf != nullptr && pf->norms != nullptr) {
        pf->norms->finish(state.segmentInfo->maxDoc());
        pf->norms->flush(state, normsConsumer);
      }
    }
  }

  normsConsumer.close();
}

// =============================================================================
// flush — write all segment files
// =============================================================================

void IndexingChain::flush(lucene::codecs::SegmentWriteState& state) {
  // 1. Stored fields (.fdt/.fdx/.fdm)
  storedFieldsConsumer_->finish(state.segmentInfo->maxDoc());
  storedFieldsConsumer_->flush(state);

  // 2. Norms (.nvd/.nvm) — must be written before postings so the normsProducer
  //    is available for the terms flush (Java opens normsProducer in flush()).
  //    In Phase 5 we do not open a NormsProducer for the postings writer;
  //    FreqProxTermsWriter::flush() accepts a null norms arg.
  writeNorms(state);

  // 3. Postings (.tim/.tip/.doc/.pos/.pay + .tmd)
  //    Build fieldsToFlush map from all PerFields that have invert state.
  std::map<std::string, std::shared_ptr<TermsHashPerField>> fieldsToFlush;
  for (const auto& pfPtr : allFields_) {
    if (pfPtr->invertState != nullptr && pfPtr->termsHashPerField != nullptr) {
      fieldsToFlush[pfPtr->fieldInfo->getName()] = pfPtr->termsHashPerField;
      // Java's PerFieldPostingsFormat.FieldsConsumer.write() stamps each
      // indexed field with these attributes so the reader can dispatch to
      // the right per-field codec. Without them, Java's PerFieldPostingsFormat
      // returns null for the field and CheckIndex reports "0 terms".
      pfPtr->fieldInfo->putAttribute("PerFieldPostingsFormat.format", "Lucene90");
      pfPtr->fieldInfo->putAttribute("PerFieldPostingsFormat.suffix", "0");
    }
  }

  if (!fieldsToFlush.empty()) {
    // Build FieldsConsumer directly (no abstract PostingsFormat::fieldsConsumer
    // in the Phase 5 C++ port).  Use "Lucene90_0" suffix to match Lucene95Codec.
    lucene::codecs::SegmentWriteState postingsState(
        state.directory, state.segmentInfo, state.fieldInfos,
        state.context, "Lucene90_0");

    auto postingsWriter =
        std::make_shared<lucene::codecs::lucene90::Lucene90PostingsWriter>(
            postingsState);

    auto termsWriter = std::make_shared<
        lucene::codecs::blocktree::Lucene90BlockTreeTermsWriter>(
        postingsState, postingsWriter,
        lucene::codecs::blocktree::Lucene90BlockTreeTermsWriter::DEFAULT_MIN_BLOCK_SIZE,
        lucene::codecs::blocktree::Lucene90BlockTreeTermsWriter::DEFAULT_MAX_BLOCK_SIZE);

    freqProxTermsWriter_->flush(fieldsToFlush, termsWriter, postingsState,
                                /*norms=*/nullptr);
    termsWriter->close();
  }

  // 4. Field infos (.fnm)
  lucene::codecs::lucene94::Lucene94FieldInfosFormat fieldInfosFormat;
  FieldInfos finalFieldInfos = fieldInfosBuilder_->finish();
  fieldInfosFormat.write(*state.directory, *state.segmentInfo,
                         state.segmentSuffix, finalFieldInfos,
                         state.context);
}

// =============================================================================
// getTermsHashPerFieldForTesting — test-only accessor
// =============================================================================

std::shared_ptr<TermsHashPerField>
IndexingChain::getTermsHashPerFieldForTesting(const std::string& fieldName) const {
  PerField* pf = getPerField(fieldName);
  if (pf == nullptr) return nullptr;
  return pf->termsHashPerField;
}

// =============================================================================
// abort
// =============================================================================

void IndexingChain::abort() {
  freqProxTermsWriter_->abort();
  storedFieldsConsumer_->abort();
  // Clear all per-field state
  for (auto& fp : fieldHash_) fp = nullptr;
  allFields_.clear();
}

// =============================================================================
// getOrAddPerField
// =============================================================================

IndexingChain::PerField* IndexingChain::getOrAddPerField(
    const std::string& name) {
  const int32_t hashPos =
      static_cast<int32_t>(std::hash<std::string>{}(name)) & hashMask_;

  PerField* pf = fieldHash_[hashPos];
  while (pf != nullptr && pf->fieldName != name) {
    pf = pf->next;
  }
  if (pf != nullptr) return pf;

  // First time we see this field in this segment: allocate a new PerField.
  auto newPF = std::make_unique<PerField>(name, indexCreatedVersionMajor_);
  pf = newPF.get();
  allFields_.push_back(std::move(newPF));

  pf->next = fieldHash_[hashPos];
  fieldHash_[hashPos] = pf;
  totalFieldCount_++;

  // Rehash at 50% load factor
  if (totalFieldCount_ >= static_cast<int32_t>(fieldHash_.size()) / 2) {
    rehash();
  }

  return pf;
}

// =============================================================================
// getPerField (read-only lookup)
// =============================================================================

IndexingChain::PerField* IndexingChain::getPerField(
    const std::string& name) const {
  const int32_t hashPos =
      static_cast<int32_t>(std::hash<std::string>{}(name)) & hashMask_;
  PerField* pf = fieldHash_[hashPos];
  while (pf != nullptr && pf->fieldName != name) {
    pf = pf->next;
  }
  return pf;
}

// =============================================================================
// rehash — double the hash table
// =============================================================================

void IndexingChain::rehash() {
  int32_t newSize = static_cast<int32_t>(fieldHash_.size()) * 2;
  int32_t newMask = newSize - 1;
  std::vector<PerField*> newHash(newSize, nullptr);

  for (PerField* fp : fieldHash_) {
    while (fp != nullptr) {
      PerField* next = fp->next;
      int32_t pos =
          static_cast<int32_t>(std::hash<std::string>{}(fp->fieldName)) & newMask;
      fp->next = newHash[pos];
      newHash[pos] = fp;
      fp = next;
    }
  }

  fieldHash_ = std::move(newHash);
  hashMask_ = newMask;
}

}  // namespace lucene::index
