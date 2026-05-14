#include <cassert>
#include <iostream>
#include <memory>
#include <string>
#include <typeindex>
#include <vector>
#include <stdexcept>

#include "util/Attribute.hpp"
#include "util/AttributeFactory.hpp"
#include "util/AttributeImpl.hpp"
#include "util/AttributeSource.hpp"

using namespace lucene::util;

// ---------------------------------------------------------------------------
// Fake Attribute interfaces
// ---------------------------------------------------------------------------

class FakeAttrA : public Attribute {
 public:
  virtual void setVal(int v) = 0;
  virtual int getVal() const = 0;
};

class FakeAttrB : public Attribute {
 public:
  virtual std::string name() const = 0;
};

// ---------------------------------------------------------------------------
// Combined impl — satisfies BOTH FakeAttrA and FakeAttrB from a single object.
// ---------------------------------------------------------------------------

class FakeABImpl : public AttributeImpl, public FakeAttrA, public FakeAttrB {
 public:
  int val_ = 0;

  // FakeAttrA
  void setVal(int v) override { val_ = v; }
  int getVal() const override { return val_; }

  // FakeAttrB
  std::string name() const override { return "FakeABImpl"; }

  // AttributeImpl pure virtuals
  void clear() override { val_ = 0; }

  void copyTo(AttributeImpl& target) const override {
    auto* t = dynamic_cast<FakeABImpl*>(&target);
    if (t) t->val_ = val_;
  }

  std::shared_ptr<AttributeImpl> clone() const override {
    auto c = std::make_shared<FakeABImpl>();
    c->val_ = val_;
    return c;
  }

  void reflectWith(AttributeReflector& /*reflector*/) const override {}

  // Multi-interface declaration — THE key feature under test.
  const std::vector<std::type_index>& implementedInterfaces() const override {
    static const std::vector<std::type_index> v = {
        std::type_index(typeid(FakeAttrA)),
        std::type_index(typeid(FakeAttrB))};
    return v;
  }
};

// ---------------------------------------------------------------------------
// Single-interface impl used in basic tests
// ---------------------------------------------------------------------------

class FakeSingleAttr : public Attribute {};

class FakeSingleImpl : public AttributeImpl, public FakeSingleAttr {
 public:
  bool cleared = false;

  void clear() override { cleared = true; }
  void copyTo(AttributeImpl& /*target*/) const override {}
  std::shared_ptr<AttributeImpl> clone() const override {
    return std::make_shared<FakeSingleImpl>();
  }
  void reflectWith(AttributeReflector& /*reflector*/) const override {}

  const std::vector<std::type_index>& implementedInterfaces() const override {
    static const std::vector<std::type_index> v = {
        std::type_index(typeid(FakeSingleAttr))};
    return v;
  }
};

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  std::cout << "Testing AttributeSource..." << std::endl;

  // Register impls with DefaultAttributeFactory.
  DefaultAttributeFactory::registerImpl(
      std::type_index(typeid(FakeAttrA)),
      []() { return std::make_shared<FakeABImpl>(); });
  DefaultAttributeFactory::registerImpl(
      std::type_index(typeid(FakeAttrB)),
      []() { return std::make_shared<FakeABImpl>(); });
  DefaultAttributeFactory::registerImpl(
      std::type_index(typeid(FakeSingleAttr)),
      []() { return std::make_shared<FakeSingleImpl>(); });

  // ---------------------------------------------------------------------------
  // Test 1: Default constructor, factory accessible
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    assert(src.getAttributeFactory() != nullptr);
    assert(!src.hasAttributes());
    std::cout << "✓ Test 1 passed: default constructor + factory accessible" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 2: addAttribute<FakeAttrA> returns non-null FakeAttrA pointer
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    auto a = src.addAttribute<FakeAttrA>();
    assert(a != nullptr);
    assert(src.hasAttribute<FakeAttrA>());
    std::cout << "✓ Test 2 passed: addAttribute<FakeAttrA> returns non-null" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 3: Multi-interface sharing — addAttribute<FakeAttrB> returns the SAME
  // underlying FakeABImpl instance as addAttribute<FakeAttrA>.
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    auto a = src.addAttribute<FakeAttrA>();
    auto b = src.addAttribute<FakeAttrB>();

    assert(a != nullptr);
    assert(b != nullptr);

    // Both must point to the same underlying object.
    assert(dynamic_cast<FakeABImpl*>(a.get()) != nullptr);
    assert(dynamic_cast<FakeABImpl*>(b.get()) != nullptr);
    assert(dynamic_cast<FakeABImpl*>(a.get()) ==
           dynamic_cast<FakeABImpl*>(b.get()));

    std::cout << "✓ Test 3 passed: multi-interface sharing — same FakeABImpl" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 4: getAttributeImpls().size() == 1 for two interfaces sharing one impl
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    src.addAttribute<FakeAttrA>();
    src.addAttribute<FakeAttrB>();

    auto impls = src.getAttributeImpls();
    assert(impls.size() == 1);
    std::cout << "✓ Test 4 passed: one unique impl for two interfaces" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 5: addAttribute is idempotent (getAttribute returns same pointer)
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    auto a1 = src.addAttribute<FakeAttrA>();
    auto a2 = src.addAttribute<FakeAttrA>();
    assert(a1.get() == a2.get());

    auto a3 = src.getAttribute<FakeAttrA>();
    assert(a3.get() == a1.get());
    std::cout << "✓ Test 5 passed: addAttribute/getAttribute idempotent" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 6: hasAttribute returns correct state
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    assert(!src.hasAttribute<FakeAttrA>());
    src.addAttribute<FakeAttrA>();
    assert(src.hasAttribute<FakeAttrA>());
    assert(src.hasAttribute<FakeAttrB>());  // registered via multi-interface
    std::cout << "✓ Test 6 passed: hasAttribute reflects registration" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 7: clearAttributes() calls clear() on each unique impl
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    auto single = src.addAttribute<FakeSingleAttr>();
    auto* rawSingle = dynamic_cast<FakeSingleImpl*>(single.get());
    assert(rawSingle != nullptr);
    assert(!rawSingle->cleared);

    src.clearAttributes();
    assert(rawSingle->cleared);
    std::cout << "✓ Test 7 passed: clearAttributes calls clear() on impls" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 8: Multi-interface impl values are shared through both interface ptrs
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    auto a = src.addAttribute<FakeAttrA>();
    auto b = src.addAttribute<FakeAttrB>();

    a->setVal(42);
    // b points to the same impl, so getVal via the underlying impl must agree
    auto* impl = dynamic_cast<FakeABImpl*>(b.get());
    assert(impl != nullptr);
    assert(impl->getVal() == 42);
    std::cout << "✓ Test 8 passed: shared state across multi-interface pointers" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 9: getAttribute returns nullptr for unregistered attribute
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    auto got = src.getAttribute<FakeAttrA>();
    assert(got == nullptr);
    std::cout << "✓ Test 9 passed: getAttribute returns nullptr when absent" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 10: Copy constructor shares the same attribute map
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    auto a = src.addAttribute<FakeAttrA>();
    a->setVal(99);

    AttributeSource copy(src);
    assert(copy.hasAttribute<FakeAttrA>());
    auto aCopy = copy.getAttribute<FakeAttrA>();
    assert(aCopy != nullptr);
    assert(aCopy.get() == a.get());  // same shared_ptr target
    assert(aCopy->getVal() == 99);
    std::cout << "✓ Test 10 passed: copy constructor shares attribute map" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 11: captureState / restoreState throw (Phase 6 stubs)
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    bool threw = false;
    try {
      src.captureState();
    } catch (const std::runtime_error&) {
      threw = true;
    }
    assert(threw);

    threw = false;
    try {
      src.restoreState(nullptr);
    } catch (const std::runtime_error&) {
      threw = true;
    }
    assert(threw);
    std::cout << "✓ Test 11 passed: captureState/restoreState throw as stubs" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 12: hashCode is stable
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    src.addAttribute<FakeSingleAttr>();
    size_t h1 = src.hashCode();
    size_t h2 = src.hashCode();
    assert(h1 == h2);
    std::cout << "✓ Test 12 passed: hashCode stable" << std::endl;
  }

  // ---------------------------------------------------------------------------
  // Test 13: endAttributes calls end() on impls (end() defaults to clear())
  // ---------------------------------------------------------------------------
  {
    AttributeSource src;
    auto single = src.addAttribute<FakeSingleAttr>();
    auto* rawSingle = dynamic_cast<FakeSingleImpl*>(single.get());
    assert(rawSingle != nullptr);
    assert(!rawSingle->cleared);

    src.endAttributes();
    assert(rawSingle->cleared);
    std::cout << "✓ Test 13 passed: endAttributes calls end() on impls" << std::endl;
  }

  std::cout << "\nAll tests passed!" << std::endl;
  return 0;
}
