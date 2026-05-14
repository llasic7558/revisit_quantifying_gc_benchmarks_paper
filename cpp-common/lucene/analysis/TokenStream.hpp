#pragma once

#include <memory>

#include "util/AttributeSource.hpp"

namespace lucene::analysis {

/**
 * A TokenStream enumerates the sequence of tokens, either from Fields of a
 * Document or from query text.
 *
 * TokenStream extends AttributeSource, which provides access to all of the
 * token Attributes for the TokenStream. Clients call addAttribute<TAttr>()
 * in the constructor to register which attributes they use, then read/write
 * those attributes in incrementToken().
 *
 * C++ port of org.apache.lucene.analysis.TokenStream (Lucene 9.7.0).
 */
class TokenStream : public lucene::util::AttributeSource {
 public:
  /** Uses the DEFAULT token attribute factory. */
  TokenStream();

  /** Uses the supplied factory. */
  explicit TokenStream(std::shared_ptr<lucene::util::AttributeFactory> factory);

  /** Shares attribute maps with the given AttributeSource (for filter wrapping). */
  explicit TokenStream(const lucene::util::AttributeSource& source);

  ~TokenStream() override = default;

  /**
   * Consumers use this method to advance the stream to the next token.
   * Implementing classes must update the registered AttributeImpls with the
   * next token's data.
   *
   * @return false for end of stream; true otherwise
   */
  virtual bool incrementToken() = 0;

  /**
   * Called after the last token has been consumed (after incrementToken()
   * returned false). Default implementation calls endAttributes().
   */
  virtual void end();

  /**
   * Resets the stream to a clean state. Called before consumption begins.
   * Default implementation is a no-op; subclasses should chain super.reset().
   */
  virtual void reset();

  /**
   * Releases resources associated with this stream.
   * Default implementation is a no-op.
   */
  virtual void close();
};

}  // namespace lucene::analysis
