#include "AttributeFactory.hpp"

#include <stdexcept>
#include <functional>
#include <memory>

namespace lucene::util {

std::unordered_map<std::type_index, std::function<std::shared_ptr<AttributeImpl>()>>&
DefaultAttributeFactory::registry() {
  static std::unordered_map<std::type_index,
                            std::function<std::shared_ptr<AttributeImpl>()>>
      r;
  return r;
}

std::shared_ptr<AttributeImpl> DefaultAttributeFactory::createAttributeInstance(
    std::type_index attClass) {
  auto& reg = registry();
  auto it = reg.find(attClass);
  if (it == reg.end()) {
    throw std::runtime_error("No AttributeImpl registered for " +
                             std::string(attClass.name()));
  }
  return it->second();
}

void DefaultAttributeFactory::registerImpl(
    std::type_index attInterface,
    std::function<std::shared_ptr<AttributeImpl>()> factory) {
  registry()[attInterface] = factory;
}

std::shared_ptr<AttributeFactory> AttributeFactory::getDefault() {
  static std::shared_ptr<AttributeFactory> instance =
      std::make_shared<DefaultAttributeFactory>();
  return instance;
}

}  // namespace lucene::util
