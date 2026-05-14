#include "analysis/standard/StandardAnalyzer.hpp"

#include <memory>
#include <sstream>

#include "analysis/LowerCaseFilter.hpp"
#include "analysis/TokenStream.hpp"
#include "analysis/standard/StandardTokenizer.hpp"

namespace lucene::analysis::standard {

StandardAnalyzer::StandardAnalyzer() = default;

std::shared_ptr<lucene::analysis::TokenStream> StandardAnalyzer::tokenStream(
    const std::string& fieldName,
    const std::string& text) {
  // Create a StandardTokenizer.
  auto tokenizer = std::make_shared<StandardTokenizer>();
  tokenizer->setMaxTokenLength(maxTokenLength_);

  // Create a shared_ptr to an istringstream to manage its lifetime.
  // The tokenizer will hold a reference via setReader().
  auto reader = std::make_shared<std::istringstream>(text);
  tokenizer->setReader(reader);
  tokenizer->reset();

  // Wrap the tokenizer in a LowerCaseFilter and return.
  auto filter = std::make_shared<lucene::analysis::LowerCaseFilter>(tokenizer);

  return filter;
}

}  // namespace lucene::analysis::standard
