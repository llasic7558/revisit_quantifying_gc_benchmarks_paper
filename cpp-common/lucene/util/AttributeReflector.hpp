#pragma once

#include <string>
#include <typeindex>

namespace lucene::util {

class AttributeReflector {
 public:
  virtual ~AttributeReflector() = default;

  virtual void reflect(std::type_index attClass, const std::string& key,
                       const std::string& value) = 0;
};

}  // namespace lucene::util
