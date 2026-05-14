#include <cassert>
#include <sstream>
#include <iostream>

#include "analysis/CharacterUtils.hpp"

using lucene::analysis::CharacterUtils;

void test_toChars_ascii() {
  char16_t dest[2];
  int32_t written = CharacterUtils::toChars(0x41, dest, 0);
  assert(written == 1);
  assert(dest[0] == 0x41);  // 'A'
  std::cout << "✓ test_toChars_ascii" << std::endl;
}

void test_toChars_emoji() {
  char16_t dest[2];
  int32_t written = CharacterUtils::toChars(0x1F600, dest, 0);
  assert(written == 2);
  assert(dest[0] == 0xD83D);  // High surrogate for emoji
  assert(dest[1] == 0xDE00);  // Low surrogate for emoji
  std::cout << "✓ test_toChars_emoji" << std::endl;
}

void test_codePointAt_ascii() {
  char16_t buffer[] = {0x41, 0x42};  // 'AB'
  int32_t cp = CharacterUtils::codePointAt(buffer, 0, 2);
  assert(cp == 0x41);
  std::cout << "✓ test_codePointAt_ascii" << std::endl;
}

void test_codePointAt_surrogate_pair() {
  char16_t buffer[] = {0xD83D, 0xDE00};  // Emoji surrogate pair
  int32_t cp = CharacterUtils::codePointAt(buffer, 0, 2);
  assert(cp == 0x1F600);
  std::cout << "✓ test_codePointAt_surrogate_pair" << std::endl;
}

void test_toCodePoints() {
  // Test sequence: 'A' (0x41), emoji (surrogate pair 0xD83D 0xDE00), 'B' (0x42)
  char16_t src[] = {0x41, 0xD83D, 0xDE00, 0x42};
  int32_t dest[4];
  int32_t count = CharacterUtils::toCodePoints(src, 0, 4, dest, 0);
  assert(count == 3);
  assert(dest[0] == 0x41);       // 'A'
  assert(dest[1] == 0x1F600);    // Emoji
  assert(dest[2] == 0x42);       // 'B'
  std::cout << "✓ test_toCodePoints" << std::endl;
}

void test_fill_ascii() {
  std::istringstream stream("Hello");
  CharacterUtils::CharacterBuffer buffer(16);
  bool result = CharacterUtils::fill(buffer, stream, 5);
  assert(result == true);
  assert(buffer.getLength() == 5);
  char16_t* buf = buffer.getBuffer();
  assert(buf[0] == 'H');
  assert(buf[1] == 'e');
  assert(buf[2] == 'l');
  assert(buf[3] == 'l');
  assert(buf[4] == 'o');
  std::cout << "✓ test_fill_ascii" << std::endl;
}

void test_fill_emoji() {
  // UTF-8 for emoji 🦀 (U+1F980): F0 9F A6 80
  std::istringstream stream("\xF0\x9F\xA6\x80");
  CharacterUtils::CharacterBuffer buffer(16);
  CharacterUtils::fill(buffer, stream, 2);
  assert(buffer.getLength() == 2);  // Surrogate pair
  char16_t* buf = buffer.getBuffer();
  // Check it's a valid surrogate pair
  assert(buf[0] >= 0xD800 && buf[0] <= 0xDBFF);  // High surrogate
  assert(buf[1] >= 0xDC00 && buf[1] <= 0xDFFF);  // Low surrogate
  // Verify it decodes back to the codepoint
  int32_t cp = CharacterUtils::codePointAt(buf, 0, 2);
  assert(cp == 0x1F980);
  std::cout << "✓ test_fill_emoji" << std::endl;
}

void test_fill_mixed() {
  // "H" (ASCII) + emoji + "i" (ASCII)
  std::istringstream stream("H\xF0\x9F\xA6\x80i");
  CharacterUtils::CharacterBuffer buffer(16);
  CharacterUtils::fill(buffer, stream, 5);
  assert(buffer.getLength() == 4);  // 'H' + emoji(2 chars) + 'i'
  char16_t* buf = buffer.getBuffer();
  assert(buf[0] == 'H');
  // buf[1] and buf[2] form the emoji surrogate pair
  assert(buf[3] == 'i');
  std::cout << "✓ test_fill_mixed" << std::endl;
}

void test_characterBuffer_reset() {
  CharacterUtils::CharacterBuffer buffer(16);
  buffer.getBuffer()[0] = 'A';
  assert(buffer.getLength() == 0);  // Uninitialized
  buffer.reset();
  assert(buffer.getOffset() == 0);
  assert(buffer.getLength() == 0);
  assert(buffer.getStartPosition() == 0);
  std::cout << "✓ test_characterBuffer_reset" << std::endl;
}

void test_fill_partial_eof() {
  std::istringstream stream("Hi");
  CharacterUtils::CharacterBuffer buffer(16);
  bool result = CharacterUtils::fill(buffer, stream, 5);
  assert(!result);  // EOF, didn't fill 5 chars
  assert(buffer.getLength() == 2);  // But got the 2 available chars
  std::cout << "✓ test_fill_partial_eof" << std::endl;
}

int main() {
  try {
    test_toChars_ascii();
    test_toChars_emoji();
    test_codePointAt_ascii();
    test_codePointAt_surrogate_pair();
    test_toCodePoints();
    test_fill_ascii();
    test_fill_emoji();
    test_fill_mixed();
    test_characterBuffer_reset();
    test_fill_partial_eof();

    std::cout << "\nAll tests passed!" << std::endl;
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "Test failed with exception: " << e.what() << std::endl;
    return 1;
  }
}
