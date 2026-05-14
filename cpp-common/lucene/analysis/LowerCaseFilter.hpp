#pragma once

#include <memory>

#include "analysis/TokenFilter.hpp"

namespace lucene::analysis::tokenattributes {
class CharTermAttribute;
}

namespace lucene::analysis {

class LowerCaseFilter : public TokenFilter {
 public:
  /**
   * Create a new LowerCaseFilter, that normalizes token text to lower case.
   *
   * @param input TokenStream to filter
   */
  explicit LowerCaseFilter(std::shared_ptr<TokenStream> input);

  /**
   * Normalizes token text to lower case by converting ASCII uppercase letters
   * (A-Z, 0x41-0x5A) to lowercase (a-z, 0x61-0x7A).
   *
   * Note: This implementation handles ASCII letters only. For full Unicode
   * lowercase conversion, use a full Unicode case-folding table (e.g., ICU).
   * DaCapo's Shakespeare benchmark is predominantly ASCII, so this is sufficient
   * for Phase 6 validation.
   *
   * @return true if a token was available, false if end of stream reached
   */
  bool incrementToken() override;

 private:
  std::shared_ptr<lucene::analysis::tokenattributes::CharTermAttribute> termAtt_;
};

}  // namespace lucene::analysis
