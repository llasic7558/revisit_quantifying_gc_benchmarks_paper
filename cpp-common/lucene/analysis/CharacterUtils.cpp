#include "CharacterUtils.hpp"

#include <algorithm>
#include <stdexcept>

namespace lucene::analysis {

// Surrogate pair constants from Unicode standard
constexpr int32_t MIN_HIGH_SURROGATE = 0xD800;
constexpr int32_t MAX_HIGH_SURROGATE = 0xDBFF;
constexpr int32_t MIN_LOW_SURROGATE = 0xDC00;
constexpr int32_t MAX_LOW_SURROGATE = 0xDFFF;
constexpr int32_t MIN_SUPPLEMENTARY = 0x10000;

int32_t CharacterUtils::codePointAt(const char16_t* seq, int32_t index, int32_t limit) {
  int32_t ch = seq[index];

  // Check if it's a high surrogate
  if (ch >= MIN_HIGH_SURROGATE && ch <= MAX_HIGH_SURROGATE && index + 1 < limit) {
    int32_t low = seq[index + 1];
    if (low >= MIN_LOW_SURROGATE && low <= MAX_LOW_SURROGATE) {
      // Valid surrogate pair: combine them into a code point
      return 0x10000 + (((ch - MIN_HIGH_SURROGATE) << 10) | (low - MIN_LOW_SURROGATE));
    }
  }

  // Single char16_t (BMP code point)
  return ch;
}

int32_t CharacterUtils::toChars(int32_t codePoint, char16_t* dest, int32_t destOff) {
  if (codePoint < 0 || codePoint > 0x10FFFF) {
    throw std::out_of_range("Invalid code point: " + std::to_string(codePoint));
  }

  if (codePoint <= 0xFFFF) {
    // BMP code point fits in one char16_t
    dest[destOff] = static_cast<char16_t>(codePoint);
    return 1;
  } else {
    // Non-BMP code point requires a surrogate pair
    int32_t adjusted = codePoint - MIN_SUPPLEMENTARY;
    dest[destOff] = static_cast<char16_t>(MIN_HIGH_SURROGATE + ((adjusted >> 10) & 0x3FF));
    dest[destOff + 1] = static_cast<char16_t>(MIN_LOW_SURROGATE + (adjusted & 0x3FF));
    return 2;
  }
}

int32_t CharacterUtils::toCodePoints(const char16_t* src, int32_t srcOff, int32_t srcLen,
                                      int32_t* dest, int32_t destOff) {
  if (srcLen < 0) {
    throw std::invalid_argument("srcLen must be >= 0");
  }

  int32_t codePointCount = 0;
  for (int32_t i = 0; i < srcLen; ) {
    int32_t cp = codePointAt(src, srcOff + i, srcOff + srcLen);
    // Check if it's a high surrogate (means we have a 2-char sequence)
    int32_t charCount = (cp > 0xFFFF) ? 2 : 1;
    dest[destOff + codePointCount++] = cp;
    i += charCount;
  }
  return codePointCount;
}

// Helper to decode a single UTF-8 code point from the stream
static int32_t decodeUtf8(std::istream& reader) {
  int32_t b0 = reader.get();
  if (b0 < 0) return -1;  // EOF

  if ((b0 & 0x80) == 0) {
    // 1-byte UTF-8 sequence (ASCII)
    return b0;
  } else if ((b0 & 0xE0) == 0xC0) {
    // 2-byte UTF-8 sequence
    int32_t b1 = reader.get();
    if (b1 < 0) return -1;  // Incomplete
    return ((b0 & 0x1F) << 6) | (b1 & 0x3F);
  } else if ((b0 & 0xF0) == 0xE0) {
    // 3-byte UTF-8 sequence
    int32_t b1 = reader.get();
    int32_t b2 = reader.get();
    if (b1 < 0 || b2 < 0) return -1;  // Incomplete
    return ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
  } else if ((b0 & 0xF8) == 0xF0) {
    // 4-byte UTF-8 sequence
    int32_t b1 = reader.get();
    int32_t b2 = reader.get();
    int32_t b3 = reader.get();
    if (b1 < 0 || b2 < 0 || b3 < 0) return -1;  // Incomplete
    return ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
  }

  return -1;  // Malformed UTF-8
}

CharacterUtils::CharacterBuffer::CharacterBuffer(int32_t capacity) {
  if (capacity < 2) {
    throw std::invalid_argument("capacity must be >= 2");
  }
  buffer_.resize(capacity);
}

void CharacterUtils::CharacterBuffer::reset() {
  offset_ = 0;
  length_ = 0;
  startPosition_ = 0;
  lastTrailingHighSurrogate_ = 0;
}

bool CharacterUtils::fill(CharacterBuffer& buffer, std::istream& reader, int32_t numChars) {
  if (numChars < 2 || numChars > static_cast<int32_t>(buffer.buffer_.size())) {
    throw std::invalid_argument("numChars must be >= 2 and <= buffer size");
  }

  char16_t* charBuffer = buffer.buffer_.data();
  buffer.offset_ = 0;
  int32_t offset = 0;

  // Restore any saved high surrogate from the previous call
  if (buffer.lastTrailingHighSurrogate_ != 0) {
    charBuffer[0] = buffer.lastTrailingHighSurrogate_;
    buffer.lastTrailingHighSurrogate_ = 0;
    offset = 1;
  }

  // Read UTF-8 code points and encode as UTF-16
  int32_t written = 0;
  while (offset + written < numChars) {
    int32_t codePoint = decodeUtf8(reader);
    if (codePoint < 0) {
      // EOF or error
      break;
    }

    // Encode the code point to UTF-16
    int32_t charCount = CharacterUtils::toChars(codePoint, charBuffer, offset + written);
    written += charCount;

    // Check if we'd exceed the buffer
    if (offset + written >= numChars) {
      // Check if we need to save a high surrogate for next call
      // If the last character is a high surrogate and we're at capacity, save it
      if (charCount == 2 && offset + written > numChars) {
        // We overflowed with a 2-char sequence; back up the second char
        buffer.lastTrailingHighSurrogate_ = charBuffer[offset + written - 1];
        written--;
      } else if (charCount == 1 && offset + written == numChars &&
                 codePoint >= MIN_HIGH_SURROGATE && codePoint <= MAX_HIGH_SURROGATE) {
        // Single high surrogate at buffer boundary, save for next call
        buffer.lastTrailingHighSurrogate_ = charBuffer[offset + written - 1];
        written--;
      }
      break;
    }
  }

  buffer.length_ = offset + written;
  bool result = (buffer.length_ == numChars);

  // If the last char is a high surrogate and we're at full capacity, save it
  if (buffer.length_ == numChars && buffer.length_ > 0) {
    char16_t lastChar = charBuffer[buffer.length_ - 1];
    if (lastChar >= MIN_HIGH_SURROGATE && lastChar <= MAX_HIGH_SURROGATE) {
      buffer.lastTrailingHighSurrogate_ = lastChar;
      --buffer.length_;
    }
  }

  return result;
}

bool CharacterUtils::fill(CharacterBuffer& buffer, std::istream& reader) {
  return fill(buffer, reader, static_cast<int32_t>(buffer.buffer_.size()));
}

}  // namespace lucene::analysis
