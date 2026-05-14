#include "analysis/WhitespaceAnalyzer.hpp"
#include "analysis/TokenStream.hpp"
#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include "analysis/tokenattributes/OffsetAttribute.hpp"
#include "analysis/tokenattributes/PositionIncrementAttribute.hpp"

#include <cctype>
#include <memory>
#include <string>

namespace lucene::analysis {

// Concrete TokenStream implementation scoped to this translation unit.
// Splits input on ASCII whitespace and lowercases each token.
// Uses AttributeSource-based API: all state is stored in registered attributes.
class WhitespaceTokenStream : public TokenStream {
 public:
  explicit WhitespaceTokenStream(const std::string& text)
      : text_(text),
        pos_(0),
        termAttr_(addAttribute<tokenattributes::CharTermAttribute>()),
        offsetAttr_(addAttribute<tokenattributes::OffsetAttribute>()),
        posIncrAttr_(addAttribute<tokenattributes::PositionIncrementAttribute>()) {}

  void reset() override {
    TokenStream::reset();
    pos_ = 0;
  }

  bool incrementToken() override {
    clearAttributes();

    // Skip leading whitespace
    while (pos_ < text_.size() &&
           std::isspace(static_cast<unsigned char>(text_[pos_]))) {
      ++pos_;
    }

    // End of stream
    if (pos_ >= text_.size()) {
      return false;
    }

    // Mark start of token
    int32_t start = static_cast<int32_t>(pos_);

    // Collect token characters (non-whitespace), lowercasing as we go
    termAttr_->setEmpty();
    while (pos_ < text_.size() &&
           !std::isspace(static_cast<unsigned char>(text_[pos_]))) {
      termAttr_->append(
          static_cast<char>(std::tolower(static_cast<unsigned char>(text_[pos_]))));
      ++pos_;
    }

    int32_t end = static_cast<int32_t>(pos_);

    offsetAttr_->setOffset(start, end);
    posIncrAttr_->setPositionIncrement(1);

    return true;
  }

  void close() override {}

 private:
  std::string text_;  // own a copy of the text
  size_t pos_{0};
  std::shared_ptr<tokenattributes::CharTermAttribute> termAttr_;
  std::shared_ptr<tokenattributes::OffsetAttribute> offsetAttr_;
  std::shared_ptr<tokenattributes::PositionIncrementAttribute> posIncrAttr_;
};

std::shared_ptr<TokenStream> WhitespaceAnalyzer::tokenStream(
    const std::string& /* fieldName */,
    const std::string& text) {
  return std::make_shared<WhitespaceTokenStream>(text);
}

}  // namespace lucene::analysis
