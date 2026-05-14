// Phase 7 Task 3 test: IndexFileDeleter
//
// Strategy: create a temp directory with placeholder files, verify incRef/decRef
// refcounting, and checkpoint deletion logic.
//
// We test:
// 1. incRef/decRef of file lists
// 2. Refcount tracking
// 3. checkpoint() behavior: incRef new, decRef old, clean up unreferenced codec files
// 4. isCodecFile() pattern matching

#include "index/IndexFileDeleter.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IOContext.hpp"
#include "store/IndexOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <unistd.h>
#include <vector>
#include <algorithm>

namespace fs = std::filesystem;
using namespace lucene::store;
using namespace lucene::index;

// Helper: create a temporary directory
std::string createTempDir() {
  // Use system tmp + a unique name based on PID
  std::string tmpPath = fs::temp_directory_path().string() + "/ifd_test_" +
                        std::to_string(getpid()) + "_" + std::to_string(time(nullptr));
  fs::create_directories(tmpPath);
  return tmpPath;
}

// Helper: create an empty file in directory
void createEmptyFile(std::shared_ptr<Directory> dir, const std::string& fileName) {
  IOContext ctx;
  auto output = dir->createOutput(fileName, ctx);
  output->close();
}

// Helper: check file exists
bool fileExists(std::shared_ptr<Directory> dir, const std::string& fileName) {
  try {
    auto files = dir->listAll();
    return std::find(files.begin(), files.end(), fileName) != files.end();
  } catch (...) {
    return false;
  }
}

// Test 1: basic incRef/decRef
void test_basic_refcounting() {
  printf("Test 1: basic incRef/decRef...\n");

  std::string tmpPath = createTempDir();
  auto dir = std::make_shared<NIOFSDirectory>(tmpPath);

  // Create some empty files
  createEmptyFile(dir, "_0.si");
  createEmptyFile(dir, "_0.fnm");
  createEmptyFile(dir, "_0.tim");
  createEmptyFile(dir, "segments_1");

  // Create IndexFileDeleter with nullptr SegmentInfos (test-only)
  IndexFileDeleter deleter(dir, nullptr);

  // incRef the files
  std::vector<std::string> filesToRef = {"_0.si", "_0.fnm", "_0.tim", "segments_1"};
  deleter.incRef(filesToRef);

  // Should have 4 referenced files
  assert(deleter.getNumReferenced() == 4);
  printf("  ✓ incRef: 4 files referenced\n");

  // Decref one file
  deleter.decRef({"_0.si"});

  // _0.si should be deleted, 3 remain
  assert(deleter.getNumReferenced() == 3);
  assert(!fileExists(dir, "_0.si"));
  assert(fileExists(dir, "_0.fnm"));
  printf("  ✓ decRef: _0.si deleted, others remain\n");

  // Decref all remaining
  deleter.decRef({"_0.fnm", "_0.tim", "segments_1"});
  assert(deleter.getNumReferenced() == 0);
  assert(!fileExists(dir, "_0.fnm"));
  assert(!fileExists(dir, "_0.tim"));
  assert(!fileExists(dir, "segments_1"));
  printf("  ✓ decRef: all files deleted\n");

  dir->close();
  fs::remove_all(tmpPath);
}

// Test 2: multiple refcounts
void test_multiple_refcounts() {
  printf("Test 2: multiple refcounts...\n");

  std::string tmpPath = createTempDir();
  auto dir = std::make_shared<NIOFSDirectory>(tmpPath);

  createEmptyFile(dir, "_0.fnm");

  IndexFileDeleter deleter(dir, nullptr);

  // incRef the same file multiple times
  deleter.incRef({"_0.fnm"});
  deleter.incRef({"_0.fnm"});
  assert(deleter.getNumReferenced() == 1);  // Still tracked as 1 key
  printf("  ✓ double incRef: file still tracked\n");

  // First decRef: file should still exist (refcount becomes 1)
  deleter.decRef({"_0.fnm"});
  assert(fileExists(dir, "_0.fnm"));
  printf("  ✓ first decRef: file still exists\n");

  // Second decRef: file should be deleted (refcount becomes 0)
  deleter.decRef({"_0.fnm"});
  assert(!fileExists(dir, "_0.fnm"));
  assert(deleter.getNumReferenced() == 0);
  printf("  ✓ second decRef: file deleted\n");

  dir->close();
  fs::remove_all(tmpPath);
}

// Test 3: codec file pattern matching
void test_codec_file_patterns() {
  printf("Test 3: codec file pattern matching...\n");

  std::string tmpPath = createTempDir();
  auto dir = std::make_shared<NIOFSDirectory>(tmpPath);

  // Create various files
  createEmptyFile(dir, "_0.si");          // codec: starts with _
  createEmptyFile(dir, "_1.fnm");         // codec: starts with _
  createEmptyFile(dir, "segments_1");     // codec: starts with segments
  createEmptyFile(dir, "segments.gen");   // codec: starts with segments
  createEmptyFile(dir, "pending_segments_2");  // codec: starts with pending_segments
  createEmptyFile(dir, "unrelated.txt");  // NOT codec
  createEmptyFile(dir, "write.lock");     // NOT codec

  IndexFileDeleter deleter(dir, nullptr);

  // incRef only the non-codec files
  deleter.incRef({"unrelated.txt", "write.lock"});

  // checkpoint with empty segments (will trigger cleanup)
  deleter.checkpoint(nullptr);

  // Codec files should be deleted (no refcount)
  assert(!fileExists(dir, "_0.si"));
  assert(!fileExists(dir, "_1.fnm"));
  assert(!fileExists(dir, "segments_1"));
  assert(!fileExists(dir, "segments.gen"));
  assert(!fileExists(dir, "pending_segments_2"));
  printf("  ✓ codec files deleted\n");

  // Non-codec files should still exist (not deleted by codec cleanup)
  assert(fileExists(dir, "unrelated.txt"));
  assert(fileExists(dir, "write.lock"));
  printf("  ✓ non-codec files preserved\n");

  dir->close();
  fs::remove_all(tmpPath);
}

// Test 4: checkpoint behavior
void test_checkpoint() {
  printf("Test 4: checkpoint behavior...\n");

  std::string tmpPath = createTempDir();
  auto dir = std::make_shared<NIOFSDirectory>(tmpPath);

  // Create files for old and new commits
  createEmptyFile(dir, "_0.fnm");  // old only
  createEmptyFile(dir, "_1.fnm");  // new only
  createEmptyFile(dir, "segments_1");  // old
  createEmptyFile(dir, "segments_2");  // new

  IndexFileDeleter deleter(dir, nullptr);

  // Simulate old commit: incRef old files
  deleter.incRef({"_0.fnm", "segments_1"});
  assert(deleter.getNumReferenced() == 2);
  printf("  ✓ old commit incRef'd\n");

  // Simulate new commit: checkpoint with new files
  // checkpoint will:
  // 1. incRef(new files) - but we can't easily create SegmentInfos, so we do decRef old + manual incRef
  // 2. decRef(old files)
  // 3. cleanup
  deleter.decRef({"_0.fnm", "segments_1"});
  deleter.incRef({"_1.fnm", "segments_2"});

  // Clean up unreferenced codec files
  deleter.checkpoint(nullptr);

  // Old files should be deleted
  assert(!fileExists(dir, "_0.fnm"));
  assert(!fileExists(dir, "segments_1"));
  printf("  ✓ old files deleted\n");

  // New files should still exist
  assert(fileExists(dir, "_1.fnm"));
  assert(fileExists(dir, "segments_2"));
  printf("  ✓ new files preserved\n");

  dir->close();
  fs::remove_all(tmpPath);
}

// Test 5: close() cleans up
void test_close() {
  printf("Test 5: close() behavior...\n");

  std::string tmpPath = createTempDir();
  auto dir = std::make_shared<NIOFSDirectory>(tmpPath);

  createEmptyFile(dir, "_0.fnm");
  createEmptyFile(dir, "_1.fnm");

  IndexFileDeleter deleter(dir, nullptr);

  // incRef _0.fnm and simulate it being tracked in currentSegments
  deleter.incRef({"_0.fnm"});

  // Close should decRef currentSegments_ (nullptr in this case, so no effect)
  // But we can verify that _0.fnm still exists because it still has refcount 1
  deleter.close();

  // After close(), currentSegments is cleared, but _0.fnm still exists
  // because decRef of nullptr doesn't do anything
  assert(fileExists(dir, "_0.fnm"));
  printf("  ✓ close() completed without error\n");

  dir->close();
  fs::remove_all(tmpPath);
}

int main() {
  printf("=== IndexFileDeleter Tests ===\n\n");

  try {
    test_basic_refcounting();
    printf("\n");

    test_multiple_refcounts();
    printf("\n");

    test_codec_file_patterns();
    printf("\n");

    test_checkpoint();
    printf("\n");

    test_close();
    printf("\n");

    printf("=== All tests passed ===\n");
    return 0;
  } catch (const std::exception& e) {
    fprintf(stderr, "Test failed with exception: %s\n", e.what());
    return 1;
  }
}
