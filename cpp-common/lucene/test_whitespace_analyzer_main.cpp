#include <cassert>
#include <iostream>
#include <memory>
#include <string>

#include "analysis/Analyzer.hpp"
#include "analysis/TokenStream.hpp"
#include "analysis/WhitespaceAnalyzer.hpp"
#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include "analysis/tokenattributes/OffsetAttribute.hpp"
#include "analysis/tokenattributes/PositionIncrementAttribute.hpp"

using namespace lucene::analysis;
using namespace lucene::analysis::tokenattributes;

// Helper: get term string from stream's CharTermAttribute
static std::string getTerm(TokenStream* stream) {
  auto attr = stream->getAttribute<CharTermAttribute>();
  assert(attr != nullptr && "CharTermAttribute not registered");
  return std::string(attr->buffer(), static_cast<size_t>(attr->length()));
}

static int32_t getPosIncr(TokenStream* stream) {
  auto attr = stream->getAttribute<PositionIncrementAttribute>();
  assert(attr != nullptr && "PositionIncrementAttribute not registered");
  return attr->getPositionIncrement();
}

static int32_t getStartOffset(TokenStream* stream) {
  auto attr = stream->getAttribute<OffsetAttribute>();
  assert(attr != nullptr && "OffsetAttribute not registered");
  return attr->startOffset();
}

static int32_t getEndOffset(TokenStream* stream) {
  auto attr = stream->getAttribute<OffsetAttribute>();
  assert(attr != nullptr && "OffsetAttribute not registered");
  return attr->endOffset();
}

int main() {
  std::cout << "Testing WhitespaceAnalyzer..." << std::endl;

  // Test 1: Empty string — no tokens
  {
    std::cout << "Test 1: Empty string — no tokens" << std::endl;
    auto analyzer = std::make_shared<WhitespaceAnalyzer>();
    auto stream = analyzer->tokenStream("field", "");

    stream->reset();
    assert(stream->incrementToken() == false);
    std::cout << "  PASS: Empty string produces no tokens" << std::endl;
  }

  // Test 2: Single word
  {
    std::cout << "Test 2: Single word \"hello\"" << std::endl;
    auto analyzer = std::make_shared<WhitespaceAnalyzer>();
    auto stream = analyzer->tokenStream("field", "hello");

    stream->reset();

    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "hello");
    assert(getPosIncr(stream.get()) == 1);
    assert(getStartOffset(stream.get()) == 0);
    assert(getEndOffset(stream.get()) == 5);

    assert(stream->incrementToken() == false);
    std::cout << "  PASS: Single word tokenized correctly" << std::endl;
  }

  // Test 3: Multiple words with spaces
  {
    std::cout << "Test 3: Multiple words \"the quick brown fox\"" << std::endl;
    auto analyzer = std::make_shared<WhitespaceAnalyzer>();
    auto stream = analyzer->tokenStream("field", "the quick brown fox");

    stream->reset();

    // "the" at [0,3)
    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "the");
    assert(getPosIncr(stream.get()) == 1);
    assert(getStartOffset(stream.get()) == 0);
    assert(getEndOffset(stream.get()) == 3);

    // "quick" at [4,9)
    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "quick");
    assert(getPosIncr(stream.get()) == 1);
    assert(getStartOffset(stream.get()) == 4);
    assert(getEndOffset(stream.get()) == 9);

    // "brown" at [10,15)
    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "brown");
    assert(getPosIncr(stream.get()) == 1);
    assert(getStartOffset(stream.get()) == 10);
    assert(getEndOffset(stream.get()) == 15);

    // "fox" at [16,19)
    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "fox");
    assert(getPosIncr(stream.get()) == 1);
    assert(getStartOffset(stream.get()) == 16);
    assert(getEndOffset(stream.get()) == 19);

    // End of stream
    assert(stream->incrementToken() == false);
    std::cout << "  PASS: Multiple words tokenized correctly" << std::endl;
  }

  // Test 4: Lowercasing and mixed whitespace
  {
    std::cout << "Test 4: Lowercasing and mixed whitespace \"  Hello\\tWorld\\n\"" << std::endl;
    auto analyzer = std::make_shared<WhitespaceAnalyzer>();
    auto stream = analyzer->tokenStream("field", "  Hello\tWorld\n");

    stream->reset();

    // "hello" at [2,7) — skip leading spaces, lowercase
    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "hello");
    assert(getPosIncr(stream.get()) == 1);
    assert(getStartOffset(stream.get()) == 2);
    assert(getEndOffset(stream.get()) == 7);

    // "world" at [8,13) — skip tab, lowercase
    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "world");
    assert(getPosIncr(stream.get()) == 1);
    assert(getStartOffset(stream.get()) == 8);
    assert(getEndOffset(stream.get()) == 13);

    assert(stream->incrementToken() == false);
    std::cout << "  PASS: Lowercasing and whitespace handled correctly" << std::endl;
  }

  // Test 5: Idempotence at end of stream
  {
    std::cout << "Test 5: Idempotence at end of stream" << std::endl;
    auto analyzer = std::make_shared<WhitespaceAnalyzer>();
    auto stream = analyzer->tokenStream("field", "hello");

    stream->reset();

    assert(stream->incrementToken() == true);  // Get first token
    assert(stream->incrementToken() == false); // End of stream

    // Calling incrementToken() again should still return false
    assert(stream->incrementToken() == false);
    assert(stream->incrementToken() == false);

    std::cout << "  PASS: incrementToken() is idempotent at end" << std::endl;
  }

  // Test 6: reset() restarts the stream
  {
    std::cout << "Test 6: reset() restarts the stream" << std::endl;
    auto analyzer = std::make_shared<WhitespaceAnalyzer>();
    auto stream = analyzer->tokenStream("field", "hello world");

    stream->reset();

    // First pass: get both tokens
    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "hello");

    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "world");

    assert(stream->incrementToken() == false);

    // Second pass: reset and verify we can read again
    stream->reset();

    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "hello");

    assert(stream->incrementToken() == true);
    assert(getTerm(stream.get()) == "world");

    assert(stream->incrementToken() == false);

    std::cout << "  PASS: reset() properly restarts the stream" << std::endl;
  }

  // Test 7: All ASCII whitespace characters
  {
    std::cout << "Test 7: All ASCII whitespace characters" << std::endl;
    // ' ' (space), '\t' (tab), '\n' (newline), '\r' (carriage return), '\f' (form feed)
    auto analyzer = std::make_shared<WhitespaceAnalyzer>();
    auto stream = analyzer->tokenStream("field", "one two\tthree\nfour\rfive\fsix");

    stream->reset();

    std::string expected[] = {"one", "two", "three", "four", "five", "six"};
    int idx = 0;
    while (stream->incrementToken() && idx < 6) {
      std::string term = getTerm(stream.get());
      if (term != expected[idx]) {
        std::cout << "  Token " << idx << " mismatch: got \"" << term
                  << "\" but expected \"" << expected[idx] << "\"" << std::endl;
      }
      assert(term == expected[idx]);
      assert(getPosIncr(stream.get()) == 1);
      ++idx;
    }

    // Ensure we got exactly 6 tokens and stream is now exhausted
    assert(idx == 6);
    assert(stream->incrementToken() == false);
    std::cout << "  PASS: All whitespace characters handled correctly" << std::endl;
  }

  // Test 8: Close does not crash
  {
    std::cout << "Test 8: close() method" << std::endl;
    auto analyzer = std::make_shared<WhitespaceAnalyzer>();
    auto stream = analyzer->tokenStream("field", "hello");

    stream->reset();
    stream->incrementToken();
    stream->close();  // Should not crash

    std::cout << "  PASS: close() works correctly" << std::endl;
  }

  std::cout << "\nAll tests passed!" << std::endl;
  return 0;
}
