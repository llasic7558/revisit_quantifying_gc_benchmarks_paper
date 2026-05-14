#include <cassert>
#include <iostream>

#include "document/FieldType.hpp"
#include "index/IndexableField.hpp"
#include "IOException.hpp"

using lucene::document::FieldType;
using lucene::index::IndexOptions;
using lucene::index::DocValuesType;

// Test default constructor and Java defaults
void test_field_type_defaults() {
  FieldType ft;
  assert(!ft.stored());                              // false
  assert(ft.tokenized());                            // true
  assert(!ft.storeTermVectors());                    // false
  assert(!ft.storeTermVectorOffsets());              // false
  assert(!ft.storeTermVectorPositions());            // false
  assert(!ft.storeTermVectorPayloads());             // false
  assert(!ft.omitNorms());                           // false
  assert(ft.indexOptions() ==
         IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);  // DOCS_AND_FREQS_AND_POSITIONS
  assert(ft.docValuesType() == DocValuesType::NONE);   // NONE
  std::cout << "PASS: test_field_type_defaults\n";
}

// Test setters
void test_field_type_setters() {
  FieldType ft;

  ft.setStored(true);
  assert(ft.stored());

  ft.setTokenized(false);
  assert(!ft.tokenized());

  ft.setStoreTermVectors(true);
  assert(ft.storeTermVectors());

  ft.setStoreTermVectorOffsets(true);
  assert(ft.storeTermVectorOffsets());

  ft.setStoreTermVectorPositions(true);
  assert(ft.storeTermVectorPositions());

  ft.setStoreTermVectorPayloads(true);
  assert(ft.storeTermVectorPayloads());

  ft.setOmitNorms(true);
  assert(ft.omitNorms());

  ft.setIndexOptions(IndexOptions::DOCS);
  assert(ft.indexOptions() == IndexOptions::DOCS);

  ft.setDocValuesType(DocValuesType::NUMERIC);
  assert(ft.docValuesType() == DocValuesType::NUMERIC);

  std::cout << "PASS: test_field_type_setters\n";
}

// Test freeze and frozen setter rejection
void test_field_type_freeze() {
  FieldType ft;
  ft.setStored(true);
  assert(ft.stored());

  ft.freeze();

  // Trying to set after freeze should throw
  bool exception_thrown = false;
  try {
    ft.setStored(false);
  } catch (const lucene::IllegalStateException& e) {
    exception_thrown = true;
    assert(std::string(e.what()).find("frozen") != std::string::npos);
  }
  assert(exception_thrown);

  std::cout << "PASS: test_field_type_freeze\n";
}

// Test copy constructor
void test_field_type_copy_constructor() {
  FieldType original;
  original.setStored(true);
  original.setTokenized(false);
  original.setStoreTermVectors(true);
  original.setOmitNorms(true);
  original.setIndexOptions(IndexOptions::DOCS_AND_FREQS);
  original.setDocValuesType(DocValuesType::BINARY);

  // Copy via constructor from IndexableFieldType
  FieldType copy(original);

  assert(copy.stored() == original.stored());
  assert(copy.tokenized() == original.tokenized());
  assert(copy.storeTermVectors() == original.storeTermVectors());
  assert(copy.storeTermVectorOffsets() == original.storeTermVectorOffsets());
  assert(copy.storeTermVectorPositions() == original.storeTermVectorPositions());
  assert(copy.storeTermVectorPayloads() == original.storeTermVectorPayloads());
  assert(copy.omitNorms() == original.omitNorms());
  assert(copy.indexOptions() == original.indexOptions());
  assert(copy.docValuesType() == original.docValuesType());

  // Frozen state should NOT be copied
  original.freeze();
  FieldType copy2(original);
  // copy2 should not be frozen (should be able to set)
  bool exception_thrown = false;
  try {
    copy2.setStored(false);  // Should succeed because copy2 is not frozen
  } catch (const lucene::IllegalStateException&) {
    exception_thrown = true;
  }
  assert(!exception_thrown);

  std::cout << "PASS: test_field_type_copy_constructor\n";
}

// Test polymorphism through IndexableFieldType interface
void test_field_type_polymorphism() {
  FieldType ft;
  ft.setStored(true);
  ft.setIndexOptions(IndexOptions::DOCS);

  // Access through base interface
  const lucene::index::IndexableFieldType& iface = ft;
  assert(iface.stored());
  assert(iface.indexOptions() == IndexOptions::DOCS);

  std::cout << "PASS: test_field_type_polymorphism\n";
}

int main() {
  try {
    test_field_type_defaults();
    test_field_type_setters();
    test_field_type_freeze();
    test_field_type_copy_constructor();
    test_field_type_polymorphism();

    std::cout << "\n=== All FieldType tests passed ===\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "Test failed with exception: " << e.what() << "\n";
    return 1;
  }
}
