// StandardTokenizerImpl.hpp
//
// C++ class port of Lucene 9.7.0:
//   lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java
//
// The Java file is JFlex-generated from StandardTokenizerImpl.jflex.
// We do NOT regenerate -- we transliterate the generated output so that
// output is byte-identical to Java Lucene by construction.
//
// This is a direct C++ translation of c-luindex/std_tokenizer_impl.{h,c}.
// Class members mirror the C struct fields; functions become methods.
//
// Upstream: Apache License, Version 2.0 -- Apache Lucene contributors.
#pragma once

#include <cstdint>
#include <vector>

namespace lucene::analysis::standard {

class StandardTokenizerImpl {
 public:
  // Token kinds -- values must match StandardTokenizerImpl.java constants
  // (see YYEOF, ALPHANUM, NUM, SOUTHEAST_ASIAN, IDEOGRAPHIC, HIRAGANA,
  // KATAKANA, HANGUL, EMOJI).
  static constexpr int32_t YYEOF              = -1;
  static constexpr int32_t WORD_TYPE          = 0;  // ALPHANUM
  static constexpr int32_t NUMERIC_TYPE       = 1;  // NUM
  static constexpr int32_t SOUTH_EAST_ASIAN_TYPE = 2;
  static constexpr int32_t IDEOGRAPHIC_TYPE   = 3;
  static constexpr int32_t HIRAGANA_TYPE      = 4;
  static constexpr int32_t KATAKANA_TYPE      = 5;
  static constexpr int32_t HANGUL_TYPE        = 6;
  static constexpr int32_t EMOJI_TYPE         = 7;

  StandardTokenizerImpl();
  ~StandardTokenizerImpl() = default;

  // Not copyable (scanner has mutable state; vector owns buffer)
  StandardTokenizerImpl(const StandardTokenizerImpl&) = delete;
  StandardTokenizerImpl& operator=(const StandardTokenizerImpl&) = delete;

  // Supply UTF-16 input; the scanner copies into its own zzBuffer.
  void setInput(const char16_t* utf16, int32_t utf16Len);

  // Reset lexical state (mirrors Java yyreset). Does not clear the input
  // pointer; setInput() does that.
  void yyreset();

  // One scan step. Returns token-kind constant or YYEOF.
  int32_t getNextToken();

  // Accessors valid after a successful getNextToken().
  int32_t yychar() const;       // start offset in UTF-16 units
  int32_t yylength() const;     // token length in UTF-16 units
  int32_t getYYCHAR_END() const; // yychar() + yylength()

  // Copy the current match into a caller-provided buffer. Returns length.
  int32_t copyText(char16_t* dest, int32_t destCap) const;

  // Resize the internal scan buffer (mirrors Java setBufferSize).
  void setBufferSize(int32_t newSize);

 private:
  // ---- internal scanner state (mirrors C struct StdTokenizerImpl) ----

  std::vector<char16_t> zzBuffer_;   // char[] in Java; owned buffer
  int32_t zzBufferCap_;              // current capacity

  int32_t zzState_;
  int32_t zzLexicalState_;
  int32_t zzMarkedPos_;
  int32_t zzCurrentPos_;
  int32_t zzStartRead_;
  int32_t zzEndRead_;
  bool    zzAtEOF_;
  int32_t zzFinalHighSurrogate_;
  int64_t yychar_;          // Java uses long; start offset in UTF-16 units

  // The "Reader" -- in our port it is the whole pre-converted document.
  const char16_t* input_;
  int32_t         inputLen_;
  int32_t         inputPos_;

  // ---- private helpers ----
  void   resetPosition();
  bool   zzRefill();
  int32_t inputRead(char16_t* dst, int32_t want);
  int32_t inputRead1();
};

}  // namespace lucene::analysis::standard
