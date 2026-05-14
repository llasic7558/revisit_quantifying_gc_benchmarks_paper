#include "analysis/standard/StandardTokenizer.hpp"

#include <istream>
#include <sstream>
#include <stdexcept>
#include <memory>

#include "analysis/CharacterUtils.hpp"

namespace lucene::analysis::standard {

// Static token type names indexed by token-type code from StandardTokenizerImpl.
const char* const StandardTokenizer::TOKEN_TYPES[] = {
    "<ALPHANUM>",
    "<NUM>",
    "<SOUTHEAST_ASIAN>",
    "<IDEOGRAPHIC>",
    "<HIRAGANA>",
    "<KATAKANA>",
    "<HANGUL>",
    "<EMOJI>"
};

StandardTokenizer::StandardTokenizer() {
  init();
}

StandardTokenizer::StandardTokenizer(std::shared_ptr<lucene::util::AttributeFactory> factory)
    : Tokenizer(factory) {
  init();
}

void StandardTokenizer::init() {
  scanner_ = std::make_unique<StandardTokenizerImpl>();
  termAtt_ = addAttribute<lucene::analysis::tokenattributes::CharTermAttribute>();
  offsetAtt_ = addAttribute<lucene::analysis::tokenattributes::OffsetAttribute>();
  posIncrAtt_ = addAttribute<lucene::analysis::tokenattributes::PositionIncrementAttribute>();
  typeAtt_ = addAttribute<lucene::analysis::tokenattributes::TypeAttribute>();
}

void StandardTokenizer::setMaxTokenLength(int32_t length) {
  if (length < 1) {
    throw std::invalid_argument("maxTokenLength must be greater than zero");
  }
  if (length > MAX_TOKEN_LENGTH_LIMIT) {
    throw std::invalid_argument("maxTokenLength may not exceed " + std::to_string(MAX_TOKEN_LENGTH_LIMIT));
  }
  if (length != maxTokenLength_) {
    maxTokenLength_ = length;
    scanner_->setBufferSize(length);
  }
}

bool StandardTokenizer::incrementToken() {
  clearAttributes();
  skippedPositions_ = 0;

  while (true) {
    int32_t tokenType = scanner_->getNextToken();

    if (tokenType == StandardTokenizerImpl::YYEOF) {
      return false;
    }

    if (scanner_->yylength() <= maxTokenLength_) {
      // Copy token text from UTF-16 scanner to UTF-8 CharTermAttribute.
      int32_t len = scanner_->yylength();
      char16_t buffer[1024];  // Temporary UTF-16 buffer for token text.
      scanner_->copyText(buffer, 1024);

      std::string utf8Text;
      utf16ToUtf8(buffer, len, utf8Text);
      termAtt_->copyBuffer(utf8Text.data(), 0, static_cast<int32_t>(utf8Text.size()));

      // Set position increment.
      posIncrAtt_->setPositionIncrement(skippedPositions_ + 1);

      // Set offset: scanner returns UTF-16 offsets, no correction needed for Phase 6.
      int32_t start = scanner_->yychar();
      offsetAtt_->setOffset(start, start + scanner_->yylength());

      // Set token type.
      typeAtt_->setType(TOKEN_TYPES[tokenType]);

      return true;
    } else {
      // Token too long: skip and continue.
      skippedPositions_++;
    }
  }
}

void StandardTokenizer::end() {
  Tokenizer::end();

  // Set final offset.
  int32_t finalOffset = scanner_->yychar() + scanner_->yylength();
  offsetAtt_->setOffset(finalOffset, finalOffset);

  // Adjust position increment for any skipped tokens.
  posIncrAtt_->setPositionIncrement(posIncrAtt_->getPositionIncrement() + skippedPositions_);
}

void StandardTokenizer::reset() {
  Tokenizer::reset();

  // Read entire input into UTF-16 buffer.
  utf16Buffer_.clear();
  if (input_) {
    // Use CharacterUtils to fill the buffer incrementally.
    CharacterUtils::CharacterBuffer charBuf(8192);
    while (CharacterUtils::fill(charBuf, *input_, 8192)) {
      int32_t len = charBuf.getLength();
      const char16_t* buf = charBuf.getBuffer() + charBuf.getOffset();
      utf16Buffer_.insert(utf16Buffer_.end(), buf, buf + len);
    }
    // Handle remaining data in buffer after last fill.
    int32_t len = charBuf.getLength();
    if (len > 0) {
      const char16_t* buf = charBuf.getBuffer() + charBuf.getOffset();
      utf16Buffer_.insert(utf16Buffer_.end(), buf, buf + len);
    }
  }

  // Reset scanner with the UTF-16 buffer.
  scanner_->yyreset();
  scanner_->setInput(utf16Buffer_.data(), static_cast<int32_t>(utf16Buffer_.size()));

  skippedPositions_ = 0;
}

void StandardTokenizer::close() {
  Tokenizer::close();
}

void StandardTokenizer::utf16ToUtf8(const char16_t* src, int32_t srcLen, std::string& out) {
  out.clear();
  for (int32_t i = 0; i < srcLen; ) {
    int32_t cp = src[i++];

    // Handle surrogate pair.
    if (cp >= 0xD800 && cp <= 0xDBFF && i < srcLen) {
      int32_t low = src[i++];
      if (low >= 0xDC00 && low <= 0xDFFF) {
        cp = ((cp - 0xD800) << 10) + (low - 0xDC00) + 0x10000;
      }
    }

    // Encode to UTF-8.
    if (cp <= 0x7F) {
      out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
      out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }
}

}  // namespace lucene::analysis::standard
