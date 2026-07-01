/*
 * Code 128 decoder.
 * Ported from ZXing Code128Reader.
 */
#include "zxing.h"

/* ── Constants ──────────────────────────────────────────────────── */

#define MAX_AVG_VARIANCE        0.25f
#define MAX_INDIVIDUAL_VARIANCE 0.7f

#define CODE_SHIFT     98
#define CODE_CODE_C    99
#define CODE_CODE_B   100
#define CODE_CODE_A   101
#define CODE_FNC_1    102
#define CODE_FNC_2     97
#define CODE_FNC_3     96
#define CODE_FNC_4_A  101
#define CODE_FNC_4_B  100
#define CODE_START_A  103
#define CODE_START_B  104
#define CODE_START_C  105
#define CODE_STOP     106

static const int CODE_PATTERNS[107][6] = {
    {2,1,2,2,2,2}, {2,2,2,1,2,2}, {2,2,2,2,2,1}, {1,2,1,2,2,3},
    {1,2,1,3,2,2}, {1,3,1,2,2,2}, {1,2,2,2,1,3}, {1,2,2,3,1,2},
    {1,3,2,2,1,2}, {2,2,1,2,1,3}, {2,2,1,3,1,2}, {2,3,1,2,1,2},
    {1,1,2,2,3,2}, {1,2,2,1,3,2}, {1,2,2,2,3,1}, {1,1,3,2,2,2},
    {1,2,3,1,2,2}, {1,2,3,2,2,1}, {2,2,3,2,1,1}, {2,2,1,1,3,2},
    {2,2,1,2,3,1}, {2,1,3,2,1,2}, {2,2,3,1,1,2}, {3,1,2,1,3,1},
    {3,1,1,2,2,2}, {3,2,1,1,2,2}, {3,2,1,2,2,1}, {3,1,2,2,1,2},
    {3,2,2,1,1,2}, {3,2,2,2,1,1}, {2,1,2,1,2,3}, {2,1,2,3,2,1},
    {2,3,2,1,2,1}, {1,1,1,3,2,3}, {1,3,1,1,2,3}, {1,3,1,3,2,1},
    {1,1,2,3,1,3}, {1,3,2,1,1,3}, {1,3,2,3,1,1}, {2,1,1,3,1,3},
    {2,3,1,1,1,3}, {2,3,1,3,1,1}, {1,1,2,1,3,3}, {1,1,2,3,3,1},
    {1,3,2,1,3,1}, {1,1,3,1,2,3}, {1,1,3,3,2,1}, {1,3,3,1,2,1},
    {3,1,3,1,2,1}, {2,1,1,3,3,1}, {2,3,1,1,3,1}, {2,1,3,1,1,3},
    {2,1,3,3,1,1}, {2,1,3,1,3,1}, {3,1,1,1,2,3}, {3,1,1,3,2,1},
    {3,3,1,1,2,1}, {3,1,2,1,1,3}, {3,1,2,3,1,1}, {3,3,2,1,1,1},
    {3,1,4,1,1,1}, {2,2,1,4,1,1}, {4,3,1,1,1,1}, {1,1,1,2,2,4},
    {1,1,1,4,2,2}, {1,2,1,1,2,4}, {1,2,1,4,2,1}, {1,4,1,1,2,2},
    {1,4,1,2,2,1}, {1,1,2,2,1,4}, {1,1,2,4,1,2}, {1,2,2,1,1,4},
    {1,2,2,4,1,1}, {1,4,2,1,1,2}, {1,4,2,2,1,1}, {2,4,1,2,1,1},
    {2,2,1,1,1,4}, {4,1,3,1,1,1}, {2,4,1,1,1,2}, {1,3,4,1,1,1},
    {1,1,1,2,4,2}, {1,2,1,1,4,2}, {1,2,1,2,4,1}, {1,1,4,2,1,2},
    {1,2,4,1,1,2}, {1,2,4,2,1,1}, {4,1,1,2,1,2}, {4,2,1,1,1,2},
    {4,2,1,2,1,1}, {2,1,2,1,4,1}, {2,1,4,1,2,1}, {4,1,2,1,2,1},
    {1,1,1,1,4,3}, {1,1,1,3,4,1}, {1,3,1,1,4,1}, {1,1,4,1,1,3},
    {1,1,4,3,1,1}, {4,1,1,1,1,3}, {4,1,1,3,1,1}, {1,1,3,1,4,1},
    {1,1,4,1,3,1}, {3,1,1,1,4,1}, {4,1,1,1,3,1}, {2,1,1,4,1,2},
    {2,1,1,2,1,4}, {2,1,1,2,3,2}, /* 105 = START_C */
    {2,3,3,1,1,1}, /* 106 = STOP (first 6 of 7 bars/spaces) */
};

/* ── Find start pattern ─────────────────────────────────────────── */

static int find_start_pattern(const BitArray *row, int *start_code, int *pattern_start_out) {
    int width = row->size;
    int offset = ba_next_set(row, 0);
    int counters[6] = {0};
    int counter_pos = 0;
    int pattern_start = offset;

    for (int i = offset; i < width; i++) {
        if (ba_get(row, i) != (bool)(counter_pos & 1)) {
            counters[counter_pos]++;
        } else {
            if (counter_pos == 5) {
                float best_var = MAX_AVG_VARIANCE;
                int best = -1;
                for (int code = CODE_START_A; code <= CODE_START_C; code++) {
                    float v = pattern_match_variance(counters, CODE_PATTERNS[code], 6,
                                                      MAX_INDIVIDUAL_VARIANCE);
                    if (v < best_var) { best_var = v; best = code; }
                }
                if (best >= 0) {
                    /* Java Code128Reader: row.isRange(Math.max(0, patternStart -
                     * (i - patternStart)/2), patternStart, false) — the quiet zone
                     * is HALF the start-pattern width and CLAMPED to 0, not the
                     * full width rejected when negative. The full-width + reject
                     * form dropped Code128 barcodes that start near the left edge. */
                    int quiet_start = pattern_start - (i - pattern_start) / 2;
                    if (quiet_start < 0) quiet_start = 0;
                    bool quiet = true;
                    for (int q = quiet_start; q < pattern_start; q++)
                        if (ba_get(row, q)) { quiet = false; break; }
                    if (quiet) {
                        *start_code = best;
                        *pattern_start_out = pattern_start;
                        return i;
                    }
                }
                pattern_start += counters[0] + counters[1];
                for (int j = 2; j < 6; j++) counters[j-2] = counters[j];
                counters[4] = 0; counters[5] = 0;
                counter_pos--;
            } else {
                counter_pos++;
            }
            counters[counter_pos] = 1;
        }
    }
    return -1;
}

static int decode_code(const BitArray *row, int *pos_ptr) {
    int counters[6];
    if (!record_pattern(row, *pos_ptr, counters, 6))
        return -1;

    float best_var = MAX_AVG_VARIANCE;
    int best = -1;
    for (int i = 0; i < 107; i++) {
        float v = pattern_match_variance(counters, CODE_PATTERNS[i], 6, MAX_INDIVIDUAL_VARIANCE);
        if (v < best_var) { best_var = v; best = i; }
    }
    if (best >= 0)
        *pos_ptr += counters[0]+counters[1]+counters[2]+counters[3]+counters[4]+counters[5];
    return best;
}

/* ── Main decoder ───────────────────────────────────────────────── */

DecodeResult *decode_code128_row(int row_number, const BitArray *row) {
    (void)row_number;

    int start_code, pattern_start;
    int pos = find_start_pattern(row, &start_code, &pattern_start);
    if (pos < 0) return NULL;

    int code_set;
    switch (start_code) {
        case CODE_START_A: code_set = 'A'; break;
        case CODE_START_B: code_set = 'B'; break;
        case CODE_START_C: code_set = 'C'; break;
        default: return NULL;
    }

    char result[256];
    int rlen = 0;
    long checksum = start_code;
    int multiplier = 0;
    bool done = false;
    bool shifted = false;
    int last_code = start_code;
    int last_char_count = 0; /* chars added by last data code */

    while (!done && pos < row->size) {
        int code = decode_code(row, &pos);
        if (code < 0) return NULL;

        if (code != CODE_STOP) {
            last_code = code;
            multiplier++;
            checksum += (long)multiplier * code;
        }

        int actual_cs = code_set;
        if (shifted) {
            shifted = false;
            actual_cs = (code_set == 'A') ? 'B' : 'A';
        }

        if (code != CODE_STOP)
            last_char_count = 0;

        switch (code) {
            case CODE_STOP:
                done = true;
                break;
            case CODE_FNC_1:
            case CODE_FNC_2:
            case CODE_FNC_3:
                break;
            case CODE_SHIFT:
                shifted = true;
                break;
            case CODE_CODE_A:
                if (actual_cs != 'A') code_set = 'A';
                /* else FNC_4 in code set A — ignore */
                break;
            case CODE_CODE_B:
                if (actual_cs != 'B') code_set = 'B';
                break;
            case CODE_CODE_C:
                code_set = 'C';
                break;
            default:
                if (!done) {
                    switch (actual_cs) {
                        case 'A':
                            if (code < 64) {
                                result[rlen++] = (char)(code + ' ');
                                last_char_count = 1;
                            } else if (code < 96) {
                                result[rlen++] = (char)(code - 64);
                                last_char_count = 1;
                            }
                            break;
                        case 'B':
                            if (code < 96) {
                                result[rlen++] = (char)(code + ' ');
                                last_char_count = 1;
                            }
                            break;
                        case 'C':
                            if (code < 100) {
                                if (code < 10) {
                                    result[rlen++] = '0';
                                    result[rlen++] = '0' + code;
                                    last_char_count = 2;
                                } else {
                                    result[rlen++] = '0' + (code / 10);
                                    result[rlen++] = '0' + (code % 10);
                                    last_char_count = 2;
                                }
                            }
                            break;
                    }
                }
                break;
        }
        if (rlen >= 250) return NULL;
    }

    if (!done) return NULL;
    if (rlen == 0) return NULL;

    /* Verify checksum: (checksum - last_code * multiplier) % 103 == last_code */
    long check_total = checksum - (long)multiplier * last_code;
    if (check_total % 103 != last_code)
        return NULL;

    /* Remove check character(s) from result */
    rlen -= last_char_count;
    if (rlen < 1) return NULL;
    result[rlen] = '\0';

    return result_create(FORMAT_CODE_128, result);
}
