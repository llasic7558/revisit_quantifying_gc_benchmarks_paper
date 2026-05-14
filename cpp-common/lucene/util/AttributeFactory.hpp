#pragma once

#include <functional>
#include <memory>
#include <typeindex>
#include <unordered_map>

#include "AttributeImpl.hpp"

namespace lucene::util {

class AttributeFactory {
 public:
  virtual ~AttributeFactory() = default;

  virtual std::shared_ptr<AttributeImpl> createAttributeInstance(
      std::type_index attClass) = 0;

  static std::shared_ptr<AttributeFactory> getDefault();
};

class DefaultAttributeFactory : public AttributeFactory {
 public:
  std::shared_ptr<AttributeImpl> createAttributeInstance(
      std::type_index attClass) override;

  // Concrete attribute impls register themselves at static-init time
  static void registerImpl(std::type_index attInterface,
                          std::function<std::shared_ptr<AttributeImpl>()> factory);

 private:
  static std::unordered_map<
      std::type_index, std::function<std::shared_ptr<AttributeImpl>()>>&
  registry();
};

}  // namespace lucene::util
