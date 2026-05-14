#pragma once

#include <memory>
#include <string>

#include "analysis/Analyzer.hpp"

namespace lucene::analysis {

// Concrete Analyzer that splits input on ASCII whitespace and lowercases.
//
// Tokenization:
// - Splits on ' ', '\t', '\n', '\r', '\f'
// - Lowercases via ASCII tolower
// - positionIncrement = 1 for all tokens
// - startOffset = byte offset of first char
// - endOffset = byte offset of one-past-last char
class WhitespaceAnalyzer : public Analyzer {
 public:
  std::shared_ptr<TokenStream> tokenStream(
      const std::string& fieldName,
      const std::string& text) override;
};

}  // namespace lucene::analysis
