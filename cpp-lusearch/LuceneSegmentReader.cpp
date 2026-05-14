#include "LuceneSegmentReader.hpp"

#include "LuceneStoredFields.hpp"
#include "LuceneTerms.hpp"

#include "codecs/blocktree/BlockTreeTermsReader.hpp"
#include "codecs/blocktree/FieldReader.hpp"
#include "codecs/blocktree/SegmentTermsEnum.hpp"
#include "codecs/Codec.hpp"
#include "codecs/FieldInfosFormat.hpp"
#include "codecs/NormsFormat.hpp"
#include "codecs/PostingsFormat.hpp"
#include "codecs/SegmentReadState.hpp"
#include "codecs/StoredFieldsFormat.hpp"
#include "codecs/lucene90/Lucene90NormsProducer.hpp"
#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsReader.hpp"
#include "codecs/lucene95/Lucene95Codec.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInfos.hpp"
#include "index/NumericDocValues.hpp"
#include "index/SegmentCommitInfo.hpp"
#include "index/SegmentInfo.hpp"
#include "store/Directory.hpp"
#include "store/IOContext.hpp"

#include <stdexcept>
#include <memory>
#include <optional>

namespace cpplusearch {

std::shared_ptr<LuceneSegmentReader> LuceneSegmentReader::open(
    std::shared_ptr<lucene::store::Directory> dir,
    std::shared_ptr<lucene::index::SegmentCommitInfo> sci) {

  auto reader = std::shared_ptr<LuceneSegmentReader>(new LuceneSegmentReader());
  reader->dir_ = dir;
  reader->sci_ = sci;

  auto codec = std::make_shared<lucene::codecs::lucene95::Lucene95Codec>();
  auto si = sci->info;
  lucene::store::IOContext ctx{};

  // FieldInfos.
  auto fnmFormat = codec->fieldInfosFormat();
  reader->fieldInfos_ = fnmFormat->read(*dir, *si, /*segmentSuffix=*/"", ctx);

  // SegmentReadState used by norms/stored-fields producers.
  lucene::codecs::SegmentReadState srs{dir, si, reader->fieldInfos_, ctx};

  // Terms: PerFieldPostingsFormat wraps Lucene90 with suffix "Lucene90_0".
  // The suffix determines which file names are opened (.tim/.tip/.tmd/.doc/.pos).
  lucene::codecs::SegmentReadState postingsSrs{dir, si, reader->fieldInfos_, ctx,
                                               /*segmentSuffix=*/"Lucene90_0"};
  auto postingsFormat = codec->postingsFormat();
  auto fieldsProducer = postingsFormat->fieldsProducer(postingsSrs);
  reader->terms_ = std::dynamic_pointer_cast<
      lucene::codecs::blocktree::BlockTreeTermsReader>(fieldsProducer);
  if (!reader->terms_) {
    throw std::runtime_error(
        "LuceneSegmentReader: PostingsFormat returned non-BlockTreeTermsReader");
  }

  // Norms (may be null if the segment has no norms-bearing field).
  auto normsFormat = codec->normsFormat();
  reader->norms_ = std::dynamic_pointer_cast<
      lucene::codecs::lucene90::Lucene90NormsProducer>(normsFormat->normsProducer(srs));

  // Stored fields.
  auto sfFormat = codec->storedFieldsFormat();
  reader->stored_ = std::dynamic_pointer_cast<
      lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsReader>(
          sfFormat->fieldsReader(*dir, *si, *reader->fieldInfos_, ctx));

  return reader;
}

int LuceneSegmentReader::numDocs() const { return sci_->info->maxDoc(); }
int LuceneSegmentReader::maxDoc()  const { return sci_->info->maxDoc(); }

int64_t LuceneSegmentReader::docFreq(const lucene::Term& term) const {
  if (!term.bytes) return 0;
  auto fr = terms_->getField(term.field);
  if (!fr) return 0;
  auto te = std::dynamic_pointer_cast<lucene::codecs::blocktree::SegmentTermsEnum>(fr->iterator());
  if (!te || !te->seekExact(*term.bytes)) return 0;
  return te->docFreq();
}

int64_t LuceneSegmentReader::totalTermFreq(const lucene::Term& term) const {
  if (!term.bytes) return 0;
  auto fr = terms_->getField(term.field);
  if (!fr) return 0;
  auto te = std::dynamic_pointer_cast<lucene::codecs::blocktree::SegmentTermsEnum>(fr->iterator());
  if (!te || !te->seekExact(*term.bytes)) return 0;
  return te->totalTermFreq();
}

std::shared_ptr<Terms> LuceneSegmentReader::terms(const std::string& field) const {
  auto fr = terms_->getField(field);
  if (!fr) return nullptr;
  return std::make_shared<LuceneTerms>(fr);
}

std::optional<std::string> LuceneSegmentReader::storedField(int docId,
                                                            const std::string& field) const {
  if (!stored_) return std::nullopt;
  CaptureFieldVisitor v(field);
  stored_->visitDocument(docId, v);
  if (!v.found()) return std::nullopt;
  return v.take();
}

uint8_t LuceneSegmentReader::normForDoc(const std::string& field, int docId) const {
  if (!norms_) return 0;
  if (docId < 0 || docId >= maxDoc()) return 0;
  const lucene::index::FieldInfo* fi = fieldInfos_->fieldInfo(field);
  if (!fi || fi->omitsNorms()) return 0;
  auto ndv = norms_->getNorms(*fi);
  if (!ndv) return 0;
  if (!ndv->advanceExact(docId)) return 0;
  return static_cast<uint8_t>(ndv->longValue());
}

}  // namespace cpplusearch
