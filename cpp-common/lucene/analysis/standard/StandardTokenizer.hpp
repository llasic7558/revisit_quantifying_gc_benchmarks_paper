#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <stdexcept>

#include "analysis/Tokenizer.hpp"
#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include "analysis/tokenattributes/OffsetAttribute.hpp"
#include "analysis/tokenattributes/PositionIncrementAttribute.hpp"
#include "analysis/tokenattributes/TypeAttribute.hpp"
#include "analysis/standard/StandardTokenizerImpl.hpp"

namespace lucene::analysis::standard {

/**
 * A grammar-based tokenizer constructed with JFlex.
 *
 * This class implements the Word Break rules from the Unicode Text Segmentation algorithm, as
 * specified in Unicode Standard Annex #29.
 *
 * C++ port of org.apache.lucene.analysis.standard.StandardTokenizer (Lucene 9.7.0).
 */
class StandardTokenizer : public lucene::analysis::Tokenizer {
 public:
  /** Absolute maximum sized token */
  static constexpr int32_t MAX_TOKEN_LENGTH_LIMIT = 1024 * 1024;

  /** String token types that correspond to token type int constants */
  static const char* const TOKEN_TYPES[];

  /**
   * Creates a new instance of the StandardTokenizer.
   * Attaches the input to the newly created scanner.
   */
  StandardTokenizer();

  /**
   * Creates a new StandardTokenizer with a given AttributeFactory.
   */
  explicit StandardTokenizer(std::shared_ptr<lucene::util::AttributeFactory> factory);

  ~StandardTokenizer() override = default;

  /**
   * Set the max allowed token length. Tokens larger than this will be chopped up
   * at this token length and emitted as multiple tokens. If you need to skip such
   * large tokens, you could increase this max length, and then use LengthFilter to
   * remove long tokens.
   *
   * @throws std::invalid_argument if the given length is outside of the range [1, MAX_TOKEN_LENGTH_LIMIT].
   */
  void setMaxTokenLength(int32_t length);

  /**
   * Returns the current maximum token length.
   */
  int32_t getMaxTokenLength() const { return maxTokenLength_; }

  /**
   * Consumes and returns the next token. Implements the token generation loop
   * with skip-on-too-long semantics.
   */
  bool incrementToken() override;

  /**
   * Called after the last token has been consumed.
   * Sets final offset and adjusts skipped position increments.
   */
  void end() override;

  /**
   * Resets the tokenizer to process a new input stream.
   * Must be called after setReader() and before consuming tokens.
   */
  void reset() override;

  /**
   * Releases the input stream.
   */
  void close() override;

 private:
  int32_t skippedPositions_ = 0;
  int32_t maxTokenLength_ = 255;  // Lucene default for StandardAnalyzer
  std::unique_ptr<StandardTokenizerImpl> scanner_;

  // Cached attribute pointers (resolved in init()).
  std::shared_ptr<lucene::analysis::tokenattributes::CharTermAttribute> termAtt_;
  std::shared_ptr<lucene::analysis::tokenattributes::OffsetAttribute> offsetAtt_;
  std::shared_ptr<lucene::analysis::tokenattributes::PositionIncrementAttribute> posIncrAtt_;
  std::shared_ptr<lucene::analysis::tokenattributes::TypeAttribute> typeAtt_;

  // UTF-16 buffer filled from input stream.
  std::vector<char16_t> utf16Buffer_;

  // Initialize scanner and attribute pointers.
  void init();

  // Helper: transcode UTF-16 to UTF-8.
  static void utf16ToUtf8(const char16_t* src, int32_t srcLen, std::string& out);
};

}  // namespace lucene::analysis::standard
