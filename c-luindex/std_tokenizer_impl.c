/*
 * std_tokenizer_impl.c
 *
 * Line-for-line C transliteration of Lucene 9.7.0:
 *   lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java
 *
 * The Java file is JFlex-generated from StandardTokenizerImpl.jflex.
 * We do NOT regenerate — we transliterate the generated output so that
 * output is byte-identical to Java Lucene by construction.
 *
 * Upstream: Apache License, Version 2.0 — Apache Lucene contributors.
 */

#include "std_tokenizer_impl.h"
#include "std_tokenizer_impl_tables.h"
#include "luindex.h"
#include <string.h>
#include <stdlib.h>

/* ── Unpacked tables ─────────────────────────────────────────────────── */

static int32_t ZZ_CMAP_TOP[ZZ_CMAP_TOP_UNPACKED_LEN];
static int32_t ZZ_CMAP_BLOCKS[ZZ_CMAP_BLOCKS_UNPACKED_LEN];
static int32_t ZZ_ACTION[ZZ_ACTION_UNPACKED_LEN];
static int32_t ZZ_ROWMAP[ZZ_ROWMAP_UNPACKED_LEN];
static int32_t ZZ_TRANS[ZZ_TRANS_UNPACKED_LEN];
static int32_t ZZ_ATTRIBUTE[ZZ_ATTRIBUTE_UNPACKED_LEN];
static int tables_unpacked = 0;

#define PACKED_LEN(arr) ((int32_t)(sizeof(arr) / sizeof((arr)[0]) - 1))

/* ── Unpack routines — transliterated from the Java ──────────────────── */

static int32_t zz_unpack_count_value(const char16_t *packed, int32_t packed_len,
                                     int32_t offset, int32_t *result,
                                     int32_t value_adjust) {
    int32_t i = 0, j = offset;
    while (i < packed_len) {
        int32_t count = packed[i++];
        int32_t value = (int32_t)packed[i++] + value_adjust;
        do { result[j++] = value; } while (--count > 0);
    }
    return j;
}

/* Ports zzUnpackRowMap. Pair-packed high/low (no count). */
static int32_t zz_unpack_rowmap(const char16_t *packed, int32_t packed_len,
                                int32_t offset, int32_t *result) {
    int32_t i = 0, j = offset;
    while (i < packed_len) {
        int32_t high = (int32_t)packed[i++] << 16;
        result[j++] = high | (int32_t)packed[i++];
    }
    return j;
}

/* One-time initialization of the six unpacked tables. */
static void ensure_tables(void) {
    if (tables_unpacked) return;
    zz_unpack_count_value(ZZ_CMAP_TOP_PACKED_0,
                          PACKED_LEN(ZZ_CMAP_TOP_PACKED_0), 0, ZZ_CMAP_TOP, 0);
    zz_unpack_count_value(ZZ_CMAP_BLOCKS_PACKED_0,
                          PACKED_LEN(ZZ_CMAP_BLOCKS_PACKED_0), 0, ZZ_CMAP_BLOCKS, 0);
    zz_unpack_count_value(ZZ_ACTION_PACKED_0,
                          PACKED_LEN(ZZ_ACTION_PACKED_0), 0, ZZ_ACTION, 0);
    zz_unpack_rowmap(ZZ_ROWMAP_PACKED_0,
                     PACKED_LEN(ZZ_ROWMAP_PACKED_0), 0, ZZ_ROWMAP);
    /* Trans stores value+1 so 0 means "no transition". */
    zz_unpack_count_value(ZZ_TRANS_PACKED_0,
                          PACKED_LEN(ZZ_TRANS_PACKED_0), 0, ZZ_TRANS, -1);
    zz_unpack_count_value(ZZ_ATTRIBUTE_PACKED_0,
                          PACKED_LEN(ZZ_ATTRIBUTE_PACKED_0), 0, ZZ_ATTRIBUTE, 0);
    tables_unpacked = 1;
}

/* Ports `zzCMap(int input)` exactly (line 750-753 in the Java source). */
static int32_t zz_cmap(int32_t input) {
    int32_t offset = input & 255;
    return offset == input
        ? ZZ_CMAP_BLOCKS[offset]
        : ZZ_CMAP_BLOCKS[ZZ_CMAP_TOP[input >> 8] | offset];
}

/* ── Scanner state ───────────────────────────────────────────────────── */

#define YYINITIAL 0

struct StdTokenizerImpl {
    /* Mirror of Java fields. */
    char16_t *zzBuffer;         /* char[] in Java; heap-allocated here */
    int32_t   zzBufferCap;      /* current capacity (== ZZ_BUFFERSIZE initially) */

    int32_t zzState;
    int32_t zzLexicalState;
    int32_t zzMarkedPos;
    int32_t zzCurrentPos;
    int32_t zzStartRead;
    int32_t zzEndRead;
    bool    zzAtEOF;
    int32_t zzFinalHighSurrogate;
    int64_t yychar;             /* Java uses long */

    /* The "Reader" — in our port it's the whole pre-converted document. */
    const char16_t *input;
    int32_t         input_len;
    int32_t         input_pos;
};

static void yy_reset_position(StdTokenizerImpl *s) {
    s->zzAtEOF = false;
    s->zzCurrentPos = 0;
    s->zzMarkedPos = 0;
    s->zzStartRead = 0;
    s->zzEndRead = 0;
    s->zzFinalHighSurrogate = 0;
    s->yychar = 0;
}

StdTokenizerImpl *sti_new(void) {
    ensure_tables();
    StdTokenizerImpl *s = TRACKED_MALLOC(sizeof *s);
    s->zzBufferCap = ZZ_BUFFERSIZE;
    s->zzBuffer = TRACKED_MALLOC((size_t)s->zzBufferCap * sizeof(char16_t));
    s->zzState = 0;
    s->zzLexicalState = YYINITIAL;
    s->input = NULL;
    s->input_len = 0;
    s->input_pos = 0;
    yy_reset_position(s);
    return s;
}

void sti_free(StdTokenizerImpl *s) {
    if (!s) return;
    TRACKED_FREE(s->zzBuffer);
    TRACKED_FREE(s);
}

void sti_set_reader(StdTokenizerImpl *s, const char16_t *utf16, int32_t utf16_len) {
    s->input = utf16;
    s->input_len = utf16_len;
    s->input_pos = 0;
    sti_yyreset(s);
}

void sti_yyreset(StdTokenizerImpl *s) {
    /* Mirror Java yyreset: reset position + lexical state. Does NOT clear
       input_pos — set_reader does that. */
    yy_reset_position(s);
    s->zzLexicalState = YYINITIAL;
    /* Java shrinks zzBuffer back to ZZ_BUFFERSIZE if it grew. We never grow
       it (no setBufferSize call path), so nothing to do. */
}

/* Read up to `want` code units from `input` into `dst`. Returns count read,
   or -1 on EOF (matching Java Reader.read contract). */
static int32_t input_read(StdTokenizerImpl *s, char16_t *dst, int32_t want) {
    int32_t avail = s->input_len - s->input_pos;
    if (avail <= 0) return -1;
    int32_t n = avail < want ? avail : want;
    memcpy(dst, s->input + s->input_pos, (size_t)n * sizeof(char16_t));
    s->input_pos += n;
    return n;
}

/* Read a single code unit, or -1 on EOF. */
static int32_t input_read1(StdTokenizerImpl *s) {
    if (s->input_pos >= s->input_len) return -1;
    return (int32_t)(uint16_t)s->input[s->input_pos++];
}

/* Ports zzRefill(). Returns true iff end-of-input. */
static bool zz_refill(StdTokenizerImpl *s) {
    /* first: make room (if you can) */
    if (s->zzStartRead > 0) {
        s->zzEndRead += s->zzFinalHighSurrogate;
        s->zzFinalHighSurrogate = 0;
        memmove(s->zzBuffer,
                s->zzBuffer + s->zzStartRead,
                (size_t)(s->zzEndRead - s->zzStartRead) * sizeof(char16_t));
        s->zzEndRead -= s->zzStartRead;
        s->zzCurrentPos -= s->zzStartRead;
        s->zzMarkedPos -= s->zzStartRead;
        s->zzStartRead = 0;
    }

    /* fill the buffer with new input */
    int32_t requested = s->zzBufferCap - s->zzEndRead - s->zzFinalHighSurrogate;
    if (requested == 0) {
        return true;
    }
    int32_t num_read = input_read(s, s->zzBuffer + s->zzEndRead, requested);

    if (num_read > 0) {
        s->zzEndRead += num_read;
        /* Java: isHighSurrogate(zzBuffer[zzEndRead-1]) */
        char16_t last = s->zzBuffer[s->zzEndRead - 1];
        if (last >= 0xD800 && last <= 0xDBFF) {
            if (num_read == requested) {
                /* We requested too few chars to encode a full Unicode character */
                --s->zzEndRead;
                s->zzFinalHighSurrogate = 1;
                if (num_read == 1) {
                    return true;
                }
            } else {
                /* There is room in the buffer for at least one more char */
                int32_t c = input_read1(s);
                if (c == -1) {
                    return true;
                }
                s->zzBuffer[s->zzEndRead++] = (char16_t)c;
            }
        }
        /* potentially more input available */
        return false;
    }

    /* num_read < 0 (or 0 which Java treats as error) ==> end of stream */
    return true;
}

/* ── getNextToken — transliterated from Java line-for-line ──────────── */

/* Read a code point from `buf` at `i`, respecting surrogate pairs.
   Returns the code point; caller advances by `charCount(cp)`. */
static inline int32_t codepoint_at(const char16_t *buf, int32_t i, int32_t limit) {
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

int sti_get_next_token(StdTokenizerImpl *s) {
    int32_t zzInput;
    int32_t zzAction;

    /* cached fields */
    int32_t zzCurrentPosL;
    int32_t zzMarkedPosL;
    int32_t zzEndReadL = s->zzEndRead;
    char16_t *zzBufferL = s->zzBuffer;

    const int32_t *zzTransL = ZZ_TRANS;
    const int32_t *zzRowMapL = ZZ_ROWMAP;
    const int32_t *zzAttrL = ZZ_ATTRIBUTE;

    while (1) {
        zzMarkedPosL = s->zzMarkedPos;

        s->yychar += zzMarkedPosL - s->zzStartRead;

        zzAction = -1;

        zzCurrentPosL = s->zzCurrentPos = s->zzStartRead = zzMarkedPosL;

        s->zzState = ZZ_LEXSTATE[s->zzLexicalState];

        /* set up zzAction for empty match case */
        int32_t zzAttributes = zzAttrL[s->zzState];
        if ((zzAttributes & 1) == 1) {
            zzAction = s->zzState;
        }

        /* Java's `zzForAction: { while(true) { … break zzForAction; } }` —
           we use a flag + goto to exit the inner loop. */
        for (;;) {
            if (zzCurrentPosL < zzEndReadL) {
                zzInput = codepoint_at(zzBufferL, zzCurrentPosL, zzEndReadL);
                zzCurrentPosL += char_count(zzInput);
            } else if (s->zzAtEOF) {
                zzInput = -1;  /* YYEOF */
                goto after_for_action;
            } else {
                /* store back cached positions */
                s->zzCurrentPos = zzCurrentPosL;
                s->zzMarkedPos  = zzMarkedPosL;
                bool eof = zz_refill(s);
                /* get translated positions and possibly new buffer */
                zzCurrentPosL = s->zzCurrentPos;
                zzMarkedPosL  = s->zzMarkedPos;
                zzBufferL     = s->zzBuffer;
                zzEndReadL    = s->zzEndRead;
                if (eof) {
                    zzInput = -1;  /* YYEOF */
                    goto after_for_action;
                } else {
                    zzInput = codepoint_at(zzBufferL, zzCurrentPosL, zzEndReadL);
                    zzCurrentPosL += char_count(zzInput);
                }
            }
            int32_t zzNext = zzTransL[zzRowMapL[s->zzState] + zz_cmap(zzInput)];
            if (zzNext == -1) goto after_for_action;
            s->zzState = zzNext;

            zzAttributes = zzAttrL[s->zzState];
            if ((zzAttributes & 1) == 1) {
                zzAction = s->zzState;
                zzMarkedPosL = zzCurrentPosL;
                if ((zzAttributes & 8) == 8) goto after_for_action;
            }
        }
    after_for_action:

        /* store back cached position */
        s->zzMarkedPos = zzMarkedPosL;

        if (zzInput == -1 && s->zzStartRead == s->zzCurrentPos) {
            s->zzAtEOF = true;
            return STI_YYEOF;
        }

        int32_t dispatch = zzAction < 0 ? zzAction : ZZ_ACTION[zzAction];
        switch (dispatch) {
            case 1:
            case 10:
                /* Not numeric, word, ideographic, hiragana, emoji or SE Asian — ignore it. */
                break;
            case 2:
            case 11:
                return STI_NUM;
            case 3:
            case 12:
                return STI_ALPHANUM;
            case 4:
            case 13:
                return STI_EMOJI;
            case 5:
            case 14:
                return STI_SOUTHEAST_ASIAN;
            case 6:
            case 15:
                return STI_HANGUL;
            case 7:
            case 16:
                return STI_IDEOGRAPHIC;
            case 8:
            case 17:
                return STI_KATAKANA;
            case 9:
            case 18:
                return STI_HIRAGANA;
            default:
                /* ZZ_NO_MATCH — Java throws; we silently drop and continue. */
                break;
        }
    }
}

int32_t sti_yychar(const StdTokenizerImpl *s) {
    return (int32_t)s->yychar;
}

int32_t sti_yylength(const StdTokenizerImpl *s) {
    return s->zzMarkedPos - s->zzStartRead;
}

int32_t sti_copy_token(StdTokenizerImpl *s, char16_t *dst, int32_t dst_cap) {
    int32_t n = s->zzMarkedPos - s->zzStartRead;
    if (n > dst_cap) n = dst_cap;
    memcpy(dst, s->zzBuffer + s->zzStartRead, (size_t)n * sizeof(char16_t));
    return n;
}
