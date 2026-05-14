#include "PositionIncrementAttributeImpl.hpp"

#include <stdexcept>
#include <string>
#include <memory>

namespace lucene::analysis::tokenattributes {

void PositionIncrementAttributeImpl::setPositionIncrement(
    int32_t positionIncrement) {
  if (positionIncrement < 0) {
    throw std::invalid_argument(
        "Position increment must be zero or greater; got " +
        std::to_string(positionIncrement));
  }
  positionIncrement_ = positionIncrement;
}

void PositionIncrementAttributeImpl::clear() {
  positionIncrement_ = 1;
}

void PositionIncrementAttributeImpl::end() {
  positionIncrement_ = 0;
}

void PositionIncrementAttributeImpl::copyTo(
    lucene::util::AttributeImpl& target) const {
  PositionIncrementAttribute* t =
      dynamic_cast<PositionIncrementAttribute*>(&target);
  if (t == nullptr) {
    throw std::invalid_argument(
        "PositionIncrementAttributeImpl::copyTo: target is not a "
        "PositionIncrementAttribute");
  }
  t->setPositionIncrement(positionIncrement_);
}

std::shared_ptr<lucene::util::AttributeImpl>
PositionIncrementAttributeImpl::clone() const {
  auto copy = std::make_shared<PositionIncrementAttributeImpl>();
  copy->positionIncrement_ = positionIncrement_;
  return copy;
}

void PositionIncrementAttributeImpl::reflectWith(
    lucene::util::AttributeReflector& reflector) const {
  reflector.reflect(typeid(PositionIncrementAttribute), "positionIncrement",
                    std::to_string(positionIncrement_));
}

const std::vector<std::type_index>&
PositionIncrementAttributeImpl::implementedInterfaces() const {
  static const std::vector<std::type_index> kInterfaces = {
      std::type_index(typeid(PositionIncrementAttribute))};
  return kInterfaces;
}

}  // namespace lucene::analysis::tokenattributes
