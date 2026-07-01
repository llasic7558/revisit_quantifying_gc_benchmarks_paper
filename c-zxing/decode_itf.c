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
#define MAX_INDIVIDUAL_VARIANCE 0.78f  /* ITFReader.MAX_INDIVIDUAL_VARIANCE */
#define W 3  /* wide bar ratio (3x) */
#define w 2  /* wide bar ratio (2x) */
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

/* Java ITFReader.END_PATTERN_REVERSED is a 2D array tried in order:
 *   {N, N, w}  (2x wide stop bar)  then  {N, N, W}  (3x wide stop bar)
 * matched against the REVERSED row. The prior single {W,N,N} was the pattern
 * reversed, so it never matched and find_end always failed — which made the
 * decoder fall back to greedily reading pairs to the row end and return a
 * partial (e.g. 6-digit) result Java would have rejected. */
static const int END_PATTERN_REVERSED_2X[] = {N, N, w};
static const int END_PATTERN_REVERSED_3X[] = {N, N, W};

/* Ports ITFReader.findGuardPattern (private): a sliding-window scan on the
 * reversed row starting at row_offset. Returns the guard end (exclusive) and
 * writes its start to *out_start, or -1 if no match. */
static int itf_find_guard(const BitArray *rev, int row_offset, const int *pattern,
                          int pattern_len, int *out_start) {
    int counters[4] = {0};
    int width = rev->size;
    bool is_white = false;
    int counter_pos = 0;
    int pattern_start = row_offset;

    for (int x = row_offset; x < width; x++) {
        if (ba_get(rev, x) != is_white) {
            counters[counter_pos]++;
        } else {
            if (counter_pos == pattern_len - 1) {
                if (pattern_match_variance(counters, pattern, pattern_len,
                                           MAX_INDIVIDUAL_VARIANCE) < MAX_AVG_VARIANCE) {
                    *out_start = pattern_start;
                    return x;
                }
                pattern_start += counters[0] + counters[1];
                for (int j = 2; j < pattern_len; j++) counters[j - 2] = counters[j];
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

/* ── Find end pattern ──────────────────────────────────────────── */

/* Ports ITFReader.decodeEnd: reverse the row, try END_PATTERN_REVERSED[0] then
 * [1], validate the quiet zone (>= narrow_line_width*10 white pixels before the
 * pattern), and convert coordinates back to the original row. Returns the end
 * pattern's end position in original coordinates (Java endPattern[1]) and writes
 * its start to *start_pos (Java endPattern[0]); -1 if not found. */
static int find_end(const BitArray *row, int *start_pos, int narrow_line_width) {
    int width = row->size;
    BitArray *rev = ba_create(width);
    if (!rev) return -1;
    for (int i = 0; i < width; i++)
        if (ba_get(row, width - 1 - i)) ba_set(rev, i);

    int offset = ba_next_set(rev, 0); /* skipWhiteSpace */

    int p_start = 0;
    int p_end = itf_find_guard(rev, offset, END_PATTERN_REVERSED_2X, 3, &p_start);
    if (p_end < 0)
        p_end = itf_find_guard(rev, offset, END_PATTERN_REVERSED_3X, 3, &p_start);
    if (p_end < 0) { ba_free(rev); return -1; }

    /* validateQuietZone(rev, p_start) */
    int quiet_count = narrow_line_width * 10;
    if (quiet_count > p_start) quiet_count = p_start;
    for (int q = p_start - 1; quiet_count > 0 && q >= 0; q--) {
        if (ba_get(rev, q)) break;
        quiet_count--;
    }
    if (quiet_count != 0) { ba_free(rev); return -1; }

    int orig_end = width - p_start;
    int orig_start = width - p_end;
    ba_free(rev);
    *start_pos = orig_start;
    return orig_end;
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

    /* narrowLineWidth = (startPattern[1] - startPattern[0]) / 4 (4 narrow lines
     * in the NNNN start pattern), used to size the end quiet zone. */
    int narrow_line_width = (start_end - start) / 4;

    /* Java ITFReader.decodeEnd throws if the end pattern (or its quiet zone) is
     * not found, so a row without a clean stop pattern is not decodable — never
     * a partial. */
    int end_start;
    int end_end = find_end(row, &end_start, narrow_line_width);
    if (end_end < 0) return NULL;

    /* decodeMiddle: read digit pairs from start_end until end_start. Any pair
     * that fails to match is a hard failure (Java's decodeDigit throws), not a
     * reason to return the digits read so far. */
    char result[256];
    int rlen = 0;
    int pos = start_end;
    int counters[10];

    while (pos < end_start) {
        if (!record_pattern(row, pos, counters, 10))
            return NULL;
        int d1, d2;
        if (!decode_digit_pair(counters, &d1, &d2))
            return NULL;
        if (rlen >= 250) return NULL;
        result[rlen++] = '0' + d1;
        result[rlen++] = '0' + d2;
        for (int i = 0; i < 10; i++) pos += counters[i];
    }

    /* Validate length against the default allowed ITF lengths {6,8,10,12,14}. */
    if (rlen != 6 && rlen != 8 && rlen != 10 && rlen != 12 && rlen != 14)
        return NULL;

    result[rlen] = '\0';
    return result_create(FORMAT_ITF, result);
}
