/*
 * Code 39 decoder.
 * Ported from ZXing Code39Reader.
 */
#include "zxing.h"

/* ── Constants ──────────────────────────────────────────────────── */

#define MAX_AVG_VARIANCE        0.38f
#define MAX_INDIVIDUAL_VARIANCE 0.78f

static const char ALPHABET[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-. $/+%*";

/*
 * Each character is encoded as 9 bars/spaces (5 bars, 4 spaces).
 * 3 of 9 elements are wide. Encoding as a 9-bit bitmask: 1=wide, 0=narrow.
 * These values match ZXing Code39Reader.CHARACTER_ENCODINGS exactly.
 */
static const int CHARACTER_ENCODINGS[] = {
    52,   /* 0 */
    289,  /* 1 */
    97,   /* 2 */
    352,  /* 3 */
    49,   /* 4 */
    304,  /* 5 */
    112,  /* 6 */
    37,   /* 7 */
    292,  /* 8 */
    100,  /* 9 */
    265,  /* A */
    73,   /* B */
    328,  /* C */
    25,   /* D */
    280,  /* E */
    88,   /* F */
    13,   /* G */
    268,  /* H */
    76,   /* I */
    28,   /* J */
    259,  /* K */
    67,   /* L */
    322,  /* M */
    19,   /* N */
    274,  /* O */
    82,   /* P */
    7,    /* Q */
    262,  /* R */
    70,   /* S */
    22,   /* T */
    385,  /* U */
    193,  /* V */
    448,  /* W */
    145,  /* X */
    400,  /* Y */
    208,  /* Z */
    133,  /* - */
    388,  /* . */
    196,  /* (space) */
    168,  /* $ */
    162,  /* / */
    138,  /* + */
    42,   /* % */
    148,  /* * (start/stop) */
};

#define NUM_CHARS 44
#define STAR_CHAR 43

/* ── Narrow-wide pattern to integer ─────────────────────────────── */

static int to_narrow_wide_pattern(const int *counters) {
    int min_val = counters[0], max_val = counters[0];
    for (int i = 1; i < 9; i++) {
        if (counters[i] < min_val) min_val = counters[i];
        if (counters[i] > max_val) max_val = counters[i];
    }
    int threshold = (min_val + max_val) / 2;

    int narrow_sum = 0, narrow_count = 0;
    int wide_sum = 0, wide_count = 0;
    for (int i = 0; i < 9; i++) {
        if (counters[i] <= threshold) {
            narrow_sum += counters[i];
            narrow_count++;
        } else {
            wide_sum += counters[i];
            wide_count++;
        }
    }

    if (wide_count != 3) return -1;

    float narrow_avg = (float)narrow_sum / narrow_count;
    float wide_avg = (float)wide_sum / wide_count;
    if (wide_avg < narrow_avg * 1.5f) return -1;

    int pattern = 0;
    float mid = (narrow_avg + wide_avg) / 2.0f;
    for (int i = 0; i < 9; i++) {
        if (counters[i] > mid)
            pattern |= 1 << (8 - i);
    }
    return pattern;
}

/* ── Find asterisk start pattern ────────────────────────────────── */

static int find_asterisk(const BitArray *row, int *end_pos) {
    int width = row->size;
    int offset = ba_next_set(row, 0);
    int counters[9];
    memset(counters, 0, sizeof(counters));
    int counter_pos = 0;
    int pattern_start = offset;

    for (int i = offset; i < width; i++) {
        if (ba_get(row, i) != (bool)(counter_pos & 1)) {
            counters[counter_pos]++;
        } else {
            if (counter_pos == 8) {
                int pattern = to_narrow_wide_pattern(counters);
                if (pattern == CHARACTER_ENCODINGS[STAR_CHAR]) {
                    int sz = i - pattern_start;
                    int quiet_start = pattern_start - sz / 2;
                    if (quiet_start >= 0) {
                        bool quiet = true;
                        for (int q = quiet_start; q < pattern_start; q++)
                            if (ba_get(row, q)) { quiet = false; break; }
                        if (quiet) {
                            *end_pos = i;
                            return pattern_start;
                        }
                    }
                }
                pattern_start += counters[0] + counters[1];
                for (int j = 2; j < 9; j++) counters[j - 2] = counters[j];
                counters[7] = 0;
                counters[8] = 0;
                counter_pos -= 2;
            } else {
                counter_pos++;
            }
            counters[counter_pos] = 1;
        }
    }
    return -1;
}

/* ── Main Code 39 decoder ──────────────────────────────────────── */

DecodeResult *decode_code39_row(int row_number, const BitArray *row) {
    (void)row_number;

    int end_pos;
    if (find_asterisk(row, &end_pos) < 0) return NULL;

    char result[256];
    int rlen = 0;
    int pos = end_pos;
    int counters[9];

    /* Skip inter-character space */
    pos = ba_next_set(row, pos);

    while (pos < row->size) {
        if (!record_pattern(row, pos, counters, 9))
            break;

        int pattern = to_narrow_wide_pattern(counters);
        if (pattern < 0) return NULL;

        int ch = -1;
        for (int i = 0; i < NUM_CHARS; i++) {
            if (CHARACTER_ENCODINGS[i] == pattern) {
                ch = i;
                break;
            }
        }
        if (ch < 0) return NULL;
        if (ch == STAR_CHAR) break; /* stop character */

        result[rlen++] = ALPHABET[ch];
        if (rlen >= 250) return NULL;

        for (int i = 0; i < 9; i++) pos += counters[i];
        pos = ba_next_set(row, pos);
    }

    if (rlen == 0) return NULL;
    result[rlen] = '\0';

    return result_create(FORMAT_CODE_39, result);
}
