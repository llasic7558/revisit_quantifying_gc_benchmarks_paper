#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <typeindex>
#include <vector>

#include "CharTermAttribute.hpp"
#include "util/AttributeImpl.hpp"
#include "util/AttributeReflector.hpp"

namespace lucene::analysis::tokenattributes {

/**
 * Default implementation of CharTermAttribute backed by a growable char buffer.
 *
 * C++ port of org.apache.lucene.analysis.tokenattributes.CharTermAttributeImpl
 * (Lucene 9.7.0).
 */
class CharTermAttributeImpl : public lucene::util::AttributeImpl,
                              public CharTermAttribute {
 public:
  static constexpr int32_t MIN_BUFFER_SIZE = 10;

  CharTermAttributeImpl();
  ~CharTermAttributeImpl() override = default;

  // CharTermAttribute interface:
  void copyBuffer(const char* buffer, int32_t offset, int32_t length) override;
  char* buffer() override;
  const char* buffer() const override;
  char* resizeBuffer(int32_t newSize) override;
  int32_t length() const override;
  CharTermAttribute& setLength(int32_t length) override;
  CharTermAttribute& setEmpty() override;
  CharTermAttribute& append(char c) override;
  CharTermAttribute& append(const std::string& s) override;
  std::string toString() const override;

  // AttributeImpl interface:
  void clear() override;
  void copyTo(lucene::util::AttributeImpl& target) const override;
  std::shared_ptr<lucene::util::AttributeImpl> clone() const override;
  void reflectWith(lucene::util::AttributeReflector& reflector) const override;
  const std::vector<std::type_index>& implementedInterfaces() const override;

 protected:
  std::vector<char> termBuffer_;
  int32_t termLength_ = 0;

 private:
  void growTermBuffer(int32_t newSize);
};

}  // namespace lucene::analysis::tokenattributes
