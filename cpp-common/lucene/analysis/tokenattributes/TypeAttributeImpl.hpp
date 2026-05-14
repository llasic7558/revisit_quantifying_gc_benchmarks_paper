#pragma once

#include <memory>
#include <string>
#include <typeindex>
#include <vector>

#include "TypeAttribute.hpp"
#include "util/AttributeImpl.hpp"
#include "util/AttributeReflector.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * Default implementation of TypeAttribute.
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.TypeAttributeImpl
 * (Lucene 9.7.0).
 */
class TypeAttributeImpl : public lucene::util::AttributeImpl,
                          public TypeAttribute {
 public:
  TypeAttributeImpl();
  explicit TypeAttributeImpl(const std::string& type);
  ~TypeAttributeImpl() override = default;

  // TypeAttribute interface:
  const std::string& type() const override { return type_; }
  void setType(const std::string& type) override { type_ = type; }

  // AttributeImpl interface:
  void clear() override;
  void copyTo(lucene::util::AttributeImpl& target) const override;
  std::shared_ptr<lucene::util::AttributeImpl> clone() const override;
  void reflectWith(lucene::util::AttributeReflector& reflector) const override;
  const std::vector<std::type_index>& implementedInterfaces() const override;

 private:
  std::string type_;
};

}  // namespace lucene::analysis::tokenattributes
