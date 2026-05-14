#pragma once

#include <cstdint>
#include <memory>
#include <typeindex>
#include <vector>

#include "PositionIncrementAttribute.hpp"
#include "util/AttributeImpl.hpp"
#include "util/AttributeReflector.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * Default implementation of PositionIncrementAttribute.
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.PositionIncrementAttributeImpl
 * (Lucene 9.7.0).
 */
class PositionIncrementAttributeImpl : public lucene::util::AttributeImpl,
                                       public PositionIncrementAttribute {
 public:
  PositionIncrementAttributeImpl() = default;
  ~PositionIncrementAttributeImpl() override = default;

  // PositionIncrementAttribute interface:
  void setPositionIncrement(int32_t positionIncrement) override;
  int32_t getPositionIncrement() const override { return positionIncrement_; }

  // AttributeImpl interface:
  void clear() override;
  void end() override;
  void copyTo(lucene::util::AttributeImpl& target) const override;
  std::shared_ptr<lucene::util::AttributeImpl> clone() const override;
  void reflectWith(lucene::util::AttributeReflector& reflector) const override;
  const std::vector<std::type_index>& implementedInterfaces() const override;

 private:
  int32_t positionIncrement_ = 1;
};

}  // namespace lucene::analysis::tokenattributes
