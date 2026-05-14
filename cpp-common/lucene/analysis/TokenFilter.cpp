#include "analysis/TokenFilter.hpp"
#include <memory>
#include <utility>

namespace lucene::analysis {

TokenFilter::TokenFilter(std::shared_ptr<TokenStream> input)
    : TokenStream(*input),  // share attribute source with the wrapped stream
      input_(std::move(input)) {}

void TokenFilter::end() {
  input_->end();
}

void TokenFilter::reset() {
  input_->reset();
}

void TokenFilter::close() {
  input_->close();
}

}  // namespace lucene::analysis
