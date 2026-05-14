#include "index/NoMergePolicy.hpp"
#include "index/MergePolicy.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      failures++; \
    } \
  } while (0)

// Minimal mock IndexWriter for Phase 7 testing
class MockIndexWriter {};

int main() {
  using namespace lucene::index;

  // Test 1: INSTANCE() is non-null
  {
    auto policy = NoMergePolicy::INSTANCE();
    CHECK(policy != nullptr);
  }

  // Test 2: INSTANCE() returns the same pointer (singleton)
  {
    auto p1 = NoMergePolicy::INSTANCE();
    auto p2 = NoMergePolicy::INSTANCE();
    CHECK(p1 == p2);
  }

  // Create a mock writer for testing
  MockIndexWriter mockWriter;

  // Test 3: findMerges returns nullptr
  {
    auto policy = NoMergePolicy::INSTANCE();
    auto result = policy->findMerges(
        MergePolicy::MergeTrigger::SEGMENT_FLUSH,
        nullptr,  // nullptr for SegmentInfos in Phase 7 test
        reinterpret_cast<IndexWriter&>(mockWriter)
    );
    CHECK(result == nullptr);
  }

  // Test 4: findForcedMerges returns nullptr
  {
    auto policy = NoMergePolicy::INSTANCE();
    auto result = policy->findForcedMerges(nullptr, 10, reinterpret_cast<IndexWriter&>(mockWriter));
    CHECK(result == nullptr);
  }

  // Test 5: findForcedDeletesMerges returns nullptr
  {
    auto policy = NoMergePolicy::INSTANCE();
    auto result = policy->findForcedDeletesMerges(nullptr, reinterpret_cast<IndexWriter&>(mockWriter));
    CHECK(result == nullptr);
  }

  if (failures) {
    std::fprintf(stderr, "\n%d failure(s)\n", failures);
    return 1;
  }
  std::fprintf(stderr, "OK\n");
  return 0;
}
