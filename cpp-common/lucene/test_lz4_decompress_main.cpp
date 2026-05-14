// Phase 2 Task 21 — unit tests for LZ4::decompress.
//
// Tests are self-contained: compressed bytes are hand-crafted from the
// LZ4 format spec (as implemented by Lucene's LZ4 encoder):
//
//   Token byte: [literalLen:4 | matchLen-4:4]
//   Extended length: repeated 0xFF bytes + final byte (when nibble == 0xF)
//   Match offset: little-endian uint16  (Lucene DataOutput.writeShort)
//
// Lucene 9.x DataInput.readShort() is little-endian (LSB-first), so match offsets are
// stored LSB-first in the test vectors below.
//
// Five test cases:
//   1. All-literal block  ("hello")
//   2. Literals + non-overlapping match  ("hellohello")
//   3. Overlapping match  ("aaaaaa" with offset 1, len 5)
//   4. Extended literal length  (20 'x' bytes, nibble overflow)
//   5. Extended match length    ("AB" repeated 22 times, match len 40)

#include <cassert>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "codecs/lucene90/compressing/LZ4.hpp"
#include "store/ByteArrayDataInput.hpp"

using LZ4 = lucene::codecs::lucene90::compressing::LZ4;
using ByteArrayDataInput = lucene::store::ByteArrayDataInput;

// ---- helper ----------------------------------------------------------------

static int decompress(const std::vector<uint8_t>& compressed,
                      int decompressedLen,
                      std::vector<uint8_t>& dest,
                      int dOff) {
  ByteArrayDataInput in(compressed.data(), 0,
                        static_cast<int>(compressed.size()));
  return LZ4::decompress(in, decompressedLen, dest.data(), dOff);
}

// ============================================================================
// Test 1 — all-literal block: "hello" (5 bytes)
//
// Encoding:
//   token = 0x50  (literalLen=5, matchLen-nibble=0 means no match follows)
//   literal bytes: 'h','e','l','l','o'
//
// Note: the final sequence in an LZ4 stream has no match section.
// The decoder breaks out of the loop when dOff >= destEnd after the literals.
// ============================================================================
static int test_all_literals() {
  //   token=0x50  'h'  'e'  'l'  'l'  'o'
  std::vector<uint8_t> compressed = {0x50, 'h', 'e', 'l', 'l', 'o'};
  std::vector<uint8_t> dest(5, 0);

  int end = decompress(compressed, 5, dest, 0);
  assert(end == 5);
  assert(dest[0] == 'h');
  assert(dest[1] == 'e');
  assert(dest[2] == 'l');
  assert(dest[3] == 'l');
  assert(dest[4] == 'o');
  std::printf("  [PASS] all-literal block: \"hello\"\n");
  return 1;
}

// ============================================================================
// Test 2 — literals + non-overlapping match: "hellohello" (10 bytes)
//
// Encoding:
//   token = 0x51  (literalLen=5, matchLen-nibble=1 → matchLen = 1+4 = 5)
//   literals: 'h','e','l','l','o'
//   matchDec = 5  (little-endian uint16: 0x05 0x00)
//   → copy dest[0..5) to dest[5..10)
// ============================================================================
static int test_literals_and_match() {
  std::vector<uint8_t> compressed = {
      // token: literal_len=5, match_nibble=1
      0x51,
      // literals
      'h', 'e', 'l', 'l', 'o',
      // matchDec = 5, little-endian
      0x05, 0x00
      // no extended match length (nibble was 1, not 0xF)
  };
  std::vector<uint8_t> dest(10, 0);

  int end = decompress(compressed, 10, dest, 0);
  assert(end == 10);
  const char expected[] = "hellohello";
  for (int i = 0; i < 10; ++i) {
    assert(dest[i] == static_cast<uint8_t>(expected[i]));
  }
  std::printf("  [PASS] literals + non-overlapping match: \"hellohello\"\n");
  return 1;
}

// ============================================================================
// Test 3 — overlapping match: "aaaaaa" (6 bytes)
//
// Encoding:
//   token = 0x12  (literalLen=1, matchLen-nibble=2 → matchLen = 2+4 = 6)
//   Wait — destEnd = 6, we emit 1 literal then 6 match bytes → 7 total.
//   Adjust: matchLen-nibble=1 → matchLen=5, total output = 1+5 = 6. ✓
//
//   token = 0x11  (literalLen=1, matchLen-nibble=1 → matchLen=5)
//   literals: 'a'
//   matchDec = 1  (little-endian: 0x01 0x00)
//   → dest[1..6) = dest[0..5) with offset 1 (overlapping: ref advances
//     with dOff, so each copied byte is the previous one)
// ============================================================================
static int test_overlapping_match() {
  std::vector<uint8_t> compressed = {
      // token: literal_len=1, match_nibble=1 → matchLen=5
      0x11,
      // literal
      'a',
      // matchDec=1 little-endian
      0x01, 0x00
  };
  std::vector<uint8_t> dest(6, 0);

  int end = decompress(compressed, 6, dest, 0);
  assert(end == 6);
  for (int i = 0; i < 6; ++i) {
    assert(dest[i] == 'a');
  }
  std::printf("  [PASS] overlapping match: \"aaaaaa\"\n");
  return 1;
}

// ============================================================================
// Test 4 — extended literal length: 20 'x' bytes
//
// literalLen = 20.  Token literal nibble = 0xF (15).
// Extension: 20 - 15 = 5 remaining → one byte with value 5 (< 0xFF).
//
//   token = 0xF0  (literalLen-nibble=0xF, match-nibble=0 → no match)
//   extension byte = 5
//   20 literal 'x' bytes
// ============================================================================
static int test_extended_literal_length() {
  std::vector<uint8_t> compressed;
  compressed.push_back(0xF0);   // token: literal nibble=0xF, match nibble=0
  compressed.push_back(5);      // extension: 15 + 5 = 20 literals
  for (int i = 0; i < 20; ++i) compressed.push_back('x');

  std::vector<uint8_t> dest(20, 0);
  int end = decompress(compressed, 20, dest, 0);
  assert(end == 20);
  for (int i = 0; i < 20; ++i) assert(dest[i] == 'x');
  std::printf("  [PASS] extended literal length (20 'x' bytes)\n");
  return 1;
}

// ============================================================================
// Test 5 — extended match length
//
// Input: "AB" repeated 22 times = 44 bytes.
// Encoding:
//   First, 4 literal bytes "ABAB" (the minimum to anchor the match).
//   Then a match of length 40 back at offset 2, repeating "AB".
//
//   matchLen = 40.  matchLen - MIN_MATCH = 36.
//   match-nibble = 0xF (15).  Extension: 36 - 15 = 21 → one byte 21.
//
//   token = 0x4F  (literal_len=4, match_nibble=0xF)
//   literals: 'A','B','A','B'
//   matchDec = 2, little-endian: 0x02 0x00
//   extension: 21
//
//   Total output: 4 + 40 = 44 bytes = "AB" * 22.
// ============================================================================
static int test_extended_match_length() {
  std::vector<uint8_t> compressed = {
      // token: literal_len=4, match_nibble=0xF
      0x4F,
      // literals
      'A', 'B', 'A', 'B',
      // matchDec=2 little-endian
      0x02, 0x00,
      // extension: matchLen = MIN_MATCH + 15 + 21 = 4+15+21 = 40
      21
  };
  std::vector<uint8_t> dest(44, 0);
  int end = decompress(compressed, 44, dest, 0);
  assert(end == 44);
  for (int i = 0; i < 44; ++i) {
    assert(dest[i] == (i % 2 == 0 ? 'A' : 'B'));
  }
  std::printf("  [PASS] extended match length (\"AB\"*22, matchLen=40)\n");
  return 1;
}

// ============================================================================
// Test 6 — dOff != 0 (non-zero write offset)
//
// Write "hello" starting at dest[3].  dest[0..3) untouched.
// ============================================================================
static int test_nonzero_doff() {
  std::vector<uint8_t> compressed = {0x50, 'h', 'e', 'l', 'l', 'o'};
  std::vector<uint8_t> dest(8, 0xFF);

  int end = decompress(compressed, 5, dest, 3);
  assert(end == 8);
  // prefix untouched
  assert(dest[0] == 0xFF);
  assert(dest[1] == 0xFF);
  assert(dest[2] == 0xFF);
  // written region
  assert(dest[3] == 'h');
  assert(dest[4] == 'e');
  assert(dest[5] == 'l');
  assert(dest[6] == 'l');
  assert(dest[7] == 'o');
  std::printf("  [PASS] non-zero dOff (write at offset 3)\n");
  return 1;
}

// ============================================================================
// main
// ============================================================================
int main() {
  int tests_run    = 0;
  int tests_passed = 0;

  tests_run += 1; tests_passed += test_all_literals();
  tests_run += 1; tests_passed += test_literals_and_match();
  tests_run += 1; tests_passed += test_overlapping_match();
  tests_run += 1; tests_passed += test_extended_literal_length();
  tests_run += 1; tests_passed += test_extended_match_length();
  tests_run += 1; tests_passed += test_nonzero_doff();

  std::printf("\ntest_lz4_decompress_main: %d/%d tests passed\n",
              tests_passed, tests_run);
  return (tests_passed == tests_run) ? 0 : 1;
}
