/*
 * UPC/EAN family decoders: EAN-13, EAN-8, UPC-A, UPC-E.
 * Ported from ZXing UPCEANReader, EAN13Reader, EAN8Reader, UPCAReader, UPCEReader.
 */
#include "zxing.h"

/* ── Constants ──────────────────────────────────────────────────── */

#define MAX_AVG_VARIANCE    0.48f
#define MAX_INDIVIDUAL_VARIANCE 0.7f

/* Start/end guard: 1-1-1 (bar, space, bar) */
static const int START_END_PATTERN[] = {1, 1, 1};
/* Middle guard: 1-1-1-1-1 */
static const int MIDDLE_PATTERN[] = {1, 1, 1, 1, 1};

/*
 * L-codes (odd parity) for digits 0-9.
 * Each digit encoded as 4 bars/spaces.
 */
static const int L_PATTERNS[10][4] = {
    {3, 2, 1, 1}, /* 0 */
    {2, 2, 2, 1}, /* 1 */
    {2, 1, 2, 2}, /* 2 */
    {1, 4, 1, 1}, /* 3 */
    {1, 1, 3, 2}, /* 4 */
    {1, 2, 3, 1}, /* 5 */
    {1, 1, 1, 4}, /* 6 */
    {1, 3, 1, 2}, /* 7 */
    {1, 2, 1, 3}, /* 8 */
    {3, 1, 1, 2}, /* 9 */
};

/*
 * L and G patterns. [0..9] = L patterns, [10..19] = G patterns.
 */
static const int L_AND_G_PATTERNS[20][4] = {
    /* L patterns (0-9) */
    {3, 2, 1, 1}, /* 0 */
    {2, 2, 2, 1}, /* 1 */
    {2, 1, 2, 2}, /* 2 */
    {1, 4, 1, 1}, /* 3 */
    {1, 1, 3, 2}, /* 4 */
    {1, 2, 3, 1}, /* 5 */
    {1, 1, 1, 4}, /* 6 */
    {1, 3, 1, 2}, /* 7 */
    {1, 2, 1, 3}, /* 8 */
    {3, 1, 1, 2}, /* 9 */
    /* G patterns (10-19) — reversed L */
    {1, 1, 2, 3}, /* 0 */
    {1, 2, 2, 2}, /* 1 */
    {2, 2, 1, 2}, /* 2 */
    {1, 1, 4, 1}, /* 3 */
    {2, 3, 1, 1}, /* 4 */
    {1, 3, 2, 1}, /* 5 */
    {4, 1, 1, 1}, /* 6 */
    {2, 1, 3, 1}, /* 7 */
    {3, 1, 2, 1}, /* 8 */
    {2, 1, 1, 3}, /* 9 */
};

/*
 * EAN-13 first digit encoding.
 * Each entry is a bitmask: bit i set means digit (5-i) uses G pattern.
 */
static const int FIRST_DIGIT_ENCODINGS[10] = {
    0x00, /* 0 = LLLLLL */
    0x0B, /* 1 = LLGLGG */
    0x0D, /* 2 = LLGGLG */
    0x0E, /* 3 = LLGGGL */
    0x13, /* 4 = LGLLGG */
    0x19, /* 5 = LGGLLG */
    0x1C, /* 6 = LGGGLL */
    0x15, /* 7 = LGLGLG */
    0x16, /* 8 = LGLGGL */
    0x1A, /* 9 = LGGLGL */
};

/* UPC-E number system 0 parity patterns (from ZXing) */
static const int UPCE_NUM_SYS_0[10] = {
    0x38, /* 0: EEEOOO */
    0x34, /* 1: EEOEOO */
    0x32, /* 2: EEOOEO */
    0x31, /* 3: EEOOOE */
    0x2C, /* 4: EOEEOO */
    0x26, /* 5: EOOEEO */
    0x23, /* 6: EOOOEE */
    0x2A, /* 7: EOEOEO */
    0x29, /* 8: EOEOOE */
    0x25, /* 9: EOOEOE */
};

/* Number system 1 patterns */
static const int UPCE_NUM_SYS_1[10] = {
    0x07, 0x0B, 0x0D, 0x0E, 0x13,
    0x19, 0x1C, 0x15, 0x16, 0x1A,
};

/* ── Helper: decode a single digit ──────────────────────────────── */

static int decode_digit(const int *counters, const int patterns[][4], int patterns_count) {
    float best_variance = MAX_AVG_VARIANCE;
    int best_match = -1;

    for (int i = 0; i < patterns_count; i++) {
        float variance = pattern_match_variance(counters, patterns[i], 4, MAX_INDIVIDUAL_VARIANCE);
        if (variance < best_variance) {
            best_variance = variance;
            best_match = i;
        }
    }
    return best_match;
}

/* ── Find start guard pattern ───────────────────────────────────── */

/* Forward decl: full guard finder used below. */
static int find_guard_pattern_from(const BitArray *row, int row_offset, bool white_first,
                                    const int *pattern, int pattern_len, int *counters,
                                    int *out_start);

/* Ports UPCEANReader.findStartGuardPattern. Repeatedly finds a START_END_PATTERN
 * match and accepts it only once there is a quiet zone (all white) before it at
 * least as wide as the guard itself; otherwise it RESTARTS the search from the
 * end of the rejected guard (nextStart) — a fresh findGuardPattern that resets
 * counters and re-skips. The prior hand-rolled version instead kept sliding one
 * window, which mis-aligned past the correct guard and made EAN/UPC decode the
 * wrong digits on most real scans. Returns the guard start (Java startRange[0])
 * and writes its end (startRange[1]) to *end_pos; -1 if none. */
static int find_start_guard(const BitArray *row, int *end_pos) {
    int counters[3];
    int next_start = 0;
    while (1) {
        int start = 0;
        int end = find_guard_pattern_from(row, next_start, false, START_END_PATTERN, 3,
                                          counters, &start);
        if (end < 0) return -1;
        next_start = end;
        /* Quiet zone before the guard, at least as wide as the guard itself. */
        int quiet_start = start - (end - start);
        if (quiet_start >= 0) {
            bool quiet = true;
            for (int q = quiet_start; q < start; q++) {
                if (ba_get(row, q)) { quiet = false; break; }
            }
            if (quiet) {
                *end_pos = end;
                return start;
            }
        }
    }
}

/* ── Find guard pattern at position ─────────────────────────────── */

/* Ports UPCEANReader.findGuardPattern. Returns the END position of the matched
 * guard (Java's startRange[1]) or -1 if none; when out_start is non-NULL it
 * receives the guard's START position (Java's startRange[0]). */
static int find_guard_pattern_from(const BitArray *row, int row_offset, bool white_first,
                                    const int *pattern, int pattern_len, int *counters,
                                    int *out_start) {
    memset(counters, 0, pattern_len * sizeof(int));
    int width = row->size;
    /* Java UPCEANReader.findGuardPattern skips to the next run of the expected
     * starting color before counting:
     *   rowOffset = whiteFirst ? row.getNextUnset(rowOffset) : row.getNextSet(rowOffset);
     * Without this, a rowOffset that lands mid-run (common on noisy / skewed
     * scans) mis-aligns the pattern by one run and the variance check fails. */
    row_offset = white_first ? ba_next_unset(row, row_offset) : ba_next_set(row, row_offset);
    bool is_white = white_first;
    int counter_pos = 0;
    int pattern_start = row_offset;

    for (int i = row_offset; i < width; i++) {
        if (ba_get(row, i) != is_white) {
            counters[counter_pos]++;
        } else {
            if (counter_pos == pattern_len - 1) {
                float variance = pattern_match_variance(counters, pattern, pattern_len,
                                                         MAX_INDIVIDUAL_VARIANCE);
                if (variance < MAX_AVG_VARIANCE) {
                    if (out_start) *out_start = pattern_start;
                    return i;
                }
                pattern_start += counters[0] + counters[1];
                for (int j = 2; j < pattern_len; j++)
                    counters[j - 2] = counters[j];
                counters[pattern_len - 2] = 0;
                counters[pattern_len - 1] = 0;
                counter_pos--;
            } else {
                counter_pos++;
            }
            counters[counter_pos] = 1;
            is_white = !is_white;
        }
    }
    return -1;
}

/* Backward-compatible wrapper: end-guard callers only need the end position. */
static int find_guard_pattern(const BitArray *row, int start, bool white_first,
                               const int *pattern, int pattern_len, int *counters) {
    return find_guard_pattern_from(row, start, white_first, pattern, pattern_len,
                                   counters, NULL);
}

/* Surface the row's horizontal extent as two ResultPoints
 * [(start,row),(end,row)], mirroring Java's UPCEANReader.decodeRow. The
 * multi-barcode reader recurses around the bounding box of these points. */
static void set_oned_points(DecodeResult *r, int start, int end, int row_number) {
    if (!r) return;
    ResultPoint pts[2] = {
        { (float)start, (float)row_number },
        { (float)end,   (float)row_number },
    };
    result_set_points(r, pts, 2);
}

/* ── EAN-13 decoder ─────────────────────────────────────────────── */

DecodeResult *decode_ean13_row(int row_number, const BitArray *row) {
    int guard_end;
    int start = find_start_guard(row, &guard_end);
    if (start < 0) return NULL;

    char result[14];
    memset(result, 0, sizeof(result));
    int pos = guard_end;
    int counters[4];
    int lg_pattern = 0;

    /* Decode 6 digits of left half */
    for (int i = 0; i < 6; i++) {
        if (!record_pattern(row, pos, counters, 4))
            return NULL;
        int digit = decode_digit(counters, L_AND_G_PATTERNS, 20);
        if (digit < 0) return NULL;
        result[i + 1] = '0' + (digit % 10);
        pos += counters[0] + counters[1] + counters[2] + counters[3];
        if (digit >= 10)
            lg_pattern |= 1 << (5 - i);
    }

    /* Determine first digit from L/G pattern */
    int first_digit = -1;
    for (int i = 0; i < 10; i++) {
        if (FIRST_DIGIT_ENCODINGS[i] == lg_pattern) {
            first_digit = i;
            break;
        }
    }
    if (first_digit < 0) return NULL;
    result[0] = '0' + first_digit;

    /* Find middle guard */
    int middle_counters[5];
    int middle_end = find_guard_pattern(row, pos, true, MIDDLE_PATTERN, 5, middle_counters);
    if (middle_end < 0) return NULL;
    pos = middle_end;

    /* Decode 6 digits of right half (R-patterns = inverted L) */
    for (int i = 0; i < 6; i++) {
        if (!record_pattern(row, pos, counters, 4))
            return NULL;
        int digit = decode_digit(counters, L_PATTERNS, 10);
        if (digit < 0) return NULL;
        result[i + 7] = '0' + digit;
        pos += counters[0] + counters[1] + counters[2] + counters[3];
    }

    /* Verify end guard */
    int end_counters[3];
    int end_pos = find_guard_pattern(row, pos, false, START_END_PATTERN, 3, end_counters);
    if (end_pos < 0)
        return NULL;

    /* Quiet zone check: at least end-guard-width of quiet after barcode */
    {
        int guard_width = end_counters[0] + end_counters[1] + end_counters[2];
        int quiet_end = end_pos + guard_width;
        if (quiet_end <= row->size) {
            for (int q = end_pos; q < quiet_end; q++) {
                if (ba_get(row, q)) return NULL;
            }
        }
    }

    /* EAN-13 checksum */
    int sum = 0;
    for (int i = 0; i < 12; i++) {
        int d = result[i] - '0';
        sum += (i & 1) ? d * 3 : d;
    }
    int check = (10 - (sum % 10)) % 10;
    if (check != result[12] - '0')
        return NULL;

    result[13] = '\0';
    DecodeResult *r = result_create(FORMAT_EAN_13, result);
    set_oned_points(r, start, end_pos, row_number);
    return r;
}

/* ── EAN-8 decoder ──────────────────────────────────────────────── */

DecodeResult *decode_ean8_row(int row_number, const BitArray *row) {
    int guard_end;
    int start = find_start_guard(row, &guard_end);
    if (start < 0) return NULL;

    char result[9];
    memset(result, 0, sizeof(result));
    int pos = guard_end;
    int counters[4];

    /* 4 left digits (L patterns) */
    for (int i = 0; i < 4; i++) {
        if (!record_pattern(row, pos, counters, 4))
            return NULL;
        int digit = decode_digit(counters, L_PATTERNS, 10);
        if (digit < 0) return NULL;
        result[i] = '0' + digit;
        pos += counters[0] + counters[1] + counters[2] + counters[3];
    }

    /* Middle guard */
    int middle_counters[5];
    int middle_end = find_guard_pattern(row, pos, true, MIDDLE_PATTERN, 5, middle_counters);
    if (middle_end < 0) return NULL;
    pos = middle_end;

    /* 4 right digits */
    for (int i = 0; i < 4; i++) {
        if (!record_pattern(row, pos, counters, 4))
            return NULL;
        int digit = decode_digit(counters, L_PATTERNS, 10);
        if (digit < 0) return NULL;
        result[i + 4] = '0' + digit;
        pos += counters[0] + counters[1] + counters[2] + counters[3];
    }

    /* End guard */
    int end_counters[3];
    int end_pos_8 = find_guard_pattern(row, pos, false, START_END_PATTERN, 3, end_counters);
    if (end_pos_8 < 0)
        return NULL;

    /* Quiet zone check after end guard */
    {
        int guard_width = end_counters[0] + end_counters[1] + end_counters[2];
        int quiet_end = end_pos_8 + guard_width;
        if (quiet_end <= row->size) {
            for (int q = end_pos_8; q < quiet_end; q++) {
                if (ba_get(row, q)) return NULL;
            }
        }
    }

    /* EAN-8 checksum */
    int sum = 0;
    for (int i = 0; i < 7; i++) {
        int d = result[i] - '0';
        sum += (i & 1) ? d : d * 3;
    }
    int check = (10 - (sum % 10)) % 10;
    if (check != result[7] - '0')
        return NULL;

    result[8] = '\0';
    DecodeResult *r = result_create(FORMAT_EAN_8, result);
    set_oned_points(r, start, end_pos_8, row_number);
    return r;
}

/* ── UPC-A decoder (wraps EAN-13) ───────────────────────────────── */

DecodeResult *decode_upca_row(int row_number, const BitArray *row) {
    DecodeResult *ean = decode_ean13_row(row_number, row);
    if (!ean) return NULL;

    if (ean->text[0] != '0') {
        result_free(ean);
        return NULL;
    }

    DecodeResult *r = result_create(FORMAT_UPC_A, ean->text + 1);
    if (r && ean->result_points_count > 0)
        result_set_points(r, ean->result_points, ean->result_points_count);
    result_free(ean);
    return r;
}

/* ── UPC-E decoder ──────────────────────────────────────────────── */

DecodeResult *decode_upce_row(int row_number, const BitArray *row) {
    int guard_end;
    int start = find_start_guard(row, &guard_end);
    if (start < 0) return NULL;

    char digits[8];
    memset(digits, 0, sizeof(digits));
    int pos = guard_end;
    int counters[4];
    int lg_pattern = 0;

    /* Decode 6 data digits */
    for (int i = 0; i < 6; i++) {
        if (!record_pattern(row, pos, counters, 4))
            return NULL;
        int digit = decode_digit(counters, L_AND_G_PATTERNS, 20);
        if (digit < 0) return NULL;
        digits[i + 1] = '0' + (digit % 10);
        pos += counters[0] + counters[1] + counters[2] + counters[3];
        if (digit >= 10)
            lg_pattern |= 1 << (5 - i);
    }

    /* Determine number system and check digit */
    int num_sys = -1, check_digit = -1;
    for (int ns = 0; ns < 2; ns++) {
        const int *table = (ns == 0) ? UPCE_NUM_SYS_0 : UPCE_NUM_SYS_1;
        for (int chk = 0; chk < 10; chk++) {
            if (table[chk] == lg_pattern) {
                num_sys = ns;
                check_digit = chk;
                goto found_parity;
            }
        }
    }
    return NULL;

found_parity:
    digits[0] = '0' + num_sys;
    digits[7] = '0' + check_digit;

    /* Verify end guard (UPC-E MIDDLE_END_PATTERN: 1,1,1,1,1,1).
     * Java UPCEReader.decodeEnd → findGuardPattern(row, endStart, true, ...):
     * whiteFirst=true because the L/G data digits end on a black bar, so the
     * "010101" end marker begins on white. Passing false here mis-aligns the
     * pattern by one run and makes every UPC-E decode fail. */
    static const int UPCE_END[] = {1, 1, 1, 1, 1, 1};
    int end_counters[6];
    int end_pos = find_guard_pattern(row, pos, true, UPCE_END, 6, end_counters);
    if (end_pos < 0)
        return NULL;

    /* Quiet zone after end guard: must be at least as wide as the end guard.
     * Java UPCEANReader.decodeRow:
     *   int quietEnd = end + (end - endRange[0]);
     *   if (quietEnd >= row.getSize() || !row.isRange(end, quietEnd, false))
     *       throw NotFoundException;
     * Note the REJECT (not clamp) when quietEnd >= size: a barcode whose quiet
     * zone would run off the right edge of the row is rejected outright. Clamping
     * instead of rejecting is what let partial/edge barcodes false-positive as
     * UPC_E where Java returns not_found. */
    {
        int guard_width = 0;
        for (int i = 0; i < 6; i++) guard_width += end_counters[i];
        int quiet_end = end_pos + guard_width;
        if (quiet_end >= row->size) return NULL;
        for (int q = end_pos; q < quiet_end; q++) {
            if (ba_get(row, q)) return NULL;
        }
    }

    /* Expand to UPC-A for checksum */
    char upca[13];
    memset(upca, '0', 12);
    upca[12] = '\0';
    upca[0] = digits[0];

    int last = digits[6] - '0';
    switch (last) {
        case 0: case 1: case 2:
            upca[1] = digits[1]; upca[2] = digits[2];
            upca[3] = '0' + last;
            upca[8] = digits[3]; upca[9] = digits[4]; upca[10] = digits[5];
            break;
        case 3:
            upca[1] = digits[1]; upca[2] = digits[2]; upca[3] = digits[3];
            upca[9] = digits[4]; upca[10] = digits[5];
            break;
        case 4:
            upca[1] = digits[1]; upca[2] = digits[2]; upca[3] = digits[3];
            upca[4] = digits[4];
            upca[10] = digits[5];
            break;
        default: /* 5-9 */
            upca[1] = digits[1]; upca[2] = digits[2]; upca[3] = digits[3];
            upca[4] = digits[4]; upca[5] = digits[5];
            upca[10] = '0' + last;
            break;
    }
    upca[11] = digits[7];

    /* UPC-A checksum */
    int sum = 0;
    for (int i = 0; i < 11; i++) {
        int d = upca[i] - '0';
        sum += (i & 1) ? d : d * 3;
    }
    int expected = (10 - (sum % 10)) % 10;
    if (expected != check_digit)
        return NULL;

    char result_str[9];
    memcpy(result_str, digits, 8);
    result_str[8] = '\0';
    DecodeResult *r = result_create(FORMAT_UPC_E, result_str);
    set_oned_points(r, start, end_pos, row_number);
    return r;
}
