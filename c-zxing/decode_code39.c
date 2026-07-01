/*
 * Code 39 decoder.
 * Ported from ZXing Code39Reader.
 */
#include "zxing.h"
#include <limits.h>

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

/* Faithful port of ZXing Code39Reader.toNarrowWidePattern. Iteratively raises
 * the narrow/wide threshold to the next-smallest counter until exactly three
 * counters are "wide", then does the conservative adjacent-width check. The
 * previous (min+max)/2 averaging heuristic mis-classified counters on many real
 * scans, so plain Code39 barcodes decoded to nothing. */
static int to_narrow_wide_pattern(const int *counters) {
    const int num_counters = 9;
    int max_narrow_counter = 0;
    int wide_counters;
    do {
        int min_counter = INT_MAX;
        for (int i = 0; i < num_counters; i++) {
            int counter = counters[i];
            if (counter < min_counter && counter > max_narrow_counter)
                min_counter = counter;
        }
        max_narrow_counter = min_counter;
        wide_counters = 0;
        int total_wide_width = 0;
        int pattern = 0;
        for (int i = 0; i < num_counters; i++) {
            int counter = counters[i];
            if (counter > max_narrow_counter) {
                pattern |= 1 << (num_counters - 1 - i);
                wide_counters++;
                total_wide_width += counter;
            }
        }
        if (wide_counters == 3) {
            /* Are the three wide counters close enough in width? */
            for (int i = 0; i < num_counters && wide_counters > 0; i++) {
                int counter = counters[i];
                if (counter > max_narrow_counter) {
                    wide_counters--;
                    if ((counter * 2) >= total_wide_width)
                        return -1;
                }
            }
            return pattern;
        }
    } while (wide_counters > 3);
    return -1;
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
                    /* Java: row.isRange(Math.max(0, patternStart - (i-patternStart)/2),
                     * patternStart, false). The quiet-zone start is CLAMPED to 0,
                     * not rejected when negative — otherwise a Code39 barcode that
                     * begins near the left edge (small patternStart) is dropped. */
                    int sz = i - pattern_start;
                    int quiet_start = pattern_start - sz / 2;
                    if (quiet_start < 0) quiet_start = 0;
                    bool quiet = true;
                    for (int q = quiet_start; q < pattern_start; q++)
                        if (ba_get(row, q)) { quiet = false; break; }
                    if (quiet) {
                        *end_pos = i;
                        return pattern_start;
                    }
                }
                pattern_start += counters[0] + counters[1];
                for (int j = 2; j < 9; j++) counters[j - 2] = counters[j];
                counters[7] = 0;
                counters[8] = 0;
                /* Java Code39Reader.findAsteriskPattern slides by one counter
                 * position (counterPosition--), not two — the arraycopy above
                 * already dropped the first bar/space pair. Using -=2 left the
                 * window one counter short and mis-aligned every subsequent
                 * candidate, so the '*' start guard was never matched. */
                counter_pos--;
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
