#pragma once

#include <cstdint>
#include <istream>
#include <vector>

namespace lucene::analysis {

/**
 * Utility class for working with Unicode code points and UTF-16 character buffers.
 *
 * Provides conversion between code points and char16_t sequences (UTF-16 encoding),
 * handling surrogate pairs for code points outside the BMP (Basic Multilingual Plane).
 *
 * C++ port of org.apache.lucene.analysis.CharacterUtils (Lucene 9.7.0).
 * Note: Reads UTF-8 from std::istream and converts to char16_t (UTF-16) buffer.
 * Currently supports ASCII fast-path and BMP-only Unicode (no non-BMP surrogates in
 * input stream, but correctly encodes them in UTF-16 output).
 */
class CharacterUtils {
 public:
  CharacterUtils() = delete;  // no instantiation

  /**
   * Returns the code point at the given index in the UTF-16 buffer.
   * If the character at index is a high surrogate, this method advances past the
   * low surrogate and returns the combined code point.
   *
   * @param seq the UTF-16 character buffer
   * @param index the starting index (will be used to read, but reference not modified)
   * @param limit the upper bound (exclusive) for reading from seq
   * @return the code point at the given index
   */
  static int32_t codePointAt(const char16_t* seq, int32_t index, int32_t limit);

  /**
   * Writes the UTF-16 representation of the given code point to the destination buffer.
   *
   * @param codePoint the Unicode code point to encode
   * @param dest the destination buffer (must have capacity for at least 2 char16_t)
   * @param destOff the offset in dest to write to
   * @return the number of char16_t written (1 for BMP, 2 for code points > 0xFFFF)
   */
  static int32_t toChars(int32_t codePoint, char16_t* dest, int32_t destOff);

  /**
   * Converts a UTF-16 character sequence to an array of code points.
   *
   * @param src the source UTF-16 buffer
   * @param srcOff the starting offset in src
   * @param srcLen the number of char16_t to process
   * @param dest the destination code point array (must be large enough)
   * @param destOff the starting offset in dest
   * @return the number of code points written to dest
   */
  static int32_t toCodePoints(const char16_t* src, int32_t srcOff, int32_t srcLen,
                               int32_t* dest, int32_t destOff);

  /**
   * A simple buffer for holding UTF-16 characters read from an input stream.
   * Used by tokenizers to manage incremental character reading.
   */
  class CharacterBuffer {
   public:
    /**
     * Creates a CharacterBuffer with the given capacity.
     *
     * @param capacity the size of the internal char16_t buffer (must be >= 2)
     */
    explicit CharacterBuffer(int32_t capacity);

    ~CharacterBuffer() = default;

    /**
     * Returns the internal char16_t buffer.
     */
    char16_t* getBuffer() { return buffer_.data(); }

    /**
     * Returns the offset within the buffer where valid data starts.
     */
    int32_t getOffset() const { return offset_; }

    /**
     * Returns the number of valid char16_t in the buffer starting from offset.
     */
    int32_t getLength() const { return length_; }

    /**
     * Returns the absolute character position in the stream at buffer start.
     */
    int64_t getStartPosition() const { return startPosition_; }

    /**
     * Resets the buffer to empty state (offset=0, length=0, startPosition=0).
     */
    void reset();

   private:
    std::vector<char16_t> buffer_;
    int32_t offset_ = 0;
    int32_t length_ = 0;
    int64_t startPosition_ = 0;
    char16_t lastTrailingHighSurrogate_ = 0;

    friend class CharacterUtils;
  };

  /**
   * Fills the CharacterBuffer with characters read from the given input stream.
   *
   * Reads UTF-8 bytes, converts to code points, and encodes as UTF-16 into the buffer.
   * Ensures surrogate pairs are not split at buffer boundaries: if the last char
   * would be a high surrogate, it is saved for the next fill call.
   *
   * @param buffer the buffer to fill
   * @param reader the input stream to read UTF-8 from
   * @param numChars the maximum number of char16_t to read
   * @return true if numChars were successfully read, false if EOF reached
   */
  static bool fill(CharacterBuffer& buffer, std::istream& reader, int32_t numChars);

  /**
   * Convenience overload that fills with the full buffer capacity.
   *
   * @param buffer the buffer to fill
   * @param reader the input stream to read from
   * @return true if the buffer is completely filled, false if EOF reached
   */
  static bool fill(CharacterBuffer& buffer, std::istream& reader);
};

}  // namespace lucene::analysis
