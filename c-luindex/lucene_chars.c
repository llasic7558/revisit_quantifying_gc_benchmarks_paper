#include "lucene_chars.h"

int32_t lc_utf8_to_utf16(const char *utf8, int32_t utf8_len,
                         char16_t *out, int32_t out_cap) {
    int32_t i = 0, o = 0;
    while (i < utf8_len) {
        uint8_t b0 = (uint8_t)utf8[i];
        int32_t cp;
        int32_t adv;
        if (b0 < 0x80) { cp = b0; adv = 1; }
        else if ((b0 & 0xE0) == 0xC0 && i + 1 < utf8_len) {
            cp = ((b0 & 0x1F) << 6) | (utf8[i+1] & 0x3F);
            adv = 2;
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < utf8_len) {
            cp = ((b0 & 0x0F) << 12) | ((utf8[i+1] & 0x3F) << 6) | (utf8[i+2] & 0x3F);
            adv = 3;
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < utf8_len) {
            cp = ((b0 & 0x07) << 18) | ((utf8[i+1] & 0x3F) << 12) |
                 ((utf8[i+2] & 0x3F) << 6) | (utf8[i+3] & 0x3F);
            adv = 4;
        } else { cp = 0xFFFD; adv = 1; }

        if (cp < 0x10000) {
            if (o >= out_cap) return o;
            out[o++] = (char16_t)cp;
        } else {
            if (o + 1 >= out_cap) return o;
            cp -= 0x10000;
            out[o++] = (char16_t)(0xD800 | (cp >> 10));
            out[o++] = (char16_t)(0xDC00 | (cp & 0x3FF));
        }
        i += adv;
    }
    return o;
}

int32_t lc_utf16_to_utf8(const char16_t *utf16, int32_t utf16_len,
                         char *out, int32_t out_cap) {
    int32_t i = 0, o = 0;
    while (i < utf16_len) {
        uint32_t u = utf16[i++];
        if (u >= 0xD800 && u <= 0xDBFF && i < utf16_len) {
            uint32_t low = utf16[i++];
            u = 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00);
        }
        if (u < 0x80) {
            if (o + 1 > out_cap) return o;
            out[o++] = (char)u;
        } else if (u < 0x800) {
            if (o + 2 > out_cap) return o;
            out[o++] = (char)(0xC0 | (u >> 6));
            out[o++] = (char)(0x80 | (u & 0x3F));
        } else if (u < 0x10000) {
            if (o + 3 > out_cap) return o;
            out[o++] = (char)(0xE0 | (u >> 12));
            out[o++] = (char)(0x80 | ((u >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (u & 0x3F));
        } else {
            if (o + 4 > out_cap) return o;
            out[o++] = (char)(0xF0 | (u >> 18));
            out[o++] = (char)(0x80 | ((u >> 12) & 0x3F));
            out[o++] = (char)(0x80 | ((u >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (u & 0x3F));
        }
    }
    return o;
}

int32_t lc_codepoint_at(const char16_t *buf, int32_t i, int32_t limit) {
    uint32_t high = buf[i];
    if (high >= 0xD800 && high <= 0xDBFF && i + 1 < limit) {
        uint32_t low = buf[i + 1];
        if (low >= 0xDC00 && low <= 0xDFFF) {
            return (int32_t)(0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00));
        }
    }
    return (int32_t)high;
}

int32_t lc_code_point_to_chars(int32_t cp, char16_t *buf, int32_t i) {
    if (cp < 0x10000) {
        buf[i] = (char16_t)cp;
        return 1;
    }
    cp -= 0x10000;
    buf[i]     = (char16_t)(0xD800 | (cp >> 10));
    buf[i + 1] = (char16_t)(0xDC00 | (cp & 0x3FF));
    return 2;
}
