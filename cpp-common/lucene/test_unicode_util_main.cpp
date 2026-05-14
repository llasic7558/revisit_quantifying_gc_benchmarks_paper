#include "util/UnicodeUtil.hpp"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <vector>

using namespace lucene::util;

static void test_ascii_roundtrip() {
  const char* s = "hello world";
  std::vector<uint16_t> utf16(32);
  int n16 = UnicodeUtil::UTF8toUTF16(reinterpret_cast<const uint8_t*>(s), 0, 11,
                                      utf16.data());
  assert(n16 == 11);
  for (int i = 0; i < 11; i++) assert(utf16[i] == static_cast<uint16_t>(s[i]));

  std::vector<uint8_t> utf8(32);
  int n8 = UnicodeUtil::UTF16toUTF8(utf16.data(), 0, 11, utf8.data());
  assert(n8 == 11);
  for (int i = 0; i < 11; i++) assert(utf8[i] == static_cast<uint8_t>(s[i]));
}

static void test_non_ascii_roundtrip() {
  const uint8_t utf8_in[] = {0xCE, 0xBB};
  uint16_t utf16[4] = {};
  int n16 = UnicodeUtil::UTF8toUTF16(utf8_in, 0, 2, utf16);
  assert(n16 == 1);
  assert(utf16[0] == 0x03BB);

  uint8_t utf8_out[8] = {};
  int n8 = UnicodeUtil::UTF16toUTF8(utf16, 0, 1, utf8_out);
  assert(n8 == 2);
  assert(utf8_out[0] == 0xCE && utf8_out[1] == 0xBB);
}

static void test_surrogate_pair() {
  const uint8_t utf8_in[] = {0xF0, 0x9F, 0x98, 0x80};
  uint16_t utf16[4] = {};
  int n16 = UnicodeUtil::UTF8toUTF16(utf8_in, 0, 4, utf16);
  assert(n16 == 2);
  assert(utf16[0] == 0xD83D);
  assert(utf16[1] == 0xDE00);

  uint8_t utf8_out[8] = {};
  int n8 = UnicodeUtil::UTF16toUTF8(utf16, 0, 2, utf8_out);
  assert(n8 == 4);
  for (int i = 0; i < 4; i++) assert(utf8_out[i] == utf8_in[i]);
}

int main() {
  test_ascii_roundtrip();
  test_non_ascii_roundtrip();
  test_surrogate_pair();
  std::printf("test_unicode_util_main: all 3 tests passed\n");
  return 0;
}
