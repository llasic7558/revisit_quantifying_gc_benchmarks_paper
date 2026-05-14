#include <cassert>
#include <iostream>
#include <memory>

#include "document/Field.hpp"
#include "document/FieldType.hpp"
#include "document/StoredField.hpp"
#include "document/StringField.hpp"
#include "document/TextField.hpp"
#include "index/IndexOptions.hpp"

using namespace lucene::document;
using namespace lucene::index;

int main() {
  std::cout << "Testing Field subclasses..." << std::endl;

  // Test 1: StoredField with string value
  {
    std::cout << "Test 1: StoredField with string value" << std::endl;
    StoredField field("path", "doc1.txt");

    assert(field.name() == "path");
    assert(field.fieldType().stored() == true);
    assert(field.fieldType().tokenized() == false);
    assert(field.fieldType().indexOptions() == IndexOptions::NONE);

    const std::string* str_val = field.stringValue();
    assert(str_val != nullptr);
    assert(*str_val == "doc1.txt");

    std::cout << "  PASS" << std::endl;
  }

  // Test 2: TextField stored, string value
  {
    std::cout << "Test 2: TextField (stored) with string value" << std::endl;
    TextField field("contents", "the quick brown fox", true);

    assert(field.name() == "contents");
    assert(field.fieldType().stored() == true);
    assert(field.fieldType().tokenized() == true);
    assert(field.fieldType().indexOptions() == IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);

    const std::string* str_val = field.stringValue();
    assert(str_val != nullptr);
    assert(*str_val == "the quick brown fox");

    std::cout << "  PASS" << std::endl;
  }

  // Test 3: TextField not stored
  {
    std::cout << "Test 3: TextField (not stored) with string value" << std::endl;
    TextField field("body", "some text", false);

    assert(field.name() == "body");
    assert(field.fieldType().stored() == false);
    assert(field.fieldType().tokenized() == true);
    assert(field.fieldType().indexOptions() == IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);

    std::cout << "  PASS" << std::endl;
  }

  // Test 4: StringField not stored
  {
    std::cout << "Test 4: StringField (not stored) with string value" << std::endl;
    StringField field("kind", "doc", false);

    assert(field.name() == "kind");
    assert(field.fieldType().stored() == false);
    assert(field.fieldType().tokenized() == false);
    assert(field.fieldType().indexOptions() == IndexOptions::DOCS);
    assert(field.fieldType().omitNorms() == true);

    std::cout << "  PASS" << std::endl;
  }

  // Test 5: StringField stored
  {
    std::cout << "Test 5: StringField (stored) with string value" << std::endl;
    StringField field("kind", "doc", true);

    assert(field.name() == "kind");
    assert(field.fieldType().stored() == true);
    assert(field.fieldType().tokenized() == false);
    assert(field.fieldType().indexOptions() == IndexOptions::DOCS);

    std::cout << "  PASS" << std::endl;
  }

  // Test 6: Field with long value
  {
    std::cout << "Test 6: Field with long numeric value" << std::endl;
    auto custom_type = std::make_shared<FieldType>();
    custom_type->setStored(true);
    custom_type->freeze();

    Field field("id", int64_t{42}, custom_type);

    assert(field.name() == "id");
    assert(field.fieldType().stored() == true);

    auto long_val = field.numericValueLong();
    assert(long_val.has_value());
    assert(long_val.value() == 42);

    std::cout << "  PASS" << std::endl;
  }

  // Test 7: Field with double value
  {
    std::cout << "Test 7: Field with double numeric value" << std::endl;
    auto custom_type = std::make_shared<FieldType>();
    custom_type->setStored(true);
    custom_type->freeze();

    Field field("score", 3.14, custom_type);

    assert(field.name() == "score");
    assert(field.fieldType().stored() == true);

    auto double_val = field.numericValueDouble();
    assert(double_val.has_value());
    assert(double_val.value() == 3.14);

    std::cout << "  PASS" << std::endl;
  }

  // Test 8: StoredField with long value
  {
    std::cout << "Test 8: StoredField with long value" << std::endl;
    StoredField field("count", int64_t{100});

    assert(field.name() == "count");
    assert(field.fieldType().stored() == true);

    auto long_val = field.numericValueLong();
    assert(long_val.has_value());
    assert(long_val.value() == 100);

    std::cout << "  PASS" << std::endl;
  }

  // Test 9: StoredField with double value
  {
    std::cout << "Test 9: StoredField with double value" << std::endl;
    StoredField field("rating", 4.5);

    assert(field.name() == "rating");
    assert(field.fieldType().stored() == true);

    auto double_val = field.numericValueDouble();
    assert(double_val.has_value());
    assert(double_val.value() == 4.5);

    std::cout << "  PASS" << std::endl;
  }

  std::cout << "\nAll tests passed!" << std::endl;
  return 0;
}
