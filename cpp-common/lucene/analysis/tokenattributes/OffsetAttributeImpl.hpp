#pragma once

#include <cstdint>
#include <memory>
#include <typeindex>
#include <vector>

#include "OffsetAttribute.hpp"
#include "util/AttributeImpl.hpp"
#include "util/AttributeReflector.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * Default (non-Packed) implementation of OffsetAttribute.
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.OffsetAttributeImpl
 * (Lucene 9.7.0).
 */
class OffsetAttributeImpl : public lucene::util::AttributeImpl,
                            public OffsetAttribute {
 public:
  OffsetAttributeImpl() = default;
  ~OffsetAttributeImpl() override = default;

  // OffsetAttribute interface:
  int32_t startOffset() const override { return startOffset_; }
  int32_t endOffset() const override { return endOffset_; }
  void setOffset(int32_t startOffset, int32_t endOffset) override;

  // AttributeImpl interface:
  void clear() override;
  void copyTo(lucene::util::AttributeImpl& target) const override;
  std::shared_ptr<lucene::util::AttributeImpl> clone() const override;
  void reflectWith(lucene::util::AttributeReflector& reflector) const override;
  const std::vector<std::type_index>& implementedInterfaces() const override;

 private:
  int32_t startOffset_ = 0;
  int32_t endOffset_ = 0;
};

}  // namespace lucene::analysis::tokenattributes
