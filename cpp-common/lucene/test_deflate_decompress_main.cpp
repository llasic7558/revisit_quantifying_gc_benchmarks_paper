// Phase 2 Task 22 — unit tests for DeflateDecompressor.
//
// Strategy: build the on-disk format that Lucene's DeflateWithPresetDictCompressor
// would write, then verify our decompressor round-trips correctly.
//
// On-disk layout per chunk:
//   dictLength   : VInt
//   blockLength  : VInt
//   dict segment : VInt(compressedLen) + raw-deflate bytes   (may be 0)
//   sub-block 0  : VInt(compressedLen) + raw-deflate bytes
//   sub-block 1  : ...
//
// "Raw deflate" = RFC 1951 with no zlib header (inflateInit2 windowBits=-15,
// deflateInit2 windowBits=-15).
//
// Tests:
//   1. No-dict, single sub-block, full decompress  ("Hello, World!")
//   2. No-dict, single sub-block, windowed decompress (offset+length)
//   3. No-dict, two sub-blocks, full decompress
//   4. Dict + single sub-block, full decompress

#include <cassert>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include <zlib.h>

#include "codecs/lucene90/compressing/DeflateDecompressor.hpp"
#include "store/ByteArrayDataInput.hpp"

using Decompressor = lucene::codecs::lucene90::compressing::DeflateDecompressor;
using ByteArrayDataInput = lucene::store::ByteArrayDataInput;

// ============================================================================
// Helpers
// ============================================================================

// Write a VInt (unsigned, little-endian base-128) into buf.
static void write_vint(std::vector<uint8_t>& buf, int v) {
  assert(v >= 0);
  unsigned u = static_cast<unsigned>(v);
  while (u > 0x7F) {
    buf.push_back(static_cast<uint8_t>((u & 0x7F) | 0x80));
    u >>= 7;
  }
  buf.push_back(static_cast<uint8_t>(u));
}

// Compress `src[0..len)` using raw deflate (nowrap) into `dst`.
// Returns the number of compressed bytes.
static int raw_deflate(const uint8_t* src, int len,
                       std::vector<uint8_t>& dst,
                       const uint8_t* dict = nullptr,
                       int dictLen = 0) {
  dst.resize(static_cast<size_t>(len + 64));  // output can be larger for tiny inputs

  z_stream zs{};
  // windowBits = -15 → raw deflate
  int ret = deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15,
                         8, Z_DEFAULT_STRATEGY);
  if (ret != Z_OK) throw std::runtime_error("deflateInit2 failed");

  if (dict != nullptr && dictLen > 0) {
    ret = deflateSetDictionary(&zs, dict, static_cast<uInt>(dictLen));
    if (ret != Z_OK) {
      deflateEnd(&zs);
      throw std::runtime_error("deflateSetDictionary failed");
    }
  }

  zs.next_in  = const_cast<uint8_t*>(src);
  zs.avail_in = static_cast<uInt>(len);
  zs.next_out = dst.data();
  zs.avail_out = static_cast<uInt>(dst.size());

  ret = deflate(&zs, Z_FINISH);
  deflateEnd(&zs);

  if (ret != Z_STREAM_END) {
    throw std::runtime_error("deflate did not finish: ret=" + std::to_string(ret));
  }

  const int compressed_len = static_cast<int>(zs.total_out);
  dst.resize(static_cast<size_t>(compressed_len));
  return compressed_len;
}

// Build a complete chunk buffer in the on-disk format.
//   dict_bytes : the uncompressed dictionary (may be empty)
//   blocks     : list of uncompressed sub-block byte arrays
static std::vector<uint8_t> build_chunk(
    const std::vector<uint8_t>& dict_bytes,
    const std::vector<std::vector<uint8_t>>& blocks) {
  std::vector<uint8_t> buf;

  const int dictLength  = static_cast<int>(dict_bytes.size());
  // blockLength = size of each sub-block (use first block's size, or 0)
  const int blockLength = blocks.empty() ? 0 : static_cast<int>(blocks[0].size());

  write_vint(buf, dictLength);
  write_vint(buf, blockLength);

  // Dictionary segment
  std::vector<uint8_t> tmp;
  if (dictLength > 0) {
    raw_deflate(dict_bytes.data(), dictLength, tmp);
  }
  // Even if dictLength==0 we write a compressedLen=0 VInt to match Java format.
  // Java's doDecompress writes VInt(totalCount) and then the bytes; if len==0
  // it writes VInt(0) and returns early.
  write_vint(buf, static_cast<int>(tmp.size()));
  buf.insert(buf.end(), tmp.begin(), tmp.end());

  // Sub-blocks (each compressed with the dictionary if present)
  for (const auto& block : blocks) {
    tmp.clear();
    if (dictLength > 0) {
      raw_deflate(block.data(), static_cast<int>(block.size()), tmp,
                  dict_bytes.data(), dictLength);
    } else {
      raw_deflate(block.data(), static_cast<int>(block.size()), tmp);
    }
    write_vint(buf, static_cast<int>(tmp.size()));
    buf.insert(buf.end(), tmp.begin(), tmp.end());
  }

  return buf;
}

// ============================================================================
// Test 1 — no dict, single sub-block, full decompress
// ============================================================================
static int test_single_block_full() {
  const std::string s = "Hello, World!";
  const int len = static_cast<int>(s.size());

  std::vector<uint8_t> original(s.begin(), s.end());
  auto chunk = build_chunk({}, {original});

  ByteArrayDataInput in(chunk.data(), 0, static_cast<int>(chunk.size()));

  std::vector<uint8_t> dest(static_cast<size_t>(len), 0);
  Decompressor dec;
  dec.decompress(in, len, 0, len, dest.data(), 0);

  assert(std::memcmp(dest.data(), s.data(), static_cast<size_t>(len)) == 0);
  std::printf("  [PASS] no-dict single block full: \"%s\"\n", s.c_str());
  return 1;
}

// ============================================================================
// Test 2 — no dict, single sub-block, windowed decompress (offset=7, length=5)
// ============================================================================
static int test_single_block_windowed() {
  const std::string s = "Hello, World!";  // 13 bytes; [7..12) = "World"
  const int len = static_cast<int>(s.size());

  std::vector<uint8_t> original(s.begin(), s.end());
  auto chunk = build_chunk({}, {original});

  ByteArrayDataInput in(chunk.data(), 0, static_cast<int>(chunk.size()));

  const int offset = 7;
  const int wlen   = 5;  // "World"
  std::vector<uint8_t> dest(static_cast<size_t>(wlen), 0);
  Decompressor dec;
  dec.decompress(in, len, offset, wlen, dest.data(), 0);

  const std::string expected = "World";
  assert(std::memcmp(dest.data(), expected.data(), static_cast<size_t>(wlen)) == 0);
  std::printf("  [PASS] no-dict single block windowed: offset=%d len=%d → \"%s\"\n",
              offset, wlen, expected.c_str());
  return 1;
}

// ============================================================================
// Test 3 — no dict, two sub-blocks, full decompress
// ============================================================================
static int test_two_blocks_full() {
  // Split "ABCDEFGHIJ" across two blocks of 5 bytes each.
  std::vector<uint8_t> block0 = {'A', 'B', 'C', 'D', 'E'};
  std::vector<uint8_t> block1 = {'F', 'G', 'H', 'I', 'J'};
  const int len = 10;

  auto chunk = build_chunk({}, {block0, block1});

  ByteArrayDataInput in(chunk.data(), 0, static_cast<int>(chunk.size()));

  std::vector<uint8_t> dest(static_cast<size_t>(len), 0);
  Decompressor dec;
  dec.decompress(in, len, 0, len, dest.data(), 0);

  const std::string expected = "ABCDEFGHIJ";
  assert(std::memcmp(dest.data(), expected.data(), static_cast<size_t>(len)) == 0);
  std::printf("  [PASS] no-dict two blocks full: \"%s\"\n", expected.c_str());
  return 1;
}

// ============================================================================
// Test 4 — dict + single sub-block, full decompress
// ============================================================================
static int test_with_dict() {
  // Dictionary: "ABCDEF" (6 bytes); sub-block: "ABCDEFGH" (8 bytes).
  // The sub-block overlaps the dict so compression benefits from the preset.
  std::vector<uint8_t> dict = {'A', 'B', 'C', 'D', 'E', 'F'};
  std::vector<uint8_t> block = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H'};

  // originalLength includes the dict bytes + sub-block bytes.
  const int originalLength = static_cast<int>(dict.size() + block.size());

  auto chunk = build_chunk(dict, {block});

  ByteArrayDataInput in(chunk.data(), 0, static_cast<int>(chunk.size()));

  std::vector<uint8_t> dest(static_cast<size_t>(originalLength), 0);
  Decompressor dec;
  dec.decompress(in, originalLength, 0, originalLength, dest.data(), 0);

  // Expected: dict bytes followed by block bytes.
  std::vector<uint8_t> expected;
  expected.insert(expected.end(), dict.begin(), dict.end());
  expected.insert(expected.end(), block.begin(), block.end());

  assert(std::memcmp(dest.data(), expected.data(),
                     static_cast<size_t>(originalLength)) == 0);
  std::printf("  [PASS] dict + single block full: dictLen=%d blockLen=%d\n",
              static_cast<int>(dict.size()), static_cast<int>(block.size()));
  return 1;
}

// ============================================================================
// Test 5 — non-zero dOff
// ============================================================================
static int test_nonzero_doff() {
  const std::string s = "ZZZ";
  const int len = static_cast<int>(s.size());

  std::vector<uint8_t> original(s.begin(), s.end());
  auto chunk = build_chunk({}, {original});

  ByteArrayDataInput in(chunk.data(), 0, static_cast<int>(chunk.size()));

  std::vector<uint8_t> dest(static_cast<size_t>(len + 2), 0xFF);
  Decompressor dec;
  dec.decompress(in, len, 0, len, dest.data(), 2);

  assert(dest[0] == 0xFF);
  assert(dest[1] == 0xFF);
  assert(dest[2] == 'Z');
  assert(dest[3] == 'Z');
  assert(dest[4] == 'Z');
  std::printf("  [PASS] non-zero dOff (write at offset 2)\n");
  return 1;
}

// ============================================================================
// main
// ============================================================================
int main() {
  int tests_run    = 0;
  int tests_passed = 0;

  tests_run += 1; tests_passed += test_single_block_full();
  tests_run += 1; tests_passed += test_single_block_windowed();
  tests_run += 1; tests_passed += test_two_blocks_full();
  tests_run += 1; tests_passed += test_with_dict();
  tests_run += 1; tests_passed += test_nonzero_doff();

  std::printf("\ntest_deflate_decompress_main: %d/%d tests passed\n",
              tests_passed, tests_run);
  return (tests_passed == tests_run) ? 0 : 1;
}
