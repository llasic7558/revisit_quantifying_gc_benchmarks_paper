#include "OffsetAttributeImpl.hpp"

#include <stdexcept>
#include <string>
#include <memory>

namespace lucene::analysis::tokenattributes {

void OffsetAttributeImpl::setOffset(int32_t startOffset, int32_t endOffset) {
  if (startOffset < 0 || endOffset < startOffset) {
    throw std::invalid_argument(
        "startOffset must be non-negative, and endOffset must be >= startOffset; got "
        "startOffset=" +
        std::to_string(startOffset) +
        ",endOffset=" +
        std::to_string(endOffset));
  }
  startOffset_ = startOffset;
  endOffset_ = endOffset;
}

void OffsetAttributeImpl::clear() {
  startOffset_ = 0;
  endOffset_ = 0;
}

void OffsetAttributeImpl::copyTo(lucene::util::AttributeImpl& target) const {
  OffsetAttribute* t = dynamic_cast<OffsetAttribute*>(&target);
  if (t == nullptr) {
    throw std::invalid_argument(
        "OffsetAttributeImpl::copyTo: target is not an OffsetAttribute");
  }
  t->setOffset(startOffset_, endOffset_);
}

std::shared_ptr<lucene::util::AttributeImpl>
OffsetAttributeImpl::clone() const {
  auto copy = std::make_shared<OffsetAttributeImpl>();
  copy->startOffset_ = startOffset_;
  copy->endOffset_ = endOffset_;
  return copy;
}

void OffsetAttributeImpl::reflectWith(
    lucene::util::AttributeReflector& reflector) const {
  reflector.reflect(typeid(OffsetAttribute), "startOffset",
                    std::to_string(startOffset_));
  reflector.reflect(typeid(OffsetAttribute), "endOffset",
                    std::to_string(endOffset_));
}

const std::vector<std::type_index>&
OffsetAttributeImpl::implementedInterfaces() const {
  static const std::vector<std::type_index> kInterfaces = {
      std::type_index(typeid(OffsetAttribute))};
  return kInterfaces;
}

}  // namespace lucene::analysis::tokenattributes
