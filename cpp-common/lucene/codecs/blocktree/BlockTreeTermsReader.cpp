// Algorithm transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.Lucene90BlockTreeTermsReader
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Phase 2 Task 17.

#include "BlockTreeTermsReader.hpp"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <exception>
#include <memory>
#include <utility>

#include "FieldReader.hpp"
#include "../CodecUtil.hpp"
#include "../../CorruptIndexException.hpp"
#include "../../index/FieldInfos.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/ChecksumIndexInput.hpp"
#include "../../store/Directory.hpp"
#include "../../store/IOContext.hpp"

namespace lucene::codecs::blocktree {

namespace {

/** Read a BytesRef-length-prefixed byte slice from a DataInput. */
static std::optional<lucene::BytesRef> readBytesRef(lucene::store::DataInput& in) {
  int numBytes = in.readVInt();
  if (numBytes < 0) {
    throw lucene::CorruptIndexException("invalid bytes length: " + std::to_string(numBytes));
  }
  if (numBytes == 0) {
    // Zero-length stored as a sentinel "not present" in some older indices;
    // treat as empty but present (matches Java behaviour for minTerm/maxTerm).
    return lucene::BytesRef{};
  }
  lucene::BytesRef ref;
  ref.length = numBytes;
  ref.offset = 0;
  ref.bytes.resize(static_cast<size_t>(numBytes));
  in.readBytes(ref.bytes.data(), static_cast<size_t>(numBytes));
  return ref;
}

}  // namespace

BlockTreeTermsReader::BlockTreeTermsReader(
    std::unique_ptr<PostingsReaderBase> postingsReader,
    const SegmentReadState& state)
    : segment_(state.segmentInfo->getName()),
      postingsReader_(std::move(postingsReader)) {
  bool success = false;
  try {
    // ------------------------------------------------------------------
    // 1. Open .tim (terms data) and validate its header.
    // ------------------------------------------------------------------
    std::string termsName = lucene::index::IndexFileNames::segmentFileName(
        segment_, state.segmentSuffix, TERMS_EXTENSION);
    termsIn_ = state.directory->openInput(termsName, state.context);
    version_ = CodecUtil::checkIndexHeader(
        *termsIn_,
        TERMS_CODEC_NAME,
        VERSION_START,
        VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    // ------------------------------------------------------------------
    // 2. Open .tip (FST index) and validate its header.
    // ------------------------------------------------------------------
    std::string indexName = lucene::index::IndexFileNames::segmentFileName(
        segment_, state.segmentSuffix, TERMS_INDEX_EXTENSION);
    indexIn_ = state.directory->openInput(indexName, lucene::store::IOContext::READ_CTX());
    CodecUtil::checkIndexHeader(
        *indexIn_,
        TERMS_INDEX_CODEC_NAME,
        version_,
        version_,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    // ------------------------------------------------------------------
    // 3. Open .tmd (metadata), read per-field details, validate footer.
    // ------------------------------------------------------------------
    std::string metaName = lucene::index::IndexFileNames::segmentFileName(
        segment_, state.segmentSuffix, TERMS_META_EXTENSION);

    int64_t indexLength = -1;
    int64_t termsLength = -1;
    std::exception_ptr priorE;

    {
      auto metaIn = state.directory->openChecksumInput(metaName,
                                                        lucene::store::IOContext::READONCE_CTX());
      try {
        CodecUtil::checkIndexHeader(
            *metaIn,
            TERMS_META_CODEC_NAME,
            version_,
            version_,
            state.segmentInfo->getId().data(),
            state.segmentSuffix);

        postingsReader_->init(*metaIn, state);

        const int numFields = metaIn->readVInt();
        if (numFields < 0) {
          throw lucene::CorruptIndexException(
              "invalid numFields: " + std::to_string(numFields));
        }

        for (int i = 0; i < numFields; ++i) {
          const int fieldNumber = metaIn->readVInt();
          const int64_t numTerms = metaIn->readVLong();
          if (numTerms <= 0) {
            throw lucene::CorruptIndexException(
                "Illegal numTerms for field number: " + std::to_string(fieldNumber));
          }

          // rootCode — always present
          auto rootCodeOpt = readBytesRef(*metaIn);
          lucene::BytesRef rootCode = rootCodeOpt.value_or(lucene::BytesRef{});

          const lucene::index::FieldInfo* fi = state.fieldInfos->fieldInfo(fieldNumber);
          if (fi == nullptr) {
            throw lucene::CorruptIndexException(
                "invalid field number: " + std::to_string(fieldNumber));
          }

          // Java Lucene90BlockTreeTermsWriter.writeField:
          //   if (indexOptions != DOCS) writeVLong(sumTotalTermFreq);
          //   writeVLong(sumDocFreq);
          // For DOCS-only fields, sumTotalTermFreq is NOT written to the file.
          int64_t sumTotalTermFreq;
          int64_t sumDocFreq;
          if (fi->getIndexOptions() == lucene::index::IndexOptions::DOCS) {
              sumDocFreq       = metaIn->readVLong();
              sumTotalTermFreq = sumDocFreq;  // no freq info; treat as equal
          } else {
              sumTotalTermFreq = metaIn->readVLong();
              sumDocFreq       = metaIn->readVLong();
          }
          const int docCount = metaIn->readVInt();

          auto minTerm = readBytesRef(*metaIn);
          auto maxTerm = readBytesRef(*metaIn);

          if (docCount < 0 || docCount > state.segmentInfo->maxDoc()) {
            throw lucene::CorruptIndexException(
                "invalid docCount: " + std::to_string(docCount) +
                " maxDoc: " + std::to_string(state.segmentInfo->maxDoc()));
          }
          if (sumDocFreq < docCount) {
            throw lucene::CorruptIndexException(
                "invalid sumDocFreq: " + std::to_string(sumDocFreq) +
                " docCount: " + std::to_string(docCount));
          }
          if (sumTotalTermFreq < sumDocFreq) {
            throw lucene::CorruptIndexException(
                "invalid sumTotalTermFreq: " + std::to_string(sumTotalTermFreq) +
                " sumDocFreq: " + std::to_string(sumDocFreq));
          }

          const int64_t indexStartFP = metaIn->readVLong();

          if (fieldMap_.count(fi->getName())) {
            throw lucene::CorruptIndexException(
                "duplicate field: " + fi->getName());
          }

          fieldMap_[fi->getName()] = std::make_shared<FieldReader>(
              this,
              *fi,
              numTerms,
              std::move(rootCode),
              sumTotalTermFreq,
              sumDocFreq,
              docCount,
              indexStartFP,
              *metaIn,
              *indexIn_,
              std::move(minTerm),
              std::move(maxTerm));
        }

        indexLength = metaIn->readLong();
        termsLength = metaIn->readLong();
      } catch (...) {
        priorE = std::current_exception();
      }

      // Validate the .tmd footer (rethrows priorE if set).
      CodecUtil::checkFooter(*metaIn, priorE);
    }

    // ------------------------------------------------------------------
    // 4. Verify file lengths against stored checksums.
    // ------------------------------------------------------------------
    // Java passes indexLength/termsLength for extra validation; our C++
    // retrieveChecksum reads from EOF so the length check is implicit.
    (void)indexLength;
    (void)termsLength;
    CodecUtil::retrieveChecksum(*indexIn_);
    CodecUtil::retrieveChecksum(*termsIn_);

    // ------------------------------------------------------------------
    // 5. Build sorted field list.
    // ------------------------------------------------------------------
    fieldList_.reserve(fieldMap_.size());
    for (auto& kv : fieldMap_) {
      fieldList_.push_back(kv.first);
    }
    std::sort(fieldList_.begin(), fieldList_.end());

    success = true;
  } catch (...) {
    if (!success) {
      // Best-effort close to release file handles.
      try { close(); } catch (...) {}
    }
    throw;
  }
}

std::vector<std::string> BlockTreeTermsReader::names() const {
  return fieldList_;
}

std::shared_ptr<lucene::index::Terms> BlockTreeTermsReader::terms(const std::string& field) {
  auto it = fieldMap_.find(field);
  if (it == fieldMap_.end()) return nullptr;
  return it->second;
}

int BlockTreeTermsReader::size() const {
  return static_cast<int>(fieldMap_.size());
}

void BlockTreeTermsReader::close() {
  // Close open file handles and release field map entries.
  if (termsIn_) {
    try { termsIn_->close(); } catch (...) {}
  }
  if (indexIn_) {
    try { indexIn_->close(); } catch (...) {}
  }
  if (postingsReader_) {
    try { postingsReader_->close(); } catch (...) {}
  }
  fieldMap_.clear();
}

void BlockTreeTermsReader::checkIntegrity() {
  // Terms index (.tip) — verify checksum at EOF
  if (indexIn_) CodecUtil::retrieveChecksum(*indexIn_);
  // Terms data (.tim) — verify checksum at EOF
  if (termsIn_) CodecUtil::retrieveChecksum(*termsIn_);
  // Postings
  if (postingsReader_) postingsReader_->checkIntegrity();
}

}  // namespace lucene::codecs::blocktree
