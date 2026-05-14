#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "analysis/Analyzer.hpp"

namespace lucene::analysis::standard {

/**
 * Filters StandardTokenizer with LowerCaseFilter.
 *
 * This analyzer produces tokens with:
 * - Term text normalized to lowercase (ASCII letters)
 * - Standard Unicode text segmentation (from StandardTokenizer)
 *
 * C++ port of org.apache.lucene.analysis.standard.StandardAnalyzer
 * (Lucene 9.7.0).
 */
class StandardAnalyzer : public lucene::analysis::Analyzer {
 public:
  /** Default maximum allowed token length */
  static constexpr int32_t DEFAULT_MAX_TOKEN_LENGTH = 255;

  /** Builds an analyzer with no stop words. */
  StandardAnalyzer();

  /**
   * Set the max allowed token length. Tokens larger than this will be chopped up
   * at this token length and emitted as multiple tokens. If you need to skip such
   * large tokens, you could increase this max length, and then use LengthFilter
   * to remove long tokens. The default is DEFAULT_MAX_TOKEN_LENGTH.
   */
  void setMaxTokenLength(int32_t length) { maxTokenLength_ = length; }

  /**
   * Returns the current maximum token length.
   */
  int32_t getMaxTokenLength() const { return maxTokenLength_; }

  /**
   * Creates a new TokenStream for the given field name and input text.
   *
   * Returns: StandardTokenizer → LowerCaseFilter chain
   *
   * @param fieldName the name of the field
   * @param text the input text to tokenize
   * @return a TokenStream producing lowercase-normalized tokens
   */
  std::shared_ptr<lucene::analysis::TokenStream> tokenStream(
      const std::string& fieldName,
      const std::string& text) override;

 private:
  int32_t maxTokenLength_ = DEFAULT_MAX_TOKEN_LENGTH;
};

}  // namespace lucene::analysis::standard
