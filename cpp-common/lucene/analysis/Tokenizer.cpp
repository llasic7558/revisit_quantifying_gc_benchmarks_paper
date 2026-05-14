#include "analysis/Tokenizer.hpp"
#include <memory>
#include <utility>

namespace lucene::analysis {

Tokenizer::Tokenizer() : TokenStream() {}

Tokenizer::Tokenizer(std::shared_ptr<lucene::util::AttributeFactory> factory)
    : TokenStream(std::move(factory)) {}

void Tokenizer::setReader(std::shared_ptr<std::istream> input) {
  inputPending_ = std::move(input);
}

void Tokenizer::close() {
  input_.reset();
  inputPending_.reset();
}

void Tokenizer::reset() {
  TokenStream::reset();
  if (inputPending_) {
    // First reset after setReader(): activate the pending reader.
    input_ = std::move(inputPending_);
    inputPending_.reset();
  } else if (input_) {
    // Subsequent reset(): seek the active reader back to the beginning.
    // This mirrors Java's Tokenizer.reset() which calls input.mark(0)/reset().
    //
    // Phase 9 Task 4 fix: StandardAnalyzer end-to-end correctness.
    // Pre-fix, the order was seekg() then clear() — but seekg() on a
    // stream with eofbit/failbit set silently fails on libc++/libstdc++,
    // leaving tellg() at EOF. The downstream CharacterUtils::fill() then
    // read zero bytes and the indexing chain produced an empty terms
    // dict (cpp-lusearch returned nullptr on terms(field)).
    // Fix: clear() the error bits BEFORE seekg().
    input_->clear();  // clear any EOF/error bits
    input_->seekg(0, std::ios::beg);
  }
}

}  // namespace lucene::analysis
