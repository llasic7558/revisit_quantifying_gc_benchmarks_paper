#include "analysis/LowerCaseFilter.hpp"

#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include <memory>

namespace lucene::analysis {

LowerCaseFilter::LowerCaseFilter(std::shared_ptr<TokenStream> input)
    : TokenFilter(input),
      termAtt_(getAttribute<lucene::analysis::tokenattributes::CharTermAttribute>()) {}

bool LowerCaseFilter::incrementToken() {
  if (!input_->incrementToken()) {
    return false;
  }

  // Convert ASCII uppercase letters to lowercase in the term buffer.
  char* buffer = termAtt_->buffer();
  int32_t len = termAtt_->length();

  for (int32_t i = 0; i < len; ++i) {
    // Check if byte is ASCII uppercase letter (0x41-0x5A: A-Z)
    unsigned char c = static_cast<unsigned char>(buffer[i]);
    if (c >= 0x41 && c <= 0x5A) {
      // Convert to lowercase by adding 0x20
      buffer[i] = static_cast<char>(c + 0x20);
    }
  }

  return true;
}

}  // namespace lucene::analysis
