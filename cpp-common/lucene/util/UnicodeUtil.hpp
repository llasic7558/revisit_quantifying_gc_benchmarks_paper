#pragma once

#include <cstddef>
#include <cstdint>

namespace lucene::util {

class UnicodeUtil {
 public:
  static constexpr int UNI_SUR_HIGH_START = 0xD800;
  static constexpr int UNI_SUR_HIGH_END = 0xDBFF;
  static constexpr int UNI_SUR_LOW_START = 0xDC00;
  static constexpr int UNI_SUR_LOW_END = 0xDFFF;

  static int UTF8toUTF16(const uint8_t* utf8, int offset, int length, uint16_t* utf16);
  static int UTF16toUTF8(const uint16_t* utf16, int offset, int length, uint8_t* utf8);
};

}  // namespace lucene::util
