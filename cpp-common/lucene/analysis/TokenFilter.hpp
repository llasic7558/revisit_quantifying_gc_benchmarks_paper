#pragma once

#include <memory>

#include "analysis/TokenStream.hpp"

namespace lucene::analysis {

/**
 * A TokenFilter is a TokenStream whose input is another TokenStream.
 *
 * Subclasses must override incrementToken(). The default end(), reset(),
 * and close() implementations chain through to the wrapped input_.
 *
 * C++ port of org.apache.lucene.analysis.TokenFilter (Lucene 9.7.0).
 */
class TokenFilter : public TokenStream {
 public:
  /** Wraps the given input TokenStream, sharing its attribute source. */
  explicit TokenFilter(std::shared_ptr<TokenStream> input);

  /**
   * Chains end() to the wrapped input stream.
   * If overriding, call TokenFilter::end() first.
   */
  void end() override;

  /**
   * Chains reset() to the wrapped input stream.
   * If overriding, call TokenFilter::reset() first.
   */
  void reset() override;

  /**
   * Chains close() to the wrapped input stream.
   * If overriding, call TokenFilter::close() first.
   */
  void close() override;

 protected:
  /** The source of tokens for this filter. */
  std::shared_ptr<TokenStream> input_;
};

}  // namespace lucene::analysis
