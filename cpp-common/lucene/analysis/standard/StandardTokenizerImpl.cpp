// StandardTokenizerImpl.cpp
//
// Line-for-line C++ transliteration of Lucene 9.7.0:
//   lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java
//
// The Java file is JFlex-generated from StandardTokenizerImpl.jflex.
// We do NOT regenerate -- we transliterate the generated output so that
// output is byte-identical to Java Lucene by construction.
//
// Ported from c-luindex/std_tokenizer_impl.c.  Pointer arithmetic and
// algorithm are unchanged; only the C struct -> C++ class wrapping differs.
//
// Upstream: Apache License, Version 2.0 -- Apache Lucene contributors.

#include "analysis/standard/StandardTokenizerImpl.hpp"
#include "analysis/standard/StandardTokenizerImpl_tables.hpp"

#include <algorithm>
#include <cstring>

namespace lucene::analysis::standard {

// ── Unpacked tables (one-time lazily initialized) ─────────────────────────

static int32_t ZZ_CMAP_TOP[ZZ_CMAP_TOP_UNPACKED_LEN];
static int32_t ZZ_CMAP_BLOCKS[ZZ_CMAP_BLOCKS_UNPACKED_LEN];
static int32_t ZZ_ACTION[ZZ_ACTION_UNPACKED_LEN];
static int32_t ZZ_ROWMAP[ZZ_ROWMAP_UNPACKED_LEN];
static int32_t ZZ_TRANS[ZZ_TRANS_UNPACKED_LEN];
static int32_t ZZ_ATTRIBUTE[ZZ_ATTRIBUTE_UNPACKED_LEN];
static bool tables_unpacked = false;

// Returns the number of char16_t in a packed array (all arrays end with the
// null terminator that std::char_traits adds, so subtract 1).
template <int32_t N>
static constexpr int32_t packed_len(const char16_t (&)[N]) {
    return N - 1;
}

// ── Unpack routines -- transliterated from the Java ──────────────────────

// Ports zzUnpackCMap / zzUnpackAction / zzUnpackAttribute (count-value pairs).
static int32_t zz_unpack_count_value(const char16_t* packed, int32_t packed_len_val,
                                     int32_t offset, int32_t* result,
                                     int32_t value_adjust) {
    int32_t i = 0, j = offset;
    while (i < packed_len_val) {
        int32_t count = packed[i++];
        int32_t value = static_cast<int32_t>(packed[i++]) + value_adjust;
        do { result[j++] = value; } while (--count > 0);
    }
    return j;
}

// Ports zzUnpackRowMap. Pair-packed high/low (no count).
static int32_t zz_unpack_rowmap(const char16_t* packed, int32_t packed_len_val,
                                int32_t offset, int32_t* result) {
    int32_t i = 0, j = offset;
    while (i < packed_len_val) {
        int32_t high = static_cast<int32_t>(packed[i++]) << 16;
        result[j++] = high | static_cast<int32_t>(packed[i++]);
    }
    return j;
}

// One-time initialization of the six unpacked tables.
static void ensure_tables() {
    if (tables_unpacked) return;
    zz_unpack_count_value(ZZ_CMAP_TOP_PACKED_0,
                          packed_len(ZZ_CMAP_TOP_PACKED_0), 0, ZZ_CMAP_TOP, 0);
    zz_unpack_count_value(ZZ_CMAP_BLOCKS_PACKED_0,
                          packed_len(ZZ_CMAP_BLOCKS_PACKED_0), 0, ZZ_CMAP_BLOCKS, 0);
    zz_unpack_count_value(ZZ_ACTION_PACKED_0,
                          packed_len(ZZ_ACTION_PACKED_0), 0, ZZ_ACTION, 0);
    zz_unpack_rowmap(ZZ_ROWMAP_PACKED_0,
                     packed_len(ZZ_ROWMAP_PACKED_0), 0, ZZ_ROWMAP);
    // Trans stores value+1 so 0 means "no transition".
    zz_unpack_count_value(ZZ_TRANS_PACKED_0,
                          packed_len(ZZ_TRANS_PACKED_0), 0, ZZ_TRANS, -1);
    zz_unpack_count_value(ZZ_ATTRIBUTE_PACKED_0,
                          packed_len(ZZ_ATTRIBUTE_PACKED_0), 0, ZZ_ATTRIBUTE, 0);
    tables_unpacked = true;
}

// Ports `zzCMap(int input)` (line 750-753 in the Java source).
static inline int32_t zz_cmap(int32_t input) {
    int32_t offset = input & 255;
    return offset == input
        ? ZZ_CMAP_BLOCKS[offset]
        : ZZ_CMAP_BLOCKS[ZZ_CMAP_TOP[input >> 8] | offset];
}

// ── Constructor / helpers ────────────────────────────────────────────────

static constexpr int32_t YYINITIAL = 0;

StandardTokenizerImpl::StandardTokenizerImpl()
    : zzBuffer_(ZZ_BUFFERSIZE),
      zzBufferCap_(ZZ_BUFFERSIZE),
      zzState_(0),
      zzLexicalState_(YYINITIAL),
      zzMarkedPos_(0),
      zzCurrentPos_(0),
      zzStartRead_(0),
      zzEndRead_(0),
      zzAtEOF_(false),
      zzFinalHighSurrogate_(0),
      yychar_(0),
      input_(nullptr),
      inputLen_(0),
      inputPos_(0) {
    ensure_tables();
}

void StandardTokenizerImpl::resetPosition() {
    zzAtEOF_              = false;
    zzCurrentPos_         = 0;
    zzMarkedPos_          = 0;
    zzStartRead_          = 0;
    zzEndRead_            = 0;
    zzFinalHighSurrogate_ = 0;
    yychar_               = 0;
}

void StandardTokenizerImpl::setInput(const char16_t* utf16, int32_t utf16Len) {
    input_    = utf16;
    inputLen_ = utf16Len;
    inputPos_ = 0;
    yyreset();
}

void StandardTokenizerImpl::yyreset() {
    // Mirror Java yyreset: reset position + lexical state.
    // Does NOT clear input_pos -- setInput() does that.
    resetPosition();
    zzLexicalState_ = YYINITIAL;
    // Java shrinks zzBuffer back to ZZ_BUFFERSIZE if it grew.
    if (zzBufferCap_ > ZZ_BUFFERSIZE) {
        zzBuffer_.resize(ZZ_BUFFERSIZE);
        zzBufferCap_ = ZZ_BUFFERSIZE;
    }
}

void StandardTokenizerImpl::setBufferSize(int32_t newSize) {
    if (newSize > zzBufferCap_) {
        zzBuffer_.resize(static_cast<size_t>(newSize));
        zzBufferCap_ = newSize;
    }
}

// Read up to `want` code units from input into `dst`. Returns count read,
// or -1 on EOF (matching Java Reader.read contract).
int32_t StandardTokenizerImpl::inputRead(char16_t* dst, int32_t want) {
    int32_t avail = inputLen_ - inputPos_;
    if (avail <= 0) return -1;
    int32_t n = avail < want ? avail : want;
    std::memcpy(dst, input_ + inputPos_, static_cast<size_t>(n) * sizeof(char16_t));
    inputPos_ += n;
    return n;
}

// Read a single code unit, or -1 on EOF.
int32_t StandardTokenizerImpl::inputRead1() {
    if (inputPos_ >= inputLen_) return -1;
    return static_cast<int32_t>(static_cast<uint16_t>(input_[inputPos_++]));
}

// Ports zzRefill(). Returns true iff end-of-input.
bool StandardTokenizerImpl::zzRefill() {
    char16_t* buf = zzBuffer_.data();

    // First: make room (if you can).
    if (zzStartRead_ > 0) {
        zzEndRead_ += zzFinalHighSurrogate_;
        zzFinalHighSurrogate_ = 0;
        std::memmove(buf,
                     buf + zzStartRead_,
                     static_cast<size_t>(zzEndRead_ - zzStartRead_) * sizeof(char16_t));
        zzEndRead_   -= zzStartRead_;
        zzCurrentPos_ -= zzStartRead_;
        zzMarkedPos_ -= zzStartRead_;
        zzStartRead_  = 0;
    }

    // Fill the buffer with new input.
    int32_t requested = zzBufferCap_ - zzEndRead_ - zzFinalHighSurrogate_;
    if (requested == 0) {
        return true;
    }
    int32_t num_read = inputRead(buf + zzEndRead_, requested);

    if (num_read > 0) {
        zzEndRead_ += num_read;
        // Java: isHighSurrogate(zzBuffer[zzEndRead-1])
        char16_t last = buf[zzEndRead_ - 1];
        if (last >= 0xD800 && last <= 0xDBFF) {
            if (num_read == requested) {
                // We requested too few chars to encode a full Unicode character.
                --zzEndRead_;
                zzFinalHighSurrogate_ = 1;
                if (num_read == 1) {
                    return true;
                }
            } else {
                // There is room in the buffer for at least one more char.
                int32_t c = inputRead1();
                if (c == -1) {
                    return true;
                }
                buf[zzEndRead_++] = static_cast<char16_t>(c);
            }
        }
        // Potentially more input available.
        return false;
    }

    // num_read < 0 (or 0 which Java treats as error) ==> end of stream.
    return true;
}

// ── getNextToken -- transliterated from Java line-for-line ───────────────

// Read a code point from `buf` at `i`, respecting surrogate pairs.
// Returns the code point; caller advances by charCount(cp).
static inline int32_t codepoint_at(const char16_t* buf, int32_t i, int32_t limit) {
    int32_t high = buf[i];
    if (high >= 0xD800 && high <= 0xDBFF && i + 1 < limit) {
        int32_t low = buf[i + 1];
        if (low >= 0xDC00 && low <= 0xDFFF) {
            return 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00);
        }
    }
    return high;
}

static inline int32_t char_count(int32_t cp) {
    return cp >= 0x10000 ? 2 : 1;
}

int32_t StandardTokenizerImpl::getNextToken() {
    int32_t zzInput;
    int32_t zzAction;

    // Cached fields.
    int32_t  zzCurrentPosL;
    int32_t  zzMarkedPosL;
    int32_t  zzEndReadL = zzEndRead_;
    char16_t* zzBufferL = zzBuffer_.data();

    const int32_t* zzTransL  = ZZ_TRANS;
    const int32_t* zzRowMapL = ZZ_ROWMAP;
    const int32_t* zzAttrL   = ZZ_ATTRIBUTE;

    while (true) {
        zzMarkedPosL = zzMarkedPos_;

        yychar_ += zzMarkedPosL - zzStartRead_;

        zzAction = -1;

        zzCurrentPosL = zzCurrentPos_ = zzStartRead_ = zzMarkedPosL;

        zzState_ = ZZ_LEXSTATE[zzLexicalState_];

        // Set up zzAction for empty match case.
        int32_t zzAttributes = zzAttrL[zzState_];
        if ((zzAttributes & 1) == 1) {
            zzAction = zzState_;
        }

        // Java's `zzForAction: { while(true) { ... break zzForAction; } }` --
        // we use goto to exit the inner loop.
        for (;;) {
            if (zzCurrentPosL < zzEndReadL) {
                zzInput = codepoint_at(zzBufferL, zzCurrentPosL, zzEndReadL);
                zzCurrentPosL += char_count(zzInput);
            } else if (zzAtEOF_) {
                zzInput = -1;  // YYEOF
                goto after_for_action;
            } else {
                // Store back cached positions.
                zzCurrentPos_ = zzCurrentPosL;
                zzMarkedPos_  = zzMarkedPosL;
                bool eof = zzRefill();
                // Get translated positions and possibly new buffer.
                zzCurrentPosL = zzCurrentPos_;
                zzMarkedPosL  = zzMarkedPos_;
                zzBufferL     = zzBuffer_.data();
                zzEndReadL    = zzEndRead_;
                if (eof) {
                    zzInput = -1;  // YYEOF
                    goto after_for_action;
                } else {
                    zzInput = codepoint_at(zzBufferL, zzCurrentPosL, zzEndReadL);
                    zzCurrentPosL += char_count(zzInput);
                }
            }
            int32_t zzNext = zzTransL[zzRowMapL[zzState_] + zz_cmap(zzInput)];
            if (zzNext == -1) goto after_for_action;
            zzState_ = zzNext;

            zzAttributes = zzAttrL[zzState_];
            if ((zzAttributes & 1) == 1) {
                zzAction       = zzState_;
                zzMarkedPosL   = zzCurrentPosL;
                if ((zzAttributes & 8) == 8) goto after_for_action;
            }
        }
    after_for_action:

        // Store back cached position.
        zzMarkedPos_ = zzMarkedPosL;

        if (zzInput == -1 && zzStartRead_ == zzCurrentPos_) {
            zzAtEOF_ = true;
            return YYEOF;
        }

        int32_t dispatch = zzAction < 0 ? zzAction : ZZ_ACTION[zzAction];
        switch (dispatch) {
            case 1:
            case 10:
                // Not numeric, word, ideographic, hiragana, emoji or SE Asian -- ignore.
                break;
            case 2:
            case 11:
                return NUMERIC_TYPE;
            case 3:
            case 12:
                return WORD_TYPE;
            case 4:
            case 13:
                return EMOJI_TYPE;
            case 5:
            case 14:
                return SOUTH_EAST_ASIAN_TYPE;
            case 6:
            case 15:
                return HANGUL_TYPE;
            case 7:
            case 16:
                return IDEOGRAPHIC_TYPE;
            case 8:
            case 17:
                return KATAKANA_TYPE;
            case 9:
            case 18:
                return HIRAGANA_TYPE;
            default:
                // ZZ_NO_MATCH -- Java throws; we silently drop and continue.
                break;
        }
    }
}

// ── Accessors ────────────────────────────────────────────────────────────

int32_t StandardTokenizerImpl::yychar() const {
    return static_cast<int32_t>(yychar_);
}

int32_t StandardTokenizerImpl::yylength() const {
    return zzMarkedPos_ - zzStartRead_;
}

int32_t StandardTokenizerImpl::getYYCHAR_END() const {
    return yychar() + yylength();
}

int32_t StandardTokenizerImpl::copyText(char16_t* dest, int32_t destCap) const {
    int32_t n = zzMarkedPos_ - zzStartRead_;
    if (n > destCap) n = destCap;
    std::memcpy(dest, zzBuffer_.data() + zzStartRead_,
                static_cast<size_t>(n) * sizeof(char16_t));
    return n;
}

}  // namespace lucene::analysis::standard
