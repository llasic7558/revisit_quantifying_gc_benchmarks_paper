// Phase 4 Task 12 — round-trip test for Lucene90NormsConsumer + Lucene90NormsProducer.
//
// Test:
//   1. Create an in-memory NormsProducer with known norm values.
//   2. Write to .nvd/.nvm via Lucene90NormsConsumer.
//   3. Read back via Lucene90NormsProducer.
//   4. Verify values match.

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "codecs/lucene90/Lucene90NormsConsumer.hpp"
#include "codecs/lucene90/Lucene90NormsFormat.hpp"
#include "codecs/lucene90/Lucene90NormsProducer.hpp"
#include "codecs/NormsProducer.hpp"
#include "codecs/SegmentWriteState.hpp"
#include "codecs/SegmentReadState.hpp"
#include "index/FieldInfo.hpp"
#include "index/FieldInfos.hpp"
#include "index/SegmentInfo.hpp"
#include "index/NumericDocValues.hpp"
#include "index/IndexOptions.hpp"
#include "index/DocValuesType.hpp"
#include "DocIdSetIterator.hpp"
#include "store/NIOFSDirectory.hpp"

// ============================================================================
// In-memory NormsProducer for testing
// ============================================================================

class TestNormsProducer : public lucene::codecs::NormsProducer {
 public:
  explicit TestNormsProducer(const std::vector<int64_t>& values)
      : values_(values) {}

  std::shared_ptr<lucene::index::NumericDocValues> getNorms(
      const lucene::index::FieldInfo& field) override {
    return std::make_shared<TestNumericDocValues>(values_);
  }

  void checkIntegrity() override {}
  void close() override {}

 private:
  // In-memory NumericDocValues iterator over a test vector
  class TestNumericDocValues : public lucene::index::NumericDocValues {
   public:
    explicit TestNumericDocValues(const std::vector<int64_t>& values)
        : values_(values), doc_(-1) {}

    int docID() const override { return doc_; }

    int nextDoc() override {
      doc_++;
      if (doc_ >= static_cast<int>(values_.size())) {
        doc_ = lucene::DocIdSetIterator::NO_MORE_DOCS;
      }
      return doc_;
    }

    int advance(int target) override {
      doc_ = target;
      if (doc_ >= static_cast<int>(values_.size())) {
        doc_ = lucene::DocIdSetIterator::NO_MORE_DOCS;
      }
      return doc_;
    }

    bool advanceExact(int target) override {
      doc_ = target;
      return doc_ < static_cast<int>(values_.size());
    }

    int64_t cost() const override { return static_cast<int64_t>(values_.size()); }

    int64_t longValue() override { return values_[doc_]; }

   private:
    const std::vector<int64_t>& values_;
    int doc_;
  };

  const std::vector<int64_t>& values_;
};

// ============================================================================
// Helper function to create FieldInfo with norms
// ============================================================================

static lucene::index::FieldInfo makeNormsFieldInfo(const std::string& name, int number) {
  lucene::index::FieldInfo fi(
      name, number,
      /*storeTermVector=*/false,
      /*omitNorms=*/false,  // Enable norms!
      /*storePayloads=*/false,
      lucene::index::IndexOptions::DOCS_AND_FREQS,
      lucene::index::DocValuesType::NONE,
      /*dvGen=*/-1, {},
      0, 0, 0, 0);
  return fi;
}

// ============================================================================
// Main test
// ============================================================================

int main() {
  int tests_run = 0;
  int tests_passed = 0;
  std::string tmpDir = "/tmp/test_norms_consumer_" + std::to_string(std::rand());

  try {
    // ---- Test 1: Basic round-trip (dense, 1-byte norms) -------------------
    {
      ++tests_run;
      std::system(("mkdir -p " + tmpDir).c_str());

      // Create test norms: 100 documents with 1-byte values (0-255)
      std::vector<int64_t> testValues;
      for (int i = 0; i < 100; i++) {
        testValues.push_back(static_cast<int64_t>(i % 256));
      }

      // Create minimal SegmentInfo
      std::array<uint8_t, 16> id{};
      for (int i = 0; i < 16; ++i) id[static_cast<size_t>(i)] = static_cast<uint8_t>(i + 1);
      lucene::index::SegmentInfo::Version v{9, 7, 0};

      auto writeDir = std::make_shared<lucene::store::NIOFSDirectory>(tmpDir);
      auto segmentInfo = std::make_shared<lucene::index::SegmentInfo>(
          writeDir, v, v, "test_segment", 100, false,
          nullptr,  // codec
          std::map<std::string, std::string>{},
          id,
          std::map<std::string, std::string>{});

      // Create FieldInfos with one field that has norms
      lucene::index::FieldInfo testField = makeNormsFieldInfo("test_field", 0);
      std::vector<lucene::index::FieldInfo> fieldList;
      fieldList.push_back(testField);
      auto fieldInfos = std::make_shared<lucene::index::FieldInfos>(fieldList);

      // Write norms via Lucene90NormsConsumer
      {
        lucene::codecs::SegmentWriteState writeState(
            writeDir, segmentInfo, fieldInfos,
            lucene::store::IOContext{});

        auto consumer = std::make_unique<lucene::codecs::lucene90::Lucene90NormsConsumer>(
            writeState,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_EXTENSION,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_EXTENSION);

        auto testProducer = std::make_shared<TestNormsProducer>(testValues);
        consumer->addNormsField(testField, testProducer);
        consumer->close();
      }

      // Read norms back via Lucene90NormsProducer
      {
        lucene::codecs::SegmentReadState readState(
            writeDir, segmentInfo, fieldInfos,
            lucene::store::IOContext{});

        auto producer = std::make_unique<lucene::codecs::lucene90::Lucene90NormsProducer>(
            readState,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_EXTENSION,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_EXTENSION);

        auto readValues = producer->getNorms(testField);

        // Verify round-trip: iterate and check each value
        int docCount = 0;
        for (int doc = readValues->nextDoc();
             doc != lucene::DocIdSetIterator::NO_MORE_DOCS;
             doc = readValues->nextDoc()) {
          int64_t expected = testValues[docCount];
          int64_t actual = readValues->longValue();
          if (expected != actual) {
            std::printf("  [FAIL] Doc %d: expected %lld, got %lld\n",
                        doc, static_cast<long long>(expected), static_cast<long long>(actual));
            producer->close();
            std::system(("rm -rf " + tmpDir).c_str());
            goto done;
          }
          docCount++;
        }

        if (docCount != 100) {
          std::printf("  [FAIL] Expected 100 docs, got %d\n", docCount);
          producer->close();
          std::system(("rm -rf " + tmpDir).c_str());
          goto done;
        }

        producer->close();
      }

      writeDir->close();
      ++tests_passed;
      std::printf("  [PASS] Basic round-trip (dense, 1-byte norms)\n");

      std::system(("rm -rf " + tmpDir).c_str());
    }

    // ---- Test 2: Constant value (all same) --------------------------------
    {
      ++tests_run;
      std::system(("mkdir -p " + tmpDir).c_str());

      // Create test norms: all documents have the same value (42)
      std::vector<int64_t> testValues(50, 42);

      // Create minimal SegmentInfo
      std::array<uint8_t, 16> id{};
      for (int i = 0; i < 16; ++i) id[static_cast<size_t>(i)] = static_cast<uint8_t>(i + 1);
      lucene::index::SegmentInfo::Version v{9, 7, 0};

      auto writeDir = std::make_shared<lucene::store::NIOFSDirectory>(tmpDir);
      auto segmentInfo = std::make_shared<lucene::index::SegmentInfo>(
          writeDir, v, v, "test_segment_const", 50, false,
          nullptr,  // codec
          std::map<std::string, std::string>{},
          id,
          std::map<std::string, std::string>{});

      // Create FieldInfos
      lucene::index::FieldInfo testField = makeNormsFieldInfo("const_field", 0);
      std::vector<lucene::index::FieldInfo> fieldList;
      fieldList.push_back(testField);
      auto fieldInfos = std::make_shared<lucene::index::FieldInfos>(fieldList);

      // Write norms
      {
        lucene::codecs::SegmentWriteState writeState(
            writeDir, segmentInfo, fieldInfos,
            lucene::store::IOContext{});

        auto consumer = std::make_unique<lucene::codecs::lucene90::Lucene90NormsConsumer>(
            writeState,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_EXTENSION,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_EXTENSION);

        auto testProducer = std::make_shared<TestNormsProducer>(testValues);
        consumer->addNormsField(testField, testProducer);
        consumer->close();
      }

      // Read back
      {
        lucene::codecs::SegmentReadState readState(
            writeDir, segmentInfo, fieldInfos,
            lucene::store::IOContext{});

        auto producer = std::make_unique<lucene::codecs::lucene90::Lucene90NormsProducer>(
            readState,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_EXTENSION,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_EXTENSION);

        auto readValues = producer->getNorms(testField);

        int docCount = 0;
        for (int doc = readValues->nextDoc();
             doc != lucene::DocIdSetIterator::NO_MORE_DOCS;
             doc = readValues->nextDoc()) {
          if (readValues->longValue() != 42) {
            std::printf("  [FAIL] Constant value not preserved\n");
            producer->close();
            std::system(("rm -rf " + tmpDir).c_str());
            goto done;
          }
          docCount++;
        }

        if (docCount != 50) {
          std::printf("  [FAIL] Expected 50 docs, got %d\n", docCount);
          producer->close();
          std::system(("rm -rf " + tmpDir).c_str());
          goto done;
        }

        producer->close();
      }

      writeDir->close();
      ++tests_passed;
      std::printf("  [PASS] Constant value (all same)\n");
      std::system(("rm -rf " + tmpDir).c_str());
    }

    // ---- Test 3: Large values (8-byte norms) -----
    {
      ++tests_run;
      std::system(("mkdir -p " + tmpDir).c_str());

      // Create test norms: 10 documents with large 8-byte values
      std::vector<int64_t> testValues;
      for (int i = 0; i < 10; i++) {
        testValues.push_back(1000000000000LL + i);
      }

      std::array<uint8_t, 16> id{};
      for (int i = 0; i < 16; ++i) id[static_cast<size_t>(i)] = static_cast<uint8_t>(i + 1);
      lucene::index::SegmentInfo::Version v{9, 7, 0};

      auto writeDir = std::make_shared<lucene::store::NIOFSDirectory>(tmpDir);
      auto segmentInfo = std::make_shared<lucene::index::SegmentInfo>(
          writeDir, v, v, "test_segment_large", 10, false,
          nullptr,  // codec
          std::map<std::string, std::string>{},
          id,
          std::map<std::string, std::string>{});

      lucene::index::FieldInfo testField = makeNormsFieldInfo("large_field", 0);
      std::vector<lucene::index::FieldInfo> fieldList;
      fieldList.push_back(testField);
      auto fieldInfos = std::make_shared<lucene::index::FieldInfos>(fieldList);

      {
        lucene::codecs::SegmentWriteState writeState(
            writeDir, segmentInfo, fieldInfos,
            lucene::store::IOContext{});

        auto consumer = std::make_unique<lucene::codecs::lucene90::Lucene90NormsConsumer>(
            writeState,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_EXTENSION,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_EXTENSION);

        auto testProducer = std::make_shared<TestNormsProducer>(testValues);
        consumer->addNormsField(testField, testProducer);
        consumer->close();
      }

      {
        lucene::codecs::SegmentReadState readState(
            writeDir, segmentInfo, fieldInfos,
            lucene::store::IOContext{});

        auto producer = std::make_unique<lucene::codecs::lucene90::Lucene90NormsProducer>(
            readState,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::DATA_EXTENSION,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_CODEC,
            lucene::codecs::lucene90::Lucene90NormsFormat::METADATA_EXTENSION);

        auto readValues = producer->getNorms(testField);

        int docCount = 0;
        for (int doc = readValues->nextDoc();
             doc != lucene::DocIdSetIterator::NO_MORE_DOCS;
             doc = readValues->nextDoc()) {
          int64_t expected = testValues[docCount];
          int64_t actual = readValues->longValue();
          if (expected != actual) {
            std::printf("  [FAIL] Large value doc %d: expected %lld, got %lld\n",
                        doc, static_cast<long long>(expected), static_cast<long long>(actual));
            producer->close();
            std::system(("rm -rf " + tmpDir).c_str());
            goto done;
          }
          docCount++;
        }

        producer->close();
      }

      writeDir->close();
      ++tests_passed;
      std::printf("  [PASS] Large values (8-byte norms)\n");
      std::system(("rm -rf " + tmpDir).c_str());
    }

  } catch (const std::exception& e) {
    std::printf("  [ERROR] Exception: %s\n", e.what());
  }

done:
  // ---- Summary ----------------------------------------------------------------
  std::printf("\ntest_norms_consumer_main: %d/%d tests passed\n",
              tests_passed, tests_run);
  return (tests_passed == tests_run) ? 0 : 1;
}
