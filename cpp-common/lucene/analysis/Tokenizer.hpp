#pragma once

#include <istream>
#include <memory>

#include "analysis/TokenStream.hpp"

namespace lucene::analysis {

/**
 * A Tokenizer is a TokenStream whose input is a std::istream.
 *
 * Subclasses must override incrementToken() and use input_ to read characters.
 * Before using the tokenizer, call setReader() to provide input, then reset().
 *
 * C++ port of org.apache.lucene.analysis.Tokenizer (Lucene 9.7.0).
 */
class Tokenizer : public TokenStream {
 public:
  /** Constructs a Tokenizer with the default attribute factory. */
  Tokenizer();

  /** Constructs a Tokenizer with the supplied attribute factory. */
  explicit Tokenizer(std::shared_ptr<lucene::util::AttributeFactory> factory);

  /**
   * Sets the input source. Must be called before reset().
   * After close(), setReader() may be called again with a new reader.
   */
  void setReader(std::shared_ptr<std::istream> input);

  /**
   * Releases the input stream. After close(), input_ is nullptr.
   */
  void close() override;

  /**
   * Prepares the tokenizer for a fresh pass. Makes the pending input_ active.
   * Subclasses should call Tokenizer::reset() (or chain super.reset()) first.
   */
  void reset() override;

 protected:
  /** The active input stream. Valid after reset(), nullptr after close(). */
  std::shared_ptr<std::istream> input_;

 private:
  /** Pending input: set by setReader(), moved to input_ by reset(). */
  std::shared_ptr<std::istream> inputPending_;
};

}  // namespace lucene::analysis
