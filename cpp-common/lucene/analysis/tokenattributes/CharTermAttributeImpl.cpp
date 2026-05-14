#include "CharTermAttributeImpl.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <stdexcept>
#include <memory>

namespace lucene::analysis::tokenattributes {

// ---------------------------------------------------------------------------
// Helper: compute oversize capacity (mirrors Lucene's ArrayUtil.oversize).
// Uses a 1/8 overhead rounded to alignment of 1 (bytes).
// ---------------------------------------------------------------------------
static int32_t oversize(int32_t minTargetSize) {
  if (minTargetSize < 0) {
    throw std::invalid_argument("negative array size requested");
  }
  if (minTargetSize == 0) return 0;
  int32_t extra = minTargetSize >> 3;
  if (extra < 3) extra = 3;
  return minTargetSize + extra;
}

CharTermAttributeImpl::CharTermAttributeImpl()
    : termBuffer_(static_cast<size_t>(
          oversize(MIN_BUFFER_SIZE))),
      termLength_(0) {}

// ---------------------------------------------------------------------------
// Private helper
// ---------------------------------------------------------------------------

void CharTermAttributeImpl::growTermBuffer(int32_t newSize) {
  if (static_cast<int32_t>(termBuffer_.size()) < newSize) {
    termBuffer_.resize(static_cast<size_t>(oversize(newSize)));
  }
}

// ---------------------------------------------------------------------------
// CharTermAttribute interface
// ---------------------------------------------------------------------------

void CharTermAttributeImpl::copyBuffer(const char* buffer, int32_t offset,
                                       int32_t length) {
  growTermBuffer(length);
  std::memcpy(termBuffer_.data(), buffer + offset,
               static_cast<size_t>(length));
  termLength_ = length;
}

char* CharTermAttributeImpl::buffer() {
  return termBuffer_.data();
}

const char* CharTermAttributeImpl::buffer() const {
  return termBuffer_.data();
}

char* CharTermAttributeImpl::resizeBuffer(int32_t newSize) {
  if (static_cast<int32_t>(termBuffer_.size()) < newSize) {
    termBuffer_.resize(static_cast<size_t>(oversize(newSize)));
  }
  return termBuffer_.data();
}

int32_t CharTermAttributeImpl::length() const {
  return termLength_;
}

CharTermAttribute& CharTermAttributeImpl::setLength(int32_t length) {
  if (length < 0 || length > static_cast<int32_t>(termBuffer_.size())) {
    throw std::invalid_argument("length out of range");
  }
  termLength_ = length;
  return *this;
}

CharTermAttribute& CharTermAttributeImpl::setEmpty() {
  termLength_ = 0;
  return *this;
}

CharTermAttribute& CharTermAttributeImpl::append(char c) {
  resizeBuffer(termLength_ + 1);
  termBuffer_[static_cast<size_t>(termLength_++)] = c;
  return *this;
}

CharTermAttribute& CharTermAttributeImpl::append(const std::string& s) {
  const int32_t len = static_cast<int32_t>(s.size());
  resizeBuffer(termLength_ + len);
  std::memcpy(termBuffer_.data() + termLength_, s.data(),
               static_cast<size_t>(len));
  termLength_ += len;
  return *this;
}

std::string CharTermAttributeImpl::toString() const {
  return std::string(termBuffer_.data(),
                     static_cast<size_t>(termLength_));
}

// ---------------------------------------------------------------------------
// AttributeImpl interface
// ---------------------------------------------------------------------------

void CharTermAttributeImpl::clear() {
  termLength_ = 0;
}

void CharTermAttributeImpl::copyTo(lucene::util::AttributeImpl& target) const {
  CharTermAttribute* t = dynamic_cast<CharTermAttribute*>(&target);
  if (t == nullptr) {
    throw std::invalid_argument(
        "CharTermAttributeImpl::copyTo: target is not a CharTermAttribute");
  }
  t->copyBuffer(termBuffer_.data(), 0, termLength_);
}

std::shared_ptr<lucene::util::AttributeImpl>
CharTermAttributeImpl::clone() const {
  auto copy = std::make_shared<CharTermAttributeImpl>();
  copy->termBuffer_ = std::vector<char>(termBuffer_.begin(),
                                        termBuffer_.begin() + termLength_);
  copy->termLength_ = termLength_;
  return copy;
}

void CharTermAttributeImpl::reflectWith(
    lucene::util::AttributeReflector& reflector) const {
  reflector.reflect(typeid(CharTermAttribute), "term", toString());
}

const std::vector<std::type_index>&
CharTermAttributeImpl::implementedInterfaces() const {
  static const std::vector<std::type_index> kInterfaces = {
      std::type_index(typeid(CharTermAttribute))};
  return kInterfaces;
}

}  // namespace lucene::analysis::tokenattributes
