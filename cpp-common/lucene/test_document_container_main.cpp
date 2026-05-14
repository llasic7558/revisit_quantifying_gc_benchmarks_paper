#include <cassert>
#include <iostream>
#include <memory>

#include "document/Document.hpp"
#include "document/StoredField.hpp"
#include "document/StringField.hpp"
#include "document/TextField.hpp"
#include "index/IndexableField.hpp"

using namespace lucene::document;
using namespace lucene::index;

int main() {
  std::cout << "Testing Document container..." << std::endl;

  // Test 1: add() and getFields()
  {
    std::cout << "Test 1: add() and getFields()" << std::endl;
    Document doc;

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    doc.add(std::make_shared<TextField>("contents", "the quick brown fox", true));
    doc.add(std::make_shared<StoredField>("path", "alias.txt"));

    assert(doc.getFields().size() == 3);
    std::cout << "  PASS: 3 fields added" << std::endl;
  }

  // Test 2: getFields(name) — multiple fields with same name
  {
    std::cout << "Test 2: getFields(name) — multiple fields with same name" << std::endl;
    Document doc;

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    doc.add(std::make_shared<TextField>("contents", "the quick brown fox", true));
    doc.add(std::make_shared<StoredField>("path", "alias.txt"));

    auto path_fields = doc.getFields("path");
    assert(path_fields.size() == 2);

    auto content_fields = doc.getFields("contents");
    assert(content_fields.size() == 1);

    auto missing_fields = doc.getFields("nonexistent");
    assert(missing_fields.size() == 0);

    std::cout << "  PASS: getFields(name) works correctly" << std::endl;
  }

  // Test 3: get(name) — first string value
  {
    std::cout << "Test 3: get(name) — first string value" << std::endl;
    Document doc;

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    doc.add(std::make_shared<TextField>("contents", "the quick brown fox", true));
    doc.add(std::make_shared<StoredField>("path", "alias.txt"));

    auto path_val = doc.get("path");
    assert(path_val.has_value());
    assert(path_val.value() == "doc1.txt");  // First one wins

    auto content_val = doc.get("contents");
    assert(content_val.has_value());
    assert(content_val.value() == "the quick brown fox");

    auto missing_val = doc.get("nonexistent");
    assert(!missing_val.has_value());

    std::cout << "  PASS: get(name) returns first string value" << std::endl;
  }

  // Test 4: removeField(name) — removes first occurrence
  {
    std::cout << "Test 4: removeField(name) — removes first occurrence" << std::endl;
    Document doc;

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    doc.add(std::make_shared<TextField>("contents", "the quick brown fox", true));
    doc.add(std::make_shared<StoredField>("path", "alias.txt"));

    assert(doc.getFields("path").size() == 2);

    doc.removeField("path");

    auto path_fields = doc.getFields("path");
    assert(path_fields.size() == 1);

    // Verify the remaining field is the second one added
    auto remaining_path = doc.get("path");
    assert(remaining_path.has_value());
    assert(remaining_path.value() == "alias.txt");

    std::cout << "  PASS: removeField(name) removes first occurrence" << std::endl;
  }

  // Test 5: removeFields(name) — removes all occurrences
  {
    std::cout << "Test 5: removeFields(name) — removes all occurrences" << std::endl;
    Document doc;

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    doc.add(std::make_shared<TextField>("contents", "the quick brown fox", true));
    doc.add(std::make_shared<StoredField>("path", "alias.txt"));

    assert(doc.getFields().size() == 3);

    doc.removeFields("contents");

    assert(doc.getFields().size() == 2);
    assert(doc.getField("contents") == nullptr);
    assert(doc.getFields("path").size() == 2);

    std::cout << "  PASS: removeFields(name) removes all occurrences" << std::endl;
  }

  // Test 6: getField(name) — first field or nullptr
  {
    std::cout << "Test 6: getField(name) — first field or nullptr" << std::endl;
    Document doc;

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    doc.add(std::make_shared<StoredField>("path", "alias.txt"));

    auto first_field = doc.getField("path");
    assert(first_field != nullptr);
    assert(first_field->name() == "path");

    auto missing_field = doc.getField("nonexistent");
    assert(missing_field == nullptr);

    std::cout << "  PASS: getField(name) works correctly" << std::endl;
  }

  // Test 7: iteration with range-for
  {
    std::cout << "Test 7: iteration with range-for" << std::endl;
    Document doc;

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    doc.add(std::make_shared<TextField>("contents", "the quick brown fox", true));
    doc.add(std::make_shared<StoredField>("path", "alias.txt"));

    int count = 0;
    for (const auto& field : doc) {
      assert(field != nullptr);
      count++;
    }
    assert(count == 3);

    std::cout << "  PASS: iteration works correctly" << std::endl;
  }

  // Test 8: clear()
  {
    std::cout << "Test 8: clear()" << std::endl;
    Document doc;

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    doc.add(std::make_shared<TextField>("contents", "text", true));

    assert(doc.getFields().size() == 2);

    doc.clear();

    assert(doc.getFields().size() == 0);
    assert(doc.getField("path") == nullptr);

    std::cout << "  PASS: clear() works correctly" << std::endl;
  }

  // Test 9: getBinaryValue(name) and getBinaryValues(name)
  {
    std::cout << "Test 9: getBinaryValue(name) and getBinaryValues(name)" << std::endl;
    Document doc;

    // Create a BytesRef value
    std::vector<uint8_t> bytes1 = {0x01, 0x02, 0x03};
    std::vector<uint8_t> bytes2 = {0x04, 0x05, 0x06};

    doc.add(std::make_shared<StoredField>("binary", lucene::BytesRef(bytes1)));
    doc.add(std::make_shared<StoredField>("binary", lucene::BytesRef(bytes2)));
    doc.add(std::make_shared<StoredField>("other", "text"));

    auto first_binary = doc.getBinaryValue("binary");
    assert(first_binary.has_value());
    assert(first_binary.value().length == 3);
    assert(first_binary.value().bytes[0] == 0x01);

    auto all_binary = doc.getBinaryValues("binary");
    assert(all_binary.size() == 2);
    assert(all_binary[0].length == 3);
    assert(all_binary[1].length == 3);

    auto missing_binary = doc.getBinaryValue("nonexistent");
    assert(!missing_binary.has_value());

    auto empty_binary = doc.getBinaryValues("other");
    assert(empty_binary.size() == 0);  // Text field has no binary value

    std::cout << "  PASS: getBinaryValue(name) and getBinaryValues(name) work" << std::endl;
  }

  // Test 10: size()
  {
    std::cout << "Test 10: size()" << std::endl;
    Document doc;

    assert(doc.size() == 0);

    doc.add(std::make_shared<StoredField>("path", "doc1.txt"));
    assert(doc.size() == 1);

    doc.add(std::make_shared<TextField>("contents", "text", true));
    assert(doc.size() == 2);

    doc.removeField("path");
    assert(doc.size() == 1);

    std::cout << "  PASS: size() works correctly" << std::endl;
  }

  // Test 11: Complex workflow
  {
    std::cout << "Test 11: Complex workflow" << std::endl;
    Document doc;

    // Build document
    doc.add(std::make_shared<StoredField>("id", "123"));
    doc.add(std::make_shared<StoredField>("path", "/docs/file1.txt"));
    doc.add(std::make_shared<TextField>("title", "Quick Brown Fox", true));
    doc.add(std::make_shared<TextField>("contents", "The quick brown fox jumps", true));
    doc.add(std::make_shared<StringField>("type", "document", true));

    assert(doc.size() == 5);

    // Query fields (StringField stores as bytes, not string)
    assert(doc.get("id").has_value());
    assert(doc.get("id").value() == "123");
    assert(doc.get("path").has_value());
    assert(doc.get("path").value() == "/docs/file1.txt");
    assert(doc.get("title").has_value());
    assert(doc.get("title").value() == "Quick Brown Fox");

    // StringField stores as bytes, so get() won't find string value
    auto type_binary = doc.getBinaryValue("type");
    assert(type_binary.has_value());
    assert(type_binary.value().utf8ToString() == "document");

    // Verify field type properties
    auto title_field = doc.getField("title");
    assert(title_field->fieldType().stored() == true);
    assert(title_field->fieldType().tokenized() == true);

    auto type_field = doc.getField("type");
    assert(type_field->fieldType().stored() == true);
    assert(type_field->fieldType().tokenized() == false);
    assert(type_field->fieldType().omitNorms() == true);

    // Modify document
    doc.removeField("path");
    assert(doc.size() == 4);
    assert(doc.getField("path") == nullptr);

    // Clear and rebuild
    doc.clear();
    assert(doc.size() == 0);

    doc.add(std::make_shared<StoredField>("id", "456"));
    assert(doc.get("id").has_value());
    assert(doc.get("id").value() == "456");

    std::cout << "  PASS: Complex workflow works correctly" << std::endl;
  }

  std::cout << "\nAll tests passed!" << std::endl;
  return 0;
}
