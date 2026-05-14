#pragma once

#include <memory>
#include <string>

namespace lucene::analysis {

class TokenStream;

// Abstract base class for text analyzers.
// Converts field text into a stream of tokens.
class Analyzer {
 public:
  virtual ~Analyzer();

  // Returns a TokenStream for the given field name and text.
  virtual std::shared_ptr<TokenStream> tokenStream(
      const std::string& fieldName,
      const std::string& text) = 0;
};

}  // namespace lucene::analysis
