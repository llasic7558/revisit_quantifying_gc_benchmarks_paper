#include "TermsHash.hpp"
#include <memory>
#include <utility>

namespace lucene::index {

TermsHash::TermsHash(std::shared_ptr<lucene::util::Counter> bytesUsed,
                     std::shared_ptr<lucene::util::ByteBlockPool> termBytePool,
                     std::shared_ptr<TermsHash> nextTermsHash)
    : nextTermsHash_(std::move(nextTermsHash)),
      bytesUsed_(std::move(bytesUsed)) {
  // Create a dedicated posting-bytes pool (not shared with the term-text pool).
  bytePool_ = std::make_shared<lucene::util::ByteBlockPool>(
      std::make_shared<lucene::util::ByteBlockPool::DirectAllocator>());

  // Create an int pool for stream addresses.
  intPool_ = std::make_shared<lucene::util::IntBlockPool>(
      std::make_shared<lucene::util::IntBlockPool::DirectAllocator>());

  if (termBytePool) {
    // Primary: use the supplied term byte pool; also share it with the secondary.
    termBytePool_ = termBytePool;
    if (nextTermsHash_) {
      // Share this pool with the secondary so term-vector hashing can reuse
      // already-interned term bytes.
      nextTermsHash_->termBytePool_ = termBytePool_;
    }
  } else {
    // No shared pool supplied — use the byte pool as the term pool too
    // (common for stand-alone use or when there is no secondary).
    termBytePool_ = bytePool_;
    if (nextTermsHash_) {
      nextTermsHash_->termBytePool_ = termBytePool_;
    }
  }
}

void TermsHash::abort() {
  try {
    reset();
  } catch (...) {
    // best-effort; propagate to secondary regardless
  }
  if (nextTermsHash_) {
    nextTermsHash_->abort();
  }
}

void TermsHash::reset() {
  // Drop all allocated blocks without reusing them.
  intPool_->reset(false, false);
  bytePool_->reset(false, false);
}

void TermsHash::startDocument() {
  if (nextTermsHash_) {
    nextTermsHash_->startDocument();
  }
}

void TermsHash::finishDocument(int32_t docID) {
  if (nextTermsHash_) {
    nextTermsHash_->finishDocument(docID);
  }
}

}  // namespace lucene::index
