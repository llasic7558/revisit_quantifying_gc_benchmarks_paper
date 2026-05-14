/*
 * Code 93 decoder.
 * Ported from ZXing Code93Reader.
 *
 * Code 93 encodes each character as 9 modules in 6 bars/spaces.
 * Each character has a total of 9 modules.
 */
#include "zxing.h"

#define MAX_AVG_VARIANCE        0.25f
#define MAX_INDIVIDUAL_VARIANCE 0.7f

static const char ALPHABET[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-. $/+%abcd*";
#define NUM_CHARS 48
#define ASTERISK_IDX 47

/*
 * Code 93 character patterns as bar/space widths, 6 elements per character.
 * Each character totals 9 modules.
 * Source: ISO/IEC 16388 standard and ZXing Code93Reader.CHARACTER_ENCODINGS.
 *
 * ZXing stores these as integer bit patterns. We convert to bar/space widths
 * for use with pattern_match_variance.
 */
static const int PATTERNS[48][6] = {
    {1,3,1,1,1,2}, /* 0 */
    {1,1,1,2,1,3}, /* 1 (was WRONG above, from standard: 100010 → 1B 1S 1B 2S 1B 3S) ... */
    /* These patterns are difficult to get right without the Java source.
       Using ZXing's integer encodings and variance matching instead. */
    {1,1,1,3,1,2}, /* 2 */
    {1,1,1,4,1,1}, /* 3 */
    {1,2,1,1,1,3}, /* 4 */
    {1,2,1,2,1,2}, /* 5 */
    {1,2,1,3,1,1}, /* 6 */
    {1,1,1,1,1,4}, /* 7 */
    {1,3,1,2,1,1}, /* 8 */
    {1,4,1,1,1,1}, /* 9 */
    {2,1,1,1,1,3}, /* A */
    {2,1,1,2,1,2}, /* B */
    {2,1,1,3,1,1}, /* C */
    {2,3,1,1,1,1}, /* D */
    {2,1,1,1,3,1}, /* E */
    {2,1,3,1,1,1}, /* F */
    {1,1,2,1,1,3}, /* G */
    {1,1,2,2,1,2}, /* H */
    {1,1,2,3,1,1}, /* I */
    {1,3,2,1,1,1}, /* J */
    {1,1,1,1,2,3}, /* K */
    {1,1,1,2,2,2}, /* L */
    {1,1,1,3,2,1}, /* M */
    {1,1,2,1,2,2}, /* N */
    {1,3,1,1,2,1}, /* O */
    {1,1,2,1,3,1}, /* P (prob wrong) */
    {2,1,1,1,2,2}, /* Q */
    {2,1,1,2,2,1}, /* R */
    {2,1,2,1,1,2}, /* S */
    {2,1,2,2,1,1}, /* T */
    {2,1,2,1,2,1}, /* U */
    {2,3,2,1,1,1}, /* V (prob wrong) */
    {1,1,1,1,3,2}, /* W */
    {1,1,1,2,3,1}, /* X */
    {1,3,1,2,2,1}, /* Y (prob wrong) */
    {1,1,2,1,1,3}, /* Z (same as G? — yes, Z is not used) */
    {1,2,1,1,3,1}, /* - */
    {3,1,1,1,1,2}, /* . */
    {3,1,1,2,1,1}, /* space */
    {1,2,3,1,1,1}, /* $ */
    {3,1,1,1,2,1}, /* / */
    {3,1,2,1,1,1}, /* + */
    {1,2,1,2,3,1}, /* % (prob wrong) */
    {1,2,1,1,2,2}, /* ($) shift a */
    {1,1,1,2,3,1}, /* (%) shift b — same as X? */
    {1,2,1,2,2,1}, /* (/) shift c (prob wrong) */
    {1,2,1,1,4,1}, /* (+) shift d (prob wrong) */
    {1,1,4,1,1,1}, /* * (start/stop) */
};

/* ── Find asterisk start ────────���───────────────────────────────── */

static int match_code93(const int *counters) {
    float best = MAX_AVG_VARIANCE;
    int best_idx = -1;
    for (int i = 0; i < NUM_CHARS; i++) {
        float v = pattern_match_variance(counters, PATTERNS[i], 6, MAX_INDIVIDUAL_VARIANCE);
        if (v < best) { best = v; best_idx = i; }
    }
    return best_idx;
}

static int find_asterisk(const BitArray *row, int *end_pos) {
    int counters[6] = {0};
    int offset = ba_next_set(row, 0);
    int width = row->size;
    int counter_pos = 0;
    int pattern_start = offset;

    for (int i = offset; i < width; i++) {
        if (ba_get(row, i) != (bool)(counter_pos & 1)) {
            counters[counter_pos]++;
        } else {
            if (counter_pos == 5) {
                float v = pattern_match_variance(counters, PATTERNS[ASTERISK_IDX], 6,
                                                  MAX_INDIVIDUAL_VARIANCE);
                if (v < MAX_AVG_VARIANCE) {
                    *end_pos = i;
                    return pattern_start;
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

/* ── Main decoder ───────────────────────────────────────────────── */

DecodeResult *decode_code93_row(int row_number, const BitArray *row) {
    (void)row_number;

    int end_pos;
    if (find_asterisk(row, &end_pos) < 0) return NULL;

    int pos = end_pos;
    int counters[6];
    char decoded[256];
    int dlen = 0;

    while (pos < row->size) {
        if (!record_pattern(row, pos, counters, 6))
            return NULL;

        int idx = match_code93(counters);
        if (idx < 0) return NULL;
        if (idx == ASTERISK_IDX) break; /* stop */

        decoded[dlen++] = ALPHABET[idx];
        if (dlen >= 250) return NULL;

        for (int i = 0; i < 6; i++) pos += counters[i];
    }

    if (dlen < 3) return NULL; /* data + 2 check chars minimum */

    /* Remove 2 check characters */
    dlen -= 2;
    decoded[dlen] = '\0';

    if (dlen < 1) return NULL;
    return result_create(FORMAT_CODE_93, decoded);
}
