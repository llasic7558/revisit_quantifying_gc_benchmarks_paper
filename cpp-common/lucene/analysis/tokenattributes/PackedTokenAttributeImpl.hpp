#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <typeindex>
#include <vector>

#include "CharTermAttributeImpl.hpp"
#include "OffsetAttribute.hpp"
#include "PositionIncrementAttribute.hpp"
#include "TypeAttribute.hpp"
#include "util/AttributeImpl.hpp"
#include "util/AttributeReflector.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * Unified implementation of CharTermAttribute, OffsetAttribute,
 * PositionIncrementAttribute, and TypeAttribute — the default impl returned
 * by DefaultAttributeFactory for any of these four interfaces.
 *
 * Inherits the char-buffer machinery from CharTermAttributeImpl and adds
 * inline storage for the remaining three attribute states.
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.PackedTokenAttributeImpl
 * (Lucene 9.7.0).
 */
class PackedTokenAttributeImpl : public CharTermAttributeImpl,
                                 public OffsetAttribute,
                                 public PositionIncrementAttribute,
                                 public TypeAttribute {
 public:
  PackedTokenAttributeImpl();
  ~PackedTokenAttributeImpl() override = default;

  // OffsetAttribute:
  int32_t startOffset() const override { return startOffset_; }
  int32_t endOffset() const override { return endOffset_; }
  void setOffset(int32_t startOffset, int32_t endOffset) override;

  // PositionIncrementAttribute:
  void setPositionIncrement(int32_t positionIncrement) override;
  int32_t getPositionIncrement() const override { return positionIncrement_; }

  // TypeAttribute:
  const std::string& type() const override { return type_; }
  void setType(const std::string& t) override { type_ = t; }

  // AttributeImpl overrides (reset ALL four attribute states):
  void clear() override;
  void copyTo(lucene::util::AttributeImpl& target) const override;
  std::shared_ptr<lucene::util::AttributeImpl> clone() const override;
  void reflectWith(lucene::util::AttributeReflector& reflector) const override;
  const std::vector<std::type_index>& implementedInterfaces() const override;

 private:
  int32_t startOffset_ = 0;
  int32_t endOffset_ = 0;
  int32_t positionIncrement_ = 1;
  std::string type_ = TypeAttribute::DEFAULT_TYPE;
};

}  // namespace lucene::analysis::tokenattributes
