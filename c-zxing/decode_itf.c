/*
 * Interleaved 2 of 5 (ITF) decoder.
 * Ported from ZXing ITFReader.
 *
 * ITF interleaves two digits: one in bars, one in spaces.
 * Each digit uses 5 bars (or spaces), 2 wide and 3 narrow.
 * Start: narrow-narrow-narrow-narrow (NNNN)
 * Stop: wide-narrow-narrow (WNN) = bars: W, spaces: N, bars: N
 */
#include "zxing.h"

#define MAX_AVG_VARIANCE        0.38f
#define MAX_INDIVIDUAL_VARIANCE 0.7f
#define W 3  /* wide bar ratio */
#define N 1  /* narrow bar ratio */

/* Start pattern: NNNN = 4 narrow elements */
static const int START_PATTERN[] = {N, N, N, N};

/*
 * ITF digit patterns: 5 bars or spaces.
 * 2 of 5 are wide (W=3), rest narrow (N=1).
 */
static const int DIGIT_PATTERNS[10][5] = {
    {N, N, W, W, N}, /* 0 */
    {W, N, N, N, W}, /* 1 */
    {N, W, N, N, W}, /* 2 */
    {W, W, N, N, N}, /* 3 */
    {N, N, W, N, W}, /* 4 */
    {W, N, W, N, N}, /* 5 */
    {N, W, W, N, N}, /* 6 */
    {N, N, N, W, W}, /* 7 */
    {W, N, N, W, N}, /* 8 */
    {N, W, N, W, N}, /* 9 */
};

/* ── Find start pattern ─────────────────────────────────────────── */

static int find_start(const BitArray *row, int *end_pos) {
    int counters[4] = {0};
    int offset = ba_next_set(row, 0);
    int width = row->size;
    int counter_pos = 0;
    int pattern_start = offset;

    for (int i = offset; i < width; i++) {
        if (ba_get(row, i) != (bool)(counter_pos & 1)) {
            counters[counter_pos]++;
        } else {
            if (counter_pos == 3) {
                float v = pattern_match_variance(counters, START_PATTERN, 4,
                                                  MAX_INDIVIDUAL_VARIANCE);
                if (v < MAX_AVG_VARIANCE) {
                    /* ITFReader.validateQuietZone: the start pattern must be
                     * preceded by a quiet zone at least 10x the narrow-line
                     * width (capped at how many pixels are actually available
                     * before the pattern). narrowLineWidth = startWidth / 4. */
                    int narrow = (i - pattern_start) / 4;
                    int quiet_count = narrow * 10;
                    if (quiet_count > pattern_start) quiet_count = pattern_start;
                    int q = pattern_start - 1;
                    while (quiet_count > 0 && q >= 0) {
                        if (ba_get(row, q)) break;
                        quiet_count--;
                        q--;
                    }
                    if (quiet_count == 0) {
                        *end_pos = i;
                        return pattern_start;
                    }
                }
                pattern_start += counters[0] + counters[1];
                counters[0] = counters[2];
                counters[1] = counters[3];
                counters[2] = 0;
                counters[3] = 0;
                counter_pos--;
            } else {
                counter_pos++;
            }
            counters[counter_pos] = 1;
        }
    }
    return -1;
}

/* End patterns (Java ZXing ITFReader):
 * Normal:  N, N, W (narrow bar, narrow space, wide bar)
 * Reversed (for searching from the end): W, N, N */
static const int END_PATTERN_REVERSED[] = {W, N, N};

/* ── Find end pattern ──────────────────────────────────────────── */

static int find_end(const BitArray *row, int *start_pos) {
    /*
     * Java ZXing approach: reverse the row, search for the reversed end pattern
     * from the "beginning" (which is the original end), then convert coordinates.
     */
    int width = row->size;

    /* We need to search from the right side. Instead of modifying the row,
     * scan backward and match the end pattern.
     * Approach: reverse the row temporarily like Java does. */

    /* Create a reversed copy to avoid modifying the shared row */
    BitArray *rev = ba_create(width);
    if (!rev) return -1;
    for (int i = 0; i < width; i++) {
        if (ba_get(row, width - 1 - i))
            ba_set(rev, i);
    }

    /* Skip leading whitespace in reversed row */
    int offset = ba_next_set(rev, 0);

    /* Search for end pattern (reversed) using sliding window */
    int counters[3] = {0};
    int counter_pos = 0;
    int pattern_start = offset;

    for (int i = offset; i < width; i++) {
        if (ba_get(rev, i) != (bool)(counter_pos & 1)) {
            counters[counter_pos]++;
        } else {
            if (counter_pos == 2) {
                float v = pattern_match_variance(counters, END_PATTERN_REVERSED, 3,
                                                  MAX_INDIVIDUAL_VARIANCE);
                if (v < MAX_AVG_VARIANCE) {
                    /* Validate quiet zone (in reversed row, quiet zone is before pattern) */
                    int quiet_len = i - pattern_start;
                    int quiet_start = pattern_start - quiet_len;
                    if (quiet_start >= 0) {
                        bool quiet = true;
                        for (int q = quiet_start; q < pattern_start; q++) {
                            if (ba_get(rev, q)) { quiet = false; break; }
                        }
                        if (quiet) {
                            /* Convert reversed coordinates back to original */
                            int orig_end = width - pattern_start;
                            int orig_start = width - i;
                            ba_free(rev);
                            *start_pos = orig_start;
                            return orig_end;
                        }
                    }
                }
                pattern_start += counters[0] + counters[1];
                counters[0] = counters[2];
                counters[1] = 0;
                counters[2] = 0;
                counter_pos--;
            } else {
                counter_pos++;
            }
            counters[counter_pos] = 1;
        }
    }

    ba_free(rev);
    return -1;
}

/* ── Decode digit pair ──────────────────────────────────────────── */

static bool decode_digit_pair(const int *counters10, int *digit1, int *digit2) {
    /* Separate bars and spaces */
    int bar_counters[5], space_counters[5];
    for (int i = 0; i < 5; i++) {
        bar_counters[i] = counters10[i * 2];
        space_counters[i] = counters10[i * 2 + 1];
    }

    /* Match bar pattern */
    float best_v1 = MAX_AVG_VARIANCE;
    int best1 = -1;
    for (int d = 0; d < 10; d++) {
        float v = pattern_match_variance(bar_counters, DIGIT_PATTERNS[d], 5, MAX_INDIVIDUAL_VARIANCE);
        if (v < best_v1) { best_v1 = v; best1 = d; }
    }

    /* Match space pattern */
    float best_v2 = MAX_AVG_VARIANCE;
    int best2 = -1;
    for (int d = 0; d < 10; d++) {
        float v = pattern_match_variance(space_counters, DIGIT_PATTERNS[d], 5, MAX_INDIVIDUAL_VARIANCE);
        if (v < best_v2) { best_v2 = v; best2 = d; }
    }

    if (best1 < 0 || best2 < 0) return false;
    *digit1 = best1;
    *digit2 = best2;
    return true;
}

/* ── Main decoder ───────────────────────────────────────────────── */

DecodeResult *decode_itf_row(int row_number, const BitArray *row) {
    (void)row_number;

    int start_end;
    int start = find_start(row, &start_end);
    if (start < 0) return NULL;

    /* Find end pattern to bound the data region */
    int end_start;
    int end_end = find_end(row, &end_start);

    /* Decode digit pairs between start and end */
    char result[256];
    int rlen = 0;
    int pos = start_end;
    int counters[10];

    /* Data region ends at end_start (beginning of end pattern), or row end if not found */
    int data_end = (end_end >= 0) ? end_start : row->size;

    while (pos < data_end) {
        /* Try to read 10 bars/spaces (one digit pair) */
        if (!record_pattern(row, pos, counters, 10))
            break;

        int d1, d2;
        if (!decode_digit_pair(counters, &d1, &d2))
            break;

        result[rlen++] = '0' + d1;
        result[rlen++] = '0' + d2;
        if (rlen >= 250) return NULL;

        for (int i = 0; i < 10; i++) pos += counters[i];
    }

    if (rlen < 6) return NULL; /* Java ZXing: minimum ITF length is 6 digits */

    /* Validate length matches standard ITF lengths */
    if (rlen != 6 && rlen != 8 && rlen != 10 && rlen != 12 && rlen != 14)
        return NULL;

    /* Validate quiet zone after end pattern (like Java ZXing) */
    if (end_end >= 0) {
        int end_pattern_width = end_end - end_start;
        int quiet_start = end_end;
        int quiet_end = quiet_start + end_pattern_width;
        if (quiet_end <= row->size) {
            bool quiet = true;
            for (int q = quiet_start; q < quiet_end; q++) {
                if (ba_get(row, q)) { quiet = false; break; }
            }
            if (!quiet) return NULL;
        }
    }

    result[rlen] = '\0';

    /* Optional: verify check digit for ITF-14 (Mod 10) */
    if (rlen == 14) {
        int sum = 0;
        for (int i = 0; i < 13; i++) {
            int d = result[i] - '0';
            sum += (i & 1) ? d : d * 3;
        }
        int check = (10 - (sum % 10)) % 10;
        if (check != result[13] - '0')
            return NULL;
    }

    return result_create(FORMAT_ITF, result);
}
