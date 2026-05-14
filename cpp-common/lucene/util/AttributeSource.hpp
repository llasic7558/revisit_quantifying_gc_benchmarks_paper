#pragma once

#include <memory>
#include <stdexcept>
#include <typeindex>
#include <unordered_map>
#include <vector>

#include "AttributeFactory.hpp"
#include "AttributeImpl.hpp"
#include "AttributeReflector.hpp"

namespace lucene::util {

/**
 * An AttributeSource holds a set of AttributeImpls, keyed by the Attribute
 * interfaces they implement. A single AttributeImpl may satisfy multiple
 * Attribute interfaces (multi-interface sharing, see PackedTokenAttributeImpl).
 *
 * C++ port of org.apache.lucene.util.AttributeSource (Lucene 9.7.0).
 */
class AttributeSource {
 public:
  // ---------------------------------------------------------------------------
  // State (minimal stub — Phase 6 does not exercise captureState/restoreState)
  // ---------------------------------------------------------------------------
  class State {
   public:
    virtual ~State() = default;
  };

  // ---------------------------------------------------------------------------
  // Constructors
  // ---------------------------------------------------------------------------

  /** Uses the DEFAULT factory. */
  AttributeSource();

  /** Uses the supplied factory. */
  explicit AttributeSource(std::shared_ptr<AttributeFactory> factory);

  /**
   * Shares the same attribute maps as the source AttributeSource.
   * Changes to either object's attribute set are visible to both.
   */
  AttributeSource(const AttributeSource& copyFrom);

  virtual ~AttributeSource() = default;

  // ---------------------------------------------------------------------------
  // Typed attribute access
  // ---------------------------------------------------------------------------

  /**
   * Returns (creating if necessary) the AttributeImpl registered for TAttr.
   * The returned pointer is downcasted to TAttr.
   */
  template <typename TAttr>
  std::shared_ptr<TAttr> addAttribute() {
    auto impl = addAttributeImpl(std::type_index(typeid(TAttr)));
    return std::dynamic_pointer_cast<TAttr>(impl);
  }

  /**
   * Returns the AttributeImpl registered for TAttr, or nullptr if absent.
   */
  template <typename TAttr>
  std::shared_ptr<TAttr> getAttribute() const {
    auto it = attributes_->find(std::type_index(typeid(TAttr)));
    if (it == attributes_->end()) return nullptr;
    return std::dynamic_pointer_cast<TAttr>(it->second);
  }

  template <typename TAttr>
  bool hasAttribute() const {
    return attributes_->count(std::type_index(typeid(TAttr))) > 0;
  }

  // ---------------------------------------------------------------------------
  // Lifecycle
  // ---------------------------------------------------------------------------

  /** Calls clear() on every unique AttributeImpl. */
  void clearAttributes();

  /** Calls end() on every unique AttributeImpl. */
  void endAttributes();

  // ---------------------------------------------------------------------------
  // State save/restore (stub — throws if called)
  // ---------------------------------------------------------------------------

  std::shared_ptr<State> captureState() const;
  void restoreState(std::shared_ptr<State> state);

  // ---------------------------------------------------------------------------
  // Inspection
  // ---------------------------------------------------------------------------

  /** All unique AttributeImpl instances (one per concrete class). */
  std::vector<std::shared_ptr<AttributeImpl>> getAttributeImpls() const;

  /** All registered Attribute interface type_indexes (one per interface). */
  std::vector<std::type_index> getAttributeClasses() const;

  bool hasAttributes() const { return !attributes_->empty(); }

  std::shared_ptr<AttributeFactory> getAttributeFactory() const {
    return factory_;
  }

  // ---------------------------------------------------------------------------
  // Equality / hashing
  // ---------------------------------------------------------------------------

  size_t hashCode() const;
  bool equals(const AttributeSource& other) const;

  // ---------------------------------------------------------------------------
  // Reflection
  // ---------------------------------------------------------------------------

  /** Calls reflectWith() on each unique AttributeImpl. */
  void reflectWith(AttributeReflector& reflector) const;

 private:
  // type_index of an Attribute INTERFACE → AttributeImpl that satisfies it.
  std::shared_ptr<std::unordered_map<std::type_index, std::shared_ptr<AttributeImpl>>> attributes_;

  // Unique AttributeImpl instances in insertion order.
  std::shared_ptr<std::vector<std::shared_ptr<AttributeImpl>>> attributeImpls_;

  std::shared_ptr<AttributeFactory> factory_;

  /**
   * Core add logic:
   *  1. If attInterface already has an entry, return it.
   *  2. Otherwise, ask factory_ for a new impl.
   *  3. Register the impl against ALL interfaces it declares via
   *     implementedInterfaces().
   *  4. Append to attributeImpls_ (unique list).
   */
  std::shared_ptr<AttributeImpl> addAttributeImpl(std::type_index attInterface);
};

}  // namespace lucene::util
