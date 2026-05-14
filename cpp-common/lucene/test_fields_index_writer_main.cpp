// Test for FieldsIndexWriter and DirectMonotonicWriter round-trip.
// Phase 4 Task 10.

#include <iostream>
#include <memory>
#include <cassert>
#include <cstdint>
#include <vector>
#include <filesystem>

#include "codecs/lucene90/compressing/FieldsIndexWriter.hpp"
#include "codecs/lucene90/compressing/FieldsIndexReader.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IOContext.hpp"
#include "store/IndexInput.hpp"
#include "store/IndexOutput.hpp"
#include "index/SegmentInfo.hpp"

namespace fs = std::filesystem;

int main() {
  try {
    // Create a temporary directory for this test
    fs::path tmpDir = fs::temp_directory_path() / "test_fields_index_writer";
    fs::remove_all(tmpDir);  // Clean up any previous run
    fs::create_directories(tmpDir);

    // Open a NIOFSDirectory at the temp location
    lucene::store::NIOFSDirectory dir(tmpDir.string());

    // Test parameters
    const std::string segmentName = "_0";
    const std::string suffix = "";
    const std::string extension = "fdx";
    const std::string codecName = "TestFieldsIndex";
    uint8_t id16[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    const int blockShift = 4;  // 16 docs per block
    const lucene::store::IOContext ioContext;

    // =========================================================================
    // Phase 1: Write the index with FieldsIndexWriter
    // =========================================================================
    std::vector<int> chunkDocCounts;
    std::vector<int64_t> chunkStartPointers;

    // Simulate 5 chunks with known doc counts and start pointers
    int totalDocs = 0;
    int64_t filePointer = 0;

    // Chunk 0: 10 docs, starts at 0
    chunkDocCounts.push_back(10);
    chunkStartPointers.push_back(0);
    filePointer += 512;
    totalDocs += 10;

    // Chunk 1: 15 docs, starts at 512
    chunkDocCounts.push_back(15);
    chunkStartPointers.push_back(512);
    filePointer += 768;
    totalDocs += 15;

    // Chunk 2: 12 docs, starts at 1280
    chunkDocCounts.push_back(12);
    chunkStartPointers.push_back(1280);
    filePointer += 640;
    totalDocs += 12;

    // Chunk 3: 18 docs, starts at 1920
    chunkDocCounts.push_back(18);
    chunkStartPointers.push_back(1920);
    filePointer += 1024;
    totalDocs += 18;

    // Chunk 4: 8 docs, starts at 2944
    chunkDocCounts.push_back(8);
    chunkStartPointers.push_back(2944);
    filePointer += 384;
    totalDocs += 8;

    // Final maxPointer (end of file)
    int64_t maxPointer = filePointer;

    // Create metadata and data outputs for testing
    const std::string metaFileName = segmentName + ".fdm";
    const std::string dataFileName = segmentName + ".fdd";

    auto metaOut = dir.createOutput(metaFileName, ioContext);
    auto dataOut = dir.createOutput(dataFileName, ioContext);

    {
      // Write index data
      lucene::codecs::lucene90::compressing::FieldsIndexWriter writer(
          dir, segmentName, suffix, extension, codecName, id16, blockShift, ioContext);

      for (size_t i = 0; i < chunkDocCounts.size(); ++i) {
        writer.writeIndex(chunkDocCounts[i], chunkStartPointers[i]);
      }

      writer.finish(totalDocs, maxPointer, *metaOut);
    }

    metaOut->close();
    dataOut->close();

    // =========================================================================
    // Phase 2: Read the index back with FieldsIndexReader
    // =========================================================================
    auto metaIn = dir.openInput(metaFileName, ioContext);

    // Need to reference metaIn as IndexInput (base class)
    lucene::store::IndexInput& metaInRef = *metaIn;
    lucene::codecs::lucene90::compressing::FieldsIndexReader reader(
        dir, segmentName, suffix, extension, codecName, id16, metaInRef);

    // =========================================================================
    // Phase 3: Verify correctness
    // =========================================================================
    std::cout << "Testing FieldsIndexWriter round-trip..." << std::endl;

    // Verify we can query for doc 0 (first doc of chunk 0)
    assert(reader.getStartPointer(0) == 0);
    std::cout << "  Doc 0: startPointer = " << reader.getStartPointer(0) << " (expected 0)" << std::endl;

    // Verify we can query for doc 10 (first doc of chunk 1)
    assert(reader.getStartPointer(10) == 512);
    std::cout << "  Doc 10: startPointer = " << reader.getStartPointer(10) << " (expected 512)" << std::endl;

    // Verify we can query for doc 25 (first doc of chunk 2)
    assert(reader.getStartPointer(25) == 1280);
    std::cout << "  Doc 25: startPointer = " << reader.getStartPointer(25) << " (expected 1280)" << std::endl;

    // Verify we can query for doc 37 (first doc of chunk 3)
    assert(reader.getStartPointer(37) == 1920);
    std::cout << "  Doc 37: startPointer = " << reader.getStartPointer(37) << " (expected 1920)" << std::endl;

    // Verify we can query for doc 55 (first doc of chunk 4)
    assert(reader.getStartPointer(55) == 2944);
    std::cout << "  Doc 55: startPointer = " << reader.getStartPointer(55) << " (expected 2944)" << std::endl;

    // Verify maxPointer
    assert(reader.getMaxPointer() == maxPointer);
    std::cout << "  Max pointer: " << reader.getMaxPointer() << " (expected " << maxPointer << ")" << std::endl;

    // Test some docs in the middle of chunks
    assert(reader.getStartPointer(5) == 0);   // Still in chunk 0
    assert(reader.getStartPointer(12) == 512); // In chunk 1
    assert(reader.getStartPointer(30) == 1280); // In chunk 2
    assert(reader.getStartPointer(50) == 1920); // In chunk 3

    std::cout << "  Middle docs verified" << std::endl;

    reader.close();
    metaIn->close();

    // Cleanup
    dir.close();
    fs::remove_all(tmpDir);

    std::cout << "✓ All FieldsIndexWriter tests passed!" << std::endl;
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "Test failed: " << e.what() << std::endl;
    return 1;
  }
}
