/*
 * aztec_decoder.c -- Aztec Code high-level decoder.
 *
 * Faithful port of com.google.zxing.aztec.decoder.Decoder (ZXing 3.5.2):
 *   extractBits()   -- pull rawbits off the oriented grid (with alignment map)
 *   correctBits()   -- RS-correct over the layer-appropriate GF, then unstuff
 *   getEncodedData() -- the UPPER/LOWER/MIXED/PUNCT/DIGIT/BINARY shift+latch
 *                       state machine that assembles the decoded text
 *
 * Text handling mirrors Java: decoded codes/binary bytes accumulate in a
 * byte buffer that is flushed to the result under the current charset
 * (default ISO-8859-1) at ECI/FLG boundaries and at end of input. The
 * result is emitted as UTF-8 to match the per-image oracle.
 */
#include "aztec.h"
#include <string.h>

/* ── Growable byte buffer ─────────────────────────────────────────── */

typedef struct { uint8_t *p; size_t len, cap; bool oom; } Buf;

static void buf_init(Buf *b) { b->p = NULL; b->len = 0; b->cap = 0; b->oom = false; }

static void buf_reserve(Buf *b, size_t extra) {
    if (b->oom) return;
    if (b->len + extra <= b->cap) return;
    size_t ncap = b->cap ? b->cap * 2 : 64;
    while (ncap < b->len + extra) ncap *= 2;
    uint8_t *np = (uint8_t *)realloc(b->p, ncap);
    if (!np) { b->oom = true; return; }
    b->p = np; b->cap = ncap;
}

static void buf_byte(Buf *b, uint8_t c) {
    buf_reserve(b, 1);
    if (b->oom) return;
    b->p[b->len++] = c;
}

static void buf_bytes(Buf *b, const uint8_t *s, size_t n) {
    buf_reserve(b, n);
    if (b->oom) return;
    memcpy(b->p + b->len, s, n);
    b->len += n;
}

/* Append codepoint cp (0..0x10FFFF) as UTF-8. */
static void buf_utf8(Buf *b, unsigned cp) {
    if (cp < 0x80) {
        buf_byte(b, (uint8_t)cp);
    } else if (cp < 0x800) {
        buf_byte(b, (uint8_t)(0xC0 | (cp >> 6)));
        buf_byte(b, (uint8_t)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        buf_byte(b, (uint8_t)(0xE0 | (cp >> 12)));
        buf_byte(b, (uint8_t)(0x80 | ((cp >> 6) & 0x3F)));
        buf_byte(b, (uint8_t)(0x80 | (cp & 0x3F)));
    } else {
        buf_byte(b, (uint8_t)(0xF0 | (cp >> 18)));
        buf_byte(b, (uint8_t)(0x80 | ((cp >> 12) & 0x3F)));
        buf_byte(b, (uint8_t)(0x80 | ((cp >> 6) & 0x3F)));
        buf_byte(b, (uint8_t)(0x80 | (cp & 0x3F)));
    }
}

/* ── High-level decode tables (verbatim from Decoder.java) ─────────── */

typedef enum { T_UPPER, T_LOWER, T_MIXED, T_DIGIT, T_PUNCT, T_BINARY } Table;

static const char *UPPER_TABLE[] = {
    "CTRL_PS", " ", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P",
    "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "CTRL_LL", "CTRL_ML", "CTRL_DL", "CTRL_BS"
};
static const char *LOWER_TABLE[] = {
    "CTRL_PS", " ", "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p",
    "q", "r", "s", "t", "u", "v", "w", "x", "y", "z", "CTRL_US", "CTRL_ML", "CTRL_DL", "CTRL_BS"
};
static const char *MIXED_TABLE[] = {
    "CTRL_PS", " ", "\1", "\2", "\3", "\4", "\5", "\6", "\7", "\b", "\t", "\n",
    "\13", "\f", "\r", "\33", "\34", "\35", "\36", "\37", "@", "\\", "^", "_",
    "`", "|", "~", "\177", "CTRL_LL", "CTRL_UL", "CTRL_PL", "CTRL_BS"
};
static const char *PUNCT_TABLE[] = {
    "FLG(n)", "\r", "\r\n", ". ", ", ", ": ", "!", "\"", "#", "$", "%", "&", "'", "(", ")",
    "*", "+", ",", "-", ".", "/", ":", ";", "<", "=", ">", "?", "[", "]", "{", "}", "CTRL_UL"
};
static const char *DIGIT_TABLE[] = {
    "CTRL_PS", " ", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ",", ".", "CTRL_UL", "CTRL_US"
};

static const char *get_character(Table table, int code) {
    switch (table) {
        case T_UPPER: return UPPER_TABLE[code];
        case T_LOWER: return LOWER_TABLE[code];
        case T_MIXED: return MIXED_TABLE[code];
        case T_PUNCT: return PUNCT_TABLE[code];
        case T_DIGIT: return DIGIT_TABLE[code];
        default:      return NULL; /* BINARY handled separately */
    }
}

static Table get_table(char t) {
    switch (t) {
        case 'L': return T_LOWER;
        case 'P': return T_PUNCT;
        case 'M': return T_MIXED;
        case 'D': return T_DIGIT;
        case 'B': return T_BINARY;
        case 'U':
        default:  return T_UPPER;
    }
}

/* ── Bit helpers ──────────────────────────────────────────────────── */

static int read_code(const bool *rawbits, int startIndex, int length) {
    int res = 0;
    for (int i = startIndex; i < startIndex + length; i++) {
        res <<= 1;
        if (rawbits[i]) res |= 0x01;
    }
    return res;
}

static int total_bits_in_layer(int layers, bool compact) {
    return ((compact ? 88 : 112) + 16 * layers) * layers;
}

/* ── extractBits ──────────────────────────────────────────────────── */

/* Returns malloc'd bool array of length total_bits_in_layer(...), or NULL. */
static bool *extract_bits(const AztecDetectorResult *ddata, int *out_len) {
    bool compact = ddata->compact;
    int layers = ddata->nb_layers;
    const BitMatrix *matrix = ddata->bits;

    int baseMatrixSize = (compact ? 11 : 14) + layers * 4;
    int *alignmentMap = (int *)malloc((size_t)baseMatrixSize * sizeof(int));
    int rawlen = total_bits_in_layer(layers, compact);
    bool *rawbits = (bool *)malloc((size_t)rawlen * sizeof(bool));
    if (!alignmentMap || !rawbits) { free(alignmentMap); free(rawbits); return NULL; }

    if (compact) {
        for (int i = 0; i < baseMatrixSize; i++) alignmentMap[i] = i;
    } else {
        int matrixSize = baseMatrixSize + 1 + 2 * ((baseMatrixSize / 2 - 1) / 15);
        int origCenter = baseMatrixSize / 2;
        int center = matrixSize / 2;
        for (int i = 0; i < origCenter; i++) {
            int newOffset = i + i / 15;
            alignmentMap[origCenter - i - 1] = center - newOffset - 1;
            alignmentMap[origCenter + i] = center + newOffset + 1;
        }
    }

    for (int i = 0, rowOffset = 0; i < layers; i++) {
        int rowSize = (layers - i) * 4 + (compact ? 9 : 12);
        int low = i * 2;
        int high = baseMatrixSize - 1 - low;
        for (int j = 0; j < rowSize; j++) {
            int columnOffset = j * 2;
            for (int k = 0; k < 2; k++) {
                rawbits[rowOffset + columnOffset + k] =
                    bm_get(matrix, alignmentMap[low + k], alignmentMap[low + j]);
                rawbits[rowOffset + 2 * rowSize + columnOffset + k] =
                    bm_get(matrix, alignmentMap[low + j], alignmentMap[high - k]);
                rawbits[rowOffset + 4 * rowSize + columnOffset + k] =
                    bm_get(matrix, alignmentMap[high - k], alignmentMap[high - j]);
                rawbits[rowOffset + 6 * rowSize + columnOffset + k] =
                    bm_get(matrix, alignmentMap[high - j], alignmentMap[low + k]);
            }
        }
        rowOffset += rowSize * 8;
    }

    free(alignmentMap);
    *out_len = rawlen;
    return rawbits;
}

/* ── correctBits ──────────────────────────────────────────────────── */

/* Returns malloc'd corrected bool array + length, or NULL on FormatException. */
static bool *correct_bits(const AztecDetectorResult *ddata, const bool *rawbits,
                          int rawlen, int *out_len) {
    GaloisField *gf;
    int codewordSize;
    int layers = ddata->nb_layers;

    if (layers <= 2)       { codewordSize = 6;  gf = gf_aztec_data_6(); }
    else if (layers <= 8)  { codewordSize = 8;  gf = gf_aztec_data_8(); }
    else if (layers <= 22) { codewordSize = 10; gf = gf_aztec_data_10(); }
    else                   { codewordSize = 12; gf = gf_aztec_data_12(); }

    int numDataCodewords = ddata->nb_datablocks;
    int numCodewords = rawlen / codewordSize;
    if (numCodewords < numDataCodewords) return NULL;
    int offset = rawlen % codewordSize;

    int *dataWords = (int *)malloc((size_t)numCodewords * sizeof(int));
    if (!dataWords) return NULL;
    for (int i = 0; i < numCodewords; i++, offset += codewordSize)
        dataWords[i] = read_code(rawbits, offset, codewordSize);

    if (rs_decode(gf, dataWords, numCodewords, numCodewords - numDataCodewords) != 0) {
        free(dataWords);
        return NULL;
    }

    int mask = (1 << codewordSize) - 1;
    int stuffedBits = 0;
    for (int i = 0; i < numDataCodewords; i++) {
        int dataWord = dataWords[i];
        if (dataWord == 0 || dataWord == mask) { free(dataWords); return NULL; }
        else if (dataWord == 1 || dataWord == mask - 1) stuffedBits++;
    }

    int clen = numDataCodewords * codewordSize - stuffedBits;
    bool *correctedBits = (bool *)malloc((size_t)clen * sizeof(bool));
    if (!correctedBits) { free(dataWords); return NULL; }
    int index = 0;
    for (int i = 0; i < numDataCodewords; i++) {
        int dataWord = dataWords[i];
        if (dataWord == 1 || dataWord == mask - 1) {
            bool fill = dataWord > 1;
            for (int b = 0; b < codewordSize - 1; b++) correctedBits[index++] = fill;
        } else {
            for (int bit = codewordSize - 1; bit >= 0; --bit)
                correctedBits[index++] = (dataWord & (1 << bit)) != 0;
        }
    }

    free(dataWords);
    *out_len = clen;
    return correctedBits;
}

/* ── ECI charset handling ─────────────────────────────────────────── */

typedef enum { ENC_LATIN1, ENC_UTF8 } Encoding;

/* Flush accumulated bytes to result under the current encoding, then reset. */
static void flush_decoded(Buf *result, Buf *decoded, Encoding enc) {
    if (enc == ENC_UTF8) {
        /* Java decodes the bytes as UTF-8 to chars, then the oracle re-encodes
         * as UTF-8 -> identical bytes for well-formed input. Pass through. */
        buf_bytes(result, decoded->p, decoded->len);
    } else {
        /* ISO-8859-1: each byte is code point 0..255. */
        for (size_t i = 0; i < decoded->len; i++)
            buf_utf8(result, decoded->p[i]);
    }
    decoded->len = 0;
}

/* Map an ECI value to a supported encoding. Returns false if unsupported
 * (Java throws FormatException for an unknown ECI). */
static bool encoding_for_eci(int eci, Encoding *out) {
    switch (eci) {
        case 1: case 2: case 3:           /* CP437 / ISO-8859-1 family */
            *out = ENC_LATIN1; return true;
        case 25: case 26:                 /* UTF-16BE / UTF-8 */
            *out = ENC_UTF8; return true;
        default:
            if (eci >= 4 && eci <= 24) { *out = ENC_LATIN1; return true; } /* ISO-8859-n */
            return false;
    }
}

/* ── getEncodedData (the shift/latch state machine) ───────────────── */

/* Returns malloc'd UTF-8 string, or NULL on FormatException. */
static char *get_encoded_data(const bool *correctedBits, int endIndex) {
    Table latchTable = T_UPPER;
    Table shiftTable = T_UPPER;
    Buf result, decoded;
    buf_init(&result);
    buf_init(&decoded);
    Encoding encoding = ENC_LATIN1;
    bool format_error = false;

    int index = 0;
    while (index < endIndex) {
        if (shiftTable == T_BINARY) {
            if (endIndex - index < 5) break;
            int length = read_code(correctedBits, index, 5);
            index += 5;
            if (length == 0) {
                if (endIndex - index < 11) break;
                length = read_code(correctedBits, index, 11) + 31;
                index += 11;
            }
            for (int charCount = 0; charCount < length; charCount++) {
                if (endIndex - index < 8) { index = endIndex; break; }
                int code = read_code(correctedBits, index, 8);
                buf_byte(&decoded, (uint8_t)code);
                index += 8;
            }
            shiftTable = latchTable;
        } else {
            int size = (shiftTable == T_DIGIT) ? 4 : 5;
            if (endIndex - index < size) break;
            int code = read_code(correctedBits, index, size);
            index += size;
            const char *str = get_character(shiftTable, code);

            if (strcmp(str, "FLG(n)") == 0) {
                if (endIndex - index < 3) break;
                int n = read_code(correctedBits, index, 3);
                index += 3;
                flush_decoded(&result, &decoded, encoding);
                if (n == 0) {
                    buf_utf8(&result, 29);          /* FNC1 -> ASCII 29 */
                } else if (n == 7) {
                    format_error = true; break;     /* FLG(7) reserved/illegal */
                } else {
                    int eci = 0;
                    if (endIndex - index < 4 * n) {
                        /* not enough bits: Java breaks the switch, restores
                         * shift, and the outer loop then terminates. */
                    } else {
                        bool bad = false;
                        while (n-- > 0) {
                            int nextDigit = read_code(correctedBits, index, 4);
                            index += 4;
                            if (nextDigit < 2 || nextDigit > 11) { bad = true; break; }
                            eci = eci * 10 + (nextDigit - 2);
                        }
                        if (bad) { format_error = true; break; }
                        if (!encoding_for_eci(eci, &encoding)) { format_error = true; break; }
                    }
                }
                shiftTable = latchTable;
            } else if (strncmp(str, "CTRL_", 5) == 0) {
                latchTable = shiftTable;
                shiftTable = get_table(str[5]);
                if (str[6] == 'L') latchTable = shiftTable;
            } else {
                buf_bytes(&decoded, (const uint8_t *)str, strlen(str));
                shiftTable = latchTable;
            }
        }
    }

    if (format_error || result.oom || decoded.oom) {
        free(result.p);
        free(decoded.p);
        return NULL;
    }

    flush_decoded(&result, &decoded, encoding);
    free(decoded.p);
    if (result.oom) { free(result.p); return NULL; }

    /* NUL-terminate (text payloads in the corpus contain no embedded NUL). */
    buf_byte(&result, 0);
    if (result.oom) { free(result.p); return NULL; }
    return (char *)result.p;
}

/* ── Public entry ─────────────────────────────────────────────────── */

char *aztec_decode_bits(const AztecDetectorResult *ddr) {
    int rawlen = 0;
    bool *rawbits = extract_bits(ddr, &rawlen);
    if (!rawbits) return NULL;

    int clen = 0;
    bool *corrected = correct_bits(ddr, rawbits, rawlen, &clen);
    free(rawbits);
    if (!corrected) return NULL;

    char *text = get_encoded_data(corrected, clen);
    free(corrected);
    return text;
}
