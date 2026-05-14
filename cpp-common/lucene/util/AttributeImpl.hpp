#pragma once

#include <memory>
#include <string>
#include <typeindex>
#include <vector>

#include "Attribute.hpp"
#include "AttributeReflector.hpp"

namespace lucene::util {

class AttributeImpl : public Attribute {
 public:
  virtual ~AttributeImpl() = default;

  virtual void clear() = 0;

  // Called at the end of a token stream (e.g. to reset state).
  virtual void end() { clear(); }

  virtual void copyTo(AttributeImpl& target) const = 0;

  virtual std::shared_ptr<AttributeImpl> clone() const = 0;

  virtual void reflectWith(AttributeReflector& reflector) const;

  virtual size_t hashCode() const;

  virtual bool equals(const AttributeImpl& other) const;

  // Returns the list of Attribute interfaces this impl satisfies.
  // Used by AttributeSource to register one impl against multiple interfaces.
  virtual const std::vector<std::type_index>& implementedInterfaces() const = 0;
};

}  // namespace lucene::util
