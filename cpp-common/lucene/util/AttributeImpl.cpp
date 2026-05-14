#include "AttributeImpl.hpp"

#include <stdexcept>
#include <typeinfo>
#include <functional>

namespace lucene::util {

void AttributeImpl::reflectWith(AttributeReflector& /* reflector */) const {
  throw std::runtime_error("reflectWith() not implemented");
}

size_t AttributeImpl::hashCode() const {
  return std::hash<const AttributeImpl*>()(this);
}

bool AttributeImpl::equals(const AttributeImpl& other) const {
  return this == &other;
}

}  // namespace lucene::util
