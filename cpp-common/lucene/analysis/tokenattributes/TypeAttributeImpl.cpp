#include "TypeAttributeImpl.hpp"

#include <stdexcept>
#include <memory>

namespace lucene::analysis::tokenattributes {

TypeAttributeImpl::TypeAttributeImpl()
    : type_(TypeAttribute::DEFAULT_TYPE) {}

TypeAttributeImpl::TypeAttributeImpl(const std::string& type)
    : type_(type) {}

void TypeAttributeImpl::clear() {
  type_ = TypeAttribute::DEFAULT_TYPE;
}

void TypeAttributeImpl::copyTo(lucene::util::AttributeImpl& target) const {
  TypeAttribute* t = dynamic_cast<TypeAttribute*>(&target);
  if (t == nullptr) {
    throw std::invalid_argument(
        "TypeAttributeImpl::copyTo: target is not a TypeAttribute");
  }
  t->setType(type_);
}

std::shared_ptr<lucene::util::AttributeImpl>
TypeAttributeImpl::clone() const {
  auto copy = std::make_shared<TypeAttributeImpl>(type_);
  return copy;
}

void TypeAttributeImpl::reflectWith(
    lucene::util::AttributeReflector& reflector) const {
  reflector.reflect(typeid(TypeAttribute), "type", type_);
}

const std::vector<std::type_index>&
TypeAttributeImpl::implementedInterfaces() const {
  static const std::vector<std::type_index> kInterfaces = {
      std::type_index(typeid(TypeAttribute))};
  return kInterfaces;
}

}  // namespace lucene::analysis::tokenattributes
