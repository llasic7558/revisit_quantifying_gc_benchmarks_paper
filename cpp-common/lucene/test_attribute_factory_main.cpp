#include <cassert>
#include <iostream>
#include <memory>
#include <typeindex>
#include <vector>
#include <stdexcept>

#include "util/Attribute.hpp"
#include "util/AttributeFactory.hpp"
#include "util/AttributeImpl.hpp"

using namespace lucene::util;

// Test fixture: fake attribute interface and implementation
class FakeAttribute : public Attribute {};

class FakeAttributeImpl : public AttributeImpl, public FakeAttribute {
 public:
  void clear() override {}

  void copyTo(AttributeImpl& target) const override {}

  std::shared_ptr<AttributeImpl> clone() const override {
    return std::make_shared<FakeAttributeImpl>();
  }

  void reflectWith(AttributeReflector& reflector) const override {
    reflector.reflect(std::type_index(typeid(FakeAttribute)), "fake_key",
                      "fake_value");
  }

  const std::vector<std::type_index>& implementedInterfaces() const override {
    static const std::vector<std::type_index> v = {
        std::type_index(typeid(FakeAttribute))};
    return v;
  }
};

int main() {
  std::cout << "Testing AttributeFactory..." << std::endl;

  // Test 1: Register and create instance
  {
    DefaultAttributeFactory::registerImpl(
        std::type_index(typeid(FakeAttribute)),
        []() { return std::make_shared<FakeAttributeImpl>(); });

    auto factory = AttributeFactory::getDefault();
    assert(factory != nullptr);

    auto impl = factory->createAttributeInstance(std::type_index(typeid(FakeAttribute)));
    assert(impl != nullptr);

    auto fake_impl = dynamic_cast<FakeAttributeImpl*>(impl.get());
    assert(fake_impl != nullptr);

    std::cout << "✓ Test 1 passed: Register and create instance" << std::endl;
  }

  // Test 2: Unregistered attribute throws
  {
    class UnregisteredAttribute : public Attribute {};

    auto factory = AttributeFactory::getDefault();
    try {
      factory->createAttributeInstance(
          std::type_index(typeid(UnregisteredAttribute)));
      assert(false && "Should have thrown");
    } catch (const std::runtime_error& e) {
      std::cout << "✓ Test 2 passed: Unregistered attribute throws: " << e.what()
                << std::endl;
    }
  }

  // Test 3: Clone
  {
    auto factory = AttributeFactory::getDefault();
    auto impl = factory->createAttributeInstance(std::type_index(typeid(FakeAttribute)));
    auto cloned = impl->clone();
    assert(cloned != nullptr);
    assert(cloned.get() != impl.get());  // Different objects
    std::cout << "✓ Test 3 passed: Clone works" << std::endl;
  }

  // Test 4: Default hashCode (identity-based)
  {
    auto impl1 = std::make_shared<FakeAttributeImpl>();
    auto impl2 = std::make_shared<FakeAttributeImpl>();
    assert(impl1->hashCode() != impl2->hashCode());
    assert(impl1->hashCode() == impl1->hashCode());
    std::cout << "✓ Test 4 passed: hashCode identity-based" << std::endl;
  }

  // Test 5: Default equals (identity-based)
  {
    auto impl1 = std::make_shared<FakeAttributeImpl>();
    auto impl2 = std::make_shared<FakeAttributeImpl>();
    assert(!impl1->equals(*impl2));
    assert(impl1->equals(*impl1));
    std::cout << "✓ Test 5 passed: equals identity-based" << std::endl;
  }

  // Test 6: reflectWith on FakeAttributeImpl
  {
    class TestReflector : public AttributeReflector {
     public:
      bool called = false;
      std::string captured_key;
      std::string captured_value;

      void reflect(std::type_index attClass, const std::string& key,
                   const std::string& value) override {
        called = true;
        captured_key = key;
        captured_value = value;
      }
    };

    auto impl = std::make_shared<FakeAttributeImpl>();
    TestReflector reflector;
    impl->reflectWith(reflector);
    assert(reflector.called);
    assert(reflector.captured_key == "fake_key");
    assert(reflector.captured_value == "fake_value");
    std::cout << "✓ Test 6 passed: reflectWith works" << std::endl;
  }

  // Test 7: Default reflectWith on base AttributeImpl throws
  {
    class MinimalAttributeImpl : public AttributeImpl {
     public:
      void clear() override {}
      void copyTo(AttributeImpl& target) const override {}
      std::shared_ptr<AttributeImpl> clone() const override {
        return std::make_shared<MinimalAttributeImpl>();
      }
      const std::vector<std::type_index>& implementedInterfaces() const override {
        static const std::vector<std::type_index> v;
        return v;
      }
    };

    class DummyReflector : public AttributeReflector {
     public:
      void reflect(std::type_index attClass, const std::string& key,
                   const std::string& value) override {}
    };

    auto impl = std::make_shared<MinimalAttributeImpl>();
    DummyReflector reflector;
    try {
      impl->reflectWith(reflector);
      assert(false && "Should have thrown");
    } catch (const std::runtime_error& e) {
      std::cout << "✓ Test 7 passed: Default reflectWith throws: " << e.what()
                << std::endl;
    }
  }

  std::cout << "\nAll tests passed!" << std::endl;
  return 0;
}
