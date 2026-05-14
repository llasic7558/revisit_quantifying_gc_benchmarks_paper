#include <cassert>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

#include "analysis/TokenStream.hpp"
#include "analysis/standard/StandardAnalyzer.hpp"
#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include "analysis/tokenattributes/OffsetAttribute.hpp"
#include "analysis/tokenattributes/PositionIncrementAttribute.hpp"
#include "analysis/tokenattributes/TypeAttribute.hpp"

using namespace lucene::analysis;
using namespace lucene::analysis::standard;
using namespace lucene::analysis::tokenattributes;

struct Token {
  std::string term;
  int32_t posIncr;
  int32_t startOffset;
  int32_t endOffset;
  std::string type;
};

std::vector<Token> tokenizeWithAnalyzer(const std::string& text) {
  StandardAnalyzer analyzer;
  auto tokenStream = analyzer.tokenStream("field", text);

  auto charTermAtt =
      tokenStream->getAttribute<CharTermAttribute>();
  auto offsetAtt =
      tokenStream->getAttribute<OffsetAttribute>();
  auto posIncrAtt =
      tokenStream->getAttribute<PositionIncrementAttribute>();
  auto typeAtt =
      tokenStream->getAttribute<TypeAttribute>();

  std::vector<Token> tokens;
  while (tokenStream->incrementToken()) {
    tokens.push_back({
        charTermAtt->toString(),
        posIncrAtt->getPositionIncrement(),
        offsetAtt->startOffset(),
        offsetAtt->endOffset(),
        std::string(typeAtt->type()),
    });
  }

  tokenStream->end();
  tokenStream->close();

  return tokens;
}

void printTokens(const std::vector<Token>& tokens) {
  for (const auto& t : tokens) {
    std::cout << "  (\"" << t.term << "\", " << t.posIncr << ", " << t.startOffset
              << ", " << t.endOffset << ", \"" << t.type << "\")" << std::endl;
  }
}

int main() {
  std::cout << "Test 1: \"Hello\"" << std::endl;
  {
    auto tokens = tokenizeWithAnalyzer("Hello");
    std::cout << "Expected: 1 token: (\"hello\", 1, 0, 5, \"<ALPHANUM>\")" << std::endl;
    std::cout << "Actual:" << std::endl;
    printTokens(tokens);

    assert(tokens.size() == 1);
    assert(tokens[0].term == "hello");
    assert(tokens[0].posIncr == 1);
    assert(tokens[0].startOffset == 0);
    assert(tokens[0].endOffset == 5);
    assert(tokens[0].type == "<ALPHANUM>");
    std::cout << "PASS" << std::endl << std::endl;
  }

  std::cout << "Test 2: \"Hello, World!\"" << std::endl;
  {
    auto tokens = tokenizeWithAnalyzer("Hello, World!");
    std::cout << "Expected: 2 tokens:" << std::endl
              << "  (\"hello\", 1, 0, 5, \"<ALPHANUM>\")" << std::endl
              << "  (\"world\", 1, 7, 12, \"<ALPHANUM>\")" << std::endl;
    std::cout << "Actual:" << std::endl;
    printTokens(tokens);

    assert(tokens.size() == 2);
    assert(tokens[0].term == "hello");
    assert(tokens[0].posIncr == 1);
    assert(tokens[0].startOffset == 0);
    assert(tokens[0].endOffset == 5);
    assert(tokens[0].type == "<ALPHANUM>");
    assert(tokens[1].term == "world");
    assert(tokens[1].posIncr == 1);
    assert(tokens[1].startOffset == 7);
    assert(tokens[1].endOffset == 12);
    assert(tokens[1].type == "<ALPHANUM>");
    std::cout << "PASS" << std::endl << std::endl;
  }

  std::cout << "Test 3: \"the quick 2024 brown FOX\"" << std::endl;
  {
    auto tokens = tokenizeWithAnalyzer("the quick 2024 brown FOX");
    std::cout << "Expected: 5 tokens" << std::endl;
    std::cout << "Actual:" << std::endl;
    printTokens(tokens);

    assert(tokens.size() == 5);
    // 1. "the"
    assert(tokens[0].term == "the");
    assert(tokens[0].posIncr == 1);
    assert(tokens[0].type == "<ALPHANUM>");
    // 2. "quick"
    assert(tokens[1].term == "quick");
    assert(tokens[1].posIncr == 1);
    assert(tokens[1].type == "<ALPHANUM>");
    // 3. "2024"
    assert(tokens[2].term == "2024");
    assert(tokens[2].posIncr == 1);
    assert(tokens[2].type == "<NUM>");
    // 4. "brown"
    assert(tokens[3].term == "brown");
    assert(tokens[3].posIncr == 1);
    assert(tokens[3].type == "<ALPHANUM>");
    // 5. "fox" (FOX should be lowercased)
    assert(tokens[4].term == "fox");
    assert(tokens[4].posIncr == 1);
    assert(tokens[4].type == "<ALPHANUM>");
    std::cout << "PASS" << std::endl << std::endl;
  }

  std::cout << "Test 4: \"\" (empty string)" << std::endl;
  {
    auto tokens = tokenizeWithAnalyzer("");
    std::cout << "Expected: 0 tokens" << std::endl;
    std::cout << "Actual:" << std::endl;
    printTokens(tokens);

    assert(tokens.empty());
    std::cout << "PASS" << std::endl << std::endl;
  }

  std::cout << "Test 5: Verify lowercase conversion" << std::endl;
  {
    auto tokens = tokenizeWithAnalyzer("UPPERCASE lowercase MiXeD");
    std::cout << "Actual:" << std::endl;
    printTokens(tokens);

    assert(tokens.size() == 3);
    // All terms should be lowercase
    assert(tokens[0].term == "uppercase");
    assert(tokens[1].term == "lowercase");
    assert(tokens[2].term == "mixed");

    // Verify all bytes are lowercase ASCII or non-letter
    for (const auto& t : tokens) {
      for (char c : t.term) {
        // Check that uppercase letters (0x41-0x5A) are not present
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc >= 0x41 && uc <= 0x5A) {
          std::cerr << "Found uppercase byte in term: " << t.term << std::endl;
          assert(false);
        }
      }
    }
    std::cout << "PASS" << std::endl << std::endl;
  }

  std::cout << "All tests passed!" << std::endl;
  return 0;
}
