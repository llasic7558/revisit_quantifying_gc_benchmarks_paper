#include "AttributeSource.hpp"

#include <stdexcept>
#include <memory>
#include <utility>

namespace lucene::util {

// ---------------------------------------------------------------------------
// Constructors
// ---------------------------------------------------------------------------

AttributeSource::AttributeSource()
    : attributes_(
          std::make_shared<std::unordered_map<std::type_index,
                                              std::shared_ptr<AttributeImpl>>>()),
      attributeImpls_(
          std::make_shared<std::vector<std::shared_ptr<AttributeImpl>>>()),
      factory_(AttributeFactory::getDefault()) {}

AttributeSource::AttributeSource(std::shared_ptr<AttributeFactory> factory)
    : attributes_(
          std::make_shared<std::unordered_map<std::type_index,
                                              std::shared_ptr<AttributeImpl>>>()),
      attributeImpls_(
          std::make_shared<std::vector<std::shared_ptr<AttributeImpl>>>()),
      factory_(std::move(factory)) {
  if (!factory_) {
    throw std::invalid_argument("AttributeFactory must not be null");
  }
}

AttributeSource::AttributeSource(const AttributeSource& copyFrom)
    : attributes_(copyFrom.attributes_),
      attributeImpls_(copyFrom.attributeImpls_),
      factory_(copyFrom.factory_) {}

// ---------------------------------------------------------------------------
// Core: addAttributeImpl
// ---------------------------------------------------------------------------

std::shared_ptr<AttributeImpl> AttributeSource::addAttributeImpl(
    std::type_index attInterface) {
  // 1. Return existing impl if already registered.
  auto it = attributes_->find(attInterface);
  if (it != attributes_->end()) {
    return it->second;
  }

  // 2. Create a new impl via the factory.
  auto impl = factory_->createAttributeInstance(attInterface);

  // 3. Register against all interfaces this impl declares.
  const auto& ifaces = impl->implementedInterfaces();
  for (const auto& iface : ifaces) {
    // Only insert if not already present (first registration wins).
    attributes_->emplace(iface, impl);
  }

  // Fallback: also register the requested interface in case implementedInterfaces()
  // doesn't include it (shouldn't happen for well-formed impls, but be safe).
  attributes_->emplace(attInterface, impl);

  // 4. Append to the unique impl list.
  attributeImpls_->push_back(impl);

  return impl;
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void AttributeSource::clearAttributes() {
  for (auto& impl : *attributeImpls_) {
    impl->clear();
  }
}

void AttributeSource::endAttributes() {
  for (auto& impl : *attributeImpls_) {
    impl->end();
  }
}

// ---------------------------------------------------------------------------
// State save/restore (stubs)
// ---------------------------------------------------------------------------

std::shared_ptr<AttributeSource::State> AttributeSource::captureState() const {
  throw std::runtime_error(
      "AttributeSource::captureState() is not implemented in Phase 6");
}

void AttributeSource::restoreState(std::shared_ptr<State> /*state*/) {
  throw std::runtime_error(
      "AttributeSource::restoreState() is not implemented in Phase 6");
}

// ---------------------------------------------------------------------------
// Inspection
// ---------------------------------------------------------------------------

std::vector<std::shared_ptr<AttributeImpl>> AttributeSource::getAttributeImpls()
    const {
  return *attributeImpls_;
}

std::vector<std::type_index> AttributeSource::getAttributeClasses() const {
  std::vector<std::type_index> result;
  result.reserve(attributes_->size());
  for (const auto& kv : *attributes_) {
    result.push_back(kv.first);
  }
  return result;
}

// ---------------------------------------------------------------------------
// Equality / hashing
// ---------------------------------------------------------------------------

size_t AttributeSource::hashCode() const {
  size_t code = 0;
  for (const auto& impl : *attributeImpls_) {
    code = code * 31 + impl->hashCode();
  }
  return code;
}

bool AttributeSource::equals(const AttributeSource& other) const {
  if (this == &other) return true;

  if (hasAttributes()) {
    if (!other.hasAttributes()) return false;
    if (attributeImpls_->size() != other.attributeImpls_->size()) return false;

    for (size_t i = 0; i < attributeImpls_->size(); ++i) {
      const AttributeImpl& a = *(*attributeImpls_)[i];
      const AttributeImpl& b = *(*other.attributeImpls_)[i];
      if (std::type_index(typeid(a)) != std::type_index(typeid(b))) return false;
      if (!a.equals(b)) return false;
    }
    return true;
  } else {
    return !other.hasAttributes();
  }
}

// ---------------------------------------------------------------------------
// Reflection
// ---------------------------------------------------------------------------

void AttributeSource::reflectWith(AttributeReflector& reflector) const {
  for (const auto& impl : *attributeImpls_) {
    impl->reflectWith(reflector);
  }
}

}  // namespace lucene::util
