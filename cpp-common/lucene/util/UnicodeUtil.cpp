#include "UnicodeUtil.hpp"

namespace lucene::util {

int UnicodeUtil::UTF8toUTF16(const uint8_t* utf8, int offset, int length, uint16_t* utf16) {
  int out = 0;
  int end = offset + length;
  int i = offset;
  while (i < end) {
    uint8_t b = utf8[i++];
    if (b < 0x80) {
      utf16[out++] = b;
    } else if (b < 0xC0) {
      utf16[out++] = 0xFFFD;
    } else if (b < 0xE0) {
      uint32_t cp = (static_cast<uint32_t>(b & 0x1F) << 6) |
                    static_cast<uint32_t>(utf8[i++] & 0x3F);
      utf16[out++] = static_cast<uint16_t>(cp);
    } else if (b < 0xF0) {
      uint32_t cp = (static_cast<uint32_t>(b & 0x0F) << 12) |
                    (static_cast<uint32_t>(utf8[i] & 0x3F) << 6) |
                    static_cast<uint32_t>(utf8[i + 1] & 0x3F);
      i += 2;
      utf16[out++] = static_cast<uint16_t>(cp);
    } else {
      uint32_t cp = (static_cast<uint32_t>(b & 0x07) << 18) |
                    (static_cast<uint32_t>(utf8[i] & 0x3F) << 12) |
                    (static_cast<uint32_t>(utf8[i + 1] & 0x3F) << 6) |
                    static_cast<uint32_t>(utf8[i + 2] & 0x3F);
      i += 3;
      cp -= 0x10000;
      utf16[out++] = static_cast<uint16_t>(0xD800 | (cp >> 10));
      utf16[out++] = static_cast<uint16_t>(0xDC00 | (cp & 0x3FF));
    }
  }
  return out;
}

int UnicodeUtil::UTF16toUTF8(const uint16_t* utf16, int offset, int length, uint8_t* utf8) {
  int out = 0;
  int end = offset + length;
  int i = offset;
  while (i < end) {
    uint32_t cp = utf16[i++];
    if (cp >= UNI_SUR_HIGH_START && cp <= UNI_SUR_HIGH_END && i < end) {
      uint32_t low = utf16[i++];
      cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
    }
    if (cp < 0x80) {
      utf8[out++] = static_cast<uint8_t>(cp);
    } else if (cp < 0x800) {
      utf8[out++] = static_cast<uint8_t>(0xC0 | (cp >> 6));
      utf8[out++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      utf8[out++] = static_cast<uint8_t>(0xE0 | (cp >> 12));
      utf8[out++] = static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F));
      utf8[out++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
    } else {
      utf8[out++] = static_cast<uint8_t>(0xF0 | (cp >> 18));
      utf8[out++] = static_cast<uint8_t>(0x80 | ((cp >> 12) & 0x3F));
      utf8[out++] = static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3F));
      utf8[out++] = static_cast<uint8_t>(0x80 | (cp & 0x3F));
    }
  }
  return out;
}

}  // namespace lucene::util
