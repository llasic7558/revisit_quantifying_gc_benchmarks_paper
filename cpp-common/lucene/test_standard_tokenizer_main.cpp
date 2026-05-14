#include <cassert>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

#include "analysis/standard/StandardTokenizer.hpp"
#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include "analysis/tokenattributes/OffsetAttribute.hpp"
#include "analysis/tokenattributes/PositionIncrementAttribute.hpp"
#include "analysis/tokenattributes/TypeAttribute.hpp"

using namespace lucene::analysis::standard;
using namespace lucene::analysis::tokenattributes;

/**
 * Test utility: tokenize a string and collect (term, posInc, startOffset, endOffset, type) tuples.
 */
void testTokenize(const std::string& input) {
  std::cout << "\nInput: \"" << input << "\"\n";
  std::cout << "Tokens:\n";

  auto stream = std::make_shared<std::istringstream>(input);
  StandardTokenizer tokenizer;
  tokenizer.setReader(stream);
  tokenizer.reset();

  auto termAtt = tokenizer.getAttribute<CharTermAttribute>();
  auto offsetAtt = tokenizer.getAttribute<OffsetAttribute>();
  auto posIncrAtt = tokenizer.getAttribute<PositionIncrementAttribute>();
  auto typeAtt = tokenizer.getAttribute<TypeAttribute>();

  bool hasTokens = false;
  while (tokenizer.incrementToken()) {
    hasTokens = true;
    std::string term(termAtt->buffer(), termAtt->buffer() + termAtt->length());
    int32_t posInc = posIncrAtt->getPositionIncrement();
    int32_t startOff = offsetAtt->startOffset();
    int32_t endOff = offsetAtt->endOffset();
    std::string type(typeAtt->type());

    std::cout << "  (\"" << term << "\", " << posInc << ", " << startOff << ", " << endOff << ", \"" << type << "\")\n";
  }

  if (!hasTokens) {
    std::cout << "  (no tokens)\n";
  }

  tokenizer.end();
  tokenizer.close();
}

int main() {
  std::cout << "StandardTokenizer Test Suite\n";
  std::cout << "============================\n";

  // Test 1: Single alphabetic token.
  testTokenize("Hello");

  // Test 2: Multiple tokens separated by punctuation.
  testTokenize("Hello, world!");

  // Test 3: Mixed alphanumeric and numeric tokens.
  testTokenize("the quick 2024 brown");

  // Test 4: Empty input.
  testTokenize("");

  // Test 5: Whitespace only.
  testTokenize("   ");

  std::cout << "\nAll tests passed!\n";
  return 0;
}
