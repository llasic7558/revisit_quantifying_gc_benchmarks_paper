#include "PackedTokenAttributeImpl.hpp"

#include <stdexcept>
#include <string>
#include <memory>

#include "util/AttributeFactory.hpp"

// ---------------------------------------------------------------------------
// Static-init registrar: maps all four token attribute interfaces to
// PackedTokenAttributeImpl in the default factory.  This runs before main()
// so that AttributeSource::addAttribute<CharTermAttribute>() etc. work
// without any explicit registration call from clients.
// ---------------------------------------------------------------------------
namespace {
struct PackedTokenRegistrar {
  PackedTokenRegistrar() {
    using namespace lucene::analysis::tokenattributes;
    using namespace lucene::util;

    auto factory = []() -> std::shared_ptr<lucene::util::AttributeImpl> {
      return std::make_shared<PackedTokenAttributeImpl>();
    };

    DefaultAttributeFactory::registerImpl(typeid(CharTermAttribute), factory);
    DefaultAttributeFactory::registerImpl(typeid(OffsetAttribute), factory);
    DefaultAttributeFactory::registerImpl(typeid(PositionIncrementAttribute),
                                          factory);
    DefaultAttributeFactory::registerImpl(typeid(TypeAttribute), factory);
  }
};
static PackedTokenRegistrar g_packed_token_registrar;
}  // namespace

namespace lucene::analysis::tokenattributes {

PackedTokenAttributeImpl::PackedTokenAttributeImpl() = default;

// ---------------------------------------------------------------------------
// OffsetAttribute
// ---------------------------------------------------------------------------

void PackedTokenAttributeImpl::setOffset(int32_t startOffset,
                                         int32_t endOffset) {
  if (startOffset < 0 || endOffset < startOffset) {
    throw std::invalid_argument(
        "startOffset must be non-negative, and endOffset must be >= "
        "startOffset; got startOffset=" +
        std::to_string(startOffset) +
        ",endOffset=" +
        std::to_string(endOffset));
  }
  startOffset_ = startOffset;
  endOffset_ = endOffset;
}

// ---------------------------------------------------------------------------
// PositionIncrementAttribute
// ---------------------------------------------------------------------------

void PackedTokenAttributeImpl::setPositionIncrement(int32_t positionIncrement) {
  if (positionIncrement < 0) {
    throw std::invalid_argument(
        "Increment must be zero or greater: " +
        std::to_string(positionIncrement));
  }
  positionIncrement_ = positionIncrement;
}

// ---------------------------------------------------------------------------
// AttributeImpl overrides
// ---------------------------------------------------------------------------

void PackedTokenAttributeImpl::clear() {
  // Reset CharTermAttributeImpl state (sets termLength_ = 0).
  CharTermAttributeImpl::clear();

  // Reset own fields to defaults.
  startOffset_ = 0;
  endOffset_ = 0;
  positionIncrement_ = 1;
  type_ = TypeAttribute::DEFAULT_TYPE;
}

void PackedTokenAttributeImpl::copyTo(
    lucene::util::AttributeImpl& target) const {
  if (auto* packed = dynamic_cast<PackedTokenAttributeImpl*>(&target)) {
    // Fast path: copy directly into another PackedTokenAttributeImpl.
    packed->copyBuffer(termBuffer_.data(), 0, termLength_);
    packed->startOffset_ = startOffset_;
    packed->endOffset_ = endOffset_;
    packed->positionIncrement_ = positionIncrement_;
    packed->type_ = type_;
  } else {
    // Slow path: copy via each interface.
    CharTermAttributeImpl::copyTo(target);

    if (auto* oa = dynamic_cast<OffsetAttribute*>(&target)) {
      oa->setOffset(startOffset_, endOffset_);
    }
    if (auto* pia = dynamic_cast<PositionIncrementAttribute*>(&target)) {
      pia->setPositionIncrement(positionIncrement_);
    }
    if (auto* ta = dynamic_cast<TypeAttribute*>(&target)) {
      ta->setType(type_);
    }
  }
}

std::shared_ptr<lucene::util::AttributeImpl>
PackedTokenAttributeImpl::clone() const {
  auto copy = std::make_shared<PackedTokenAttributeImpl>();
  copy->copyBuffer(termBuffer_.data(), 0, termLength_);
  copy->startOffset_ = startOffset_;
  copy->endOffset_ = endOffset_;
  copy->positionIncrement_ = positionIncrement_;
  copy->type_ = type_;
  return copy;
}

void PackedTokenAttributeImpl::reflectWith(
    lucene::util::AttributeReflector& reflector) const {
  // CharTermAttributeImpl part.
  CharTermAttributeImpl::reflectWith(reflector);

  // Own fields.
  reflector.reflect(typeid(OffsetAttribute), "startOffset",
                    std::to_string(startOffset_));
  reflector.reflect(typeid(OffsetAttribute), "endOffset",
                    std::to_string(endOffset_));
  reflector.reflect(typeid(PositionIncrementAttribute), "positionIncrement",
                    std::to_string(positionIncrement_));
  reflector.reflect(typeid(TypeAttribute), "type", type_);
}

const std::vector<std::type_index>&
PackedTokenAttributeImpl::implementedInterfaces() const {
  static const std::vector<std::type_index> kInterfaces = {
      std::type_index(typeid(CharTermAttribute)),
      std::type_index(typeid(OffsetAttribute)),
      std::type_index(typeid(PositionIncrementAttribute)),
      std::type_index(typeid(TypeAttribute)),
  };
  return kInterfaces;
}

}  // namespace lucene::analysis::tokenattributes
