/*
 * Codabar decoder.
 * Ported from ZXing CodaBarReader.
 *
 * Codabar uses 7 bars/spaces per character (4 bars, 3 spaces).
 * Start/stop characters are A, B, C, D.
 */
#include "zxing.h"

#define MAX_AVG_VARIANCE        0.38f
#define MAX_INDIVIDUAL_VARIANCE 0.78f
#define MIN_CHARS_INSIDE        2
#define MAX_ACCEPTABLE_THRESH   2.0f

static const char ALPHABET[] = "0123456789-$:/.+ABCD";
#define NUM_CHARS 20
#define START_END_MIN 16 /* index of 'A' */

/*
 * Character patterns: 7 bars/spaces each.
 */
static const int CHARACTER_ENCODINGS[20][7] = {
    {1,1,1,1,1,2,2}, /* 0 */
    {1,1,1,1,2,2,1}, /* 1 */
    {1,1,1,2,1,1,2}, /* 2 */
    {2,2,1,1,1,1,1}, /* 3 */
    {1,1,2,1,1,2,1}, /* 4 */
    {2,1,1,1,1,2,1}, /* 5 */
    {1,2,1,1,1,1,2}, /* 6 */
    {1,2,1,1,2,1,1}, /* 7 */
    {1,2,2,1,1,1,1}, /* 8 */
    {2,1,1,2,1,1,1}, /* 9 */
    {1,1,1,2,2,1,1}, /* - */
    {1,1,2,2,1,1,1}, /* $ */
    {2,1,1,1,2,1,2}, /* : */
    {2,1,2,1,1,1,2}, /* / */
    {2,1,2,1,2,1,1}, /* . */
    {1,1,2,1,2,1,2}, /* + */
    {1,1,2,2,1,2,1}, /* A */
    {1,2,1,2,1,1,2}, /* B (also called T) */
    {1,1,1,2,1,2,2}, /* C (also called N) */
    {1,1,1,2,2,2,1}, /* D (also called E) */
};

/* ── Find start/end patterns ────────────────────────────────────── */

static int match_char(const int *counters) {
    float best = MAX_AVG_VARIANCE;
    int best_idx = -1;
    for (int i = 0; i < NUM_CHARS; i++) {
        float v = pattern_match_variance(counters, CHARACTER_ENCODINGS[i], 7,
                                          MAX_INDIVIDUAL_VARIANCE);
        if (v < best) { best = v; best_idx = i; }
    }
    return best_idx;
}

static bool is_start_end(int idx) {
    return idx >= START_END_MIN && idx < NUM_CHARS;
}

/* ── Main decoder ───────────────────────────────────────────────── */

DecodeResult *decode_codabar_row(int row_number, const BitArray *row) {
    (void)row_number;

    /* Build an array of all bar/space widths */
    int width = row->size;
    int offset = ba_next_set(row, 0);

    /* Count transitions to size the counters array */
    int transitions = 0;
    bool prev_bit = true; /* start is a bar */
    for (int i = offset + 1; i < width; i++) {
        bool cur = ba_get(row, i);
        if (cur != prev_bit) { transitions++; prev_bit = cur; }
    }
    transitions++; /* last run */

    if (transitions < 15) return NULL; /* need at least 2 chars + start/stop */

    int *widths = (int *)TRACKED_CALLOC(transitions, sizeof(int));
    if (!widths) return NULL;

    int w_count = 0;
    prev_bit = ba_get(row, offset);
    widths[0] = 1;
    for (int i = offset + 1; i < width; i++) {
        bool cur = ba_get(row, i);
        if (cur == prev_bit) {
            widths[w_count]++;
        } else {
            w_count++;
            if (w_count >= transitions) break;
            widths[w_count] = 1;
            prev_bit = cur;
        }
    }
    w_count++;

    /* Try to decode characters from the widths */
    char result[256];
    int rlen = 0;
    int char_offset = 0;

    while (char_offset + 6 < w_count) {
        int ch = match_char(widths + char_offset);
        if (ch < 0) {
            TRACKED_FREE(widths);
            return NULL;
        }
        result[rlen++] = ALPHABET[ch];
        if (rlen >= 250) { TRACKED_FREE(widths); return NULL; }

        char_offset += 8; /* 7 bars/spaces + 1 inter-char gap */
    }

    /* Also try last character without gap */
    if (char_offset + 7 <= w_count) {
        int ch = match_char(widths + char_offset);
        if (ch >= 0) {
            result[rlen++] = ALPHABET[ch];
        }
    }

    TRACKED_FREE(widths);

    if (rlen < 3) return NULL; /* start + data + stop minimum */

    /* Verify start and stop characters */
    int start_idx = -1, stop_idx = -1;
    for (int i = 0; i < NUM_CHARS; i++) {
        if (ALPHABET[i] == result[0]) start_idx = i;
        if (ALPHABET[i] == result[rlen-1]) stop_idx = i;
    }
    if (!is_start_end(start_idx) || !is_start_end(stop_idx))
        return NULL;

    /* Remove start/stop characters */
    char final_result[256];
    int flen = 0;
    for (int i = 1; i < rlen - 1; i++)
        final_result[flen++] = result[i];
    final_result[flen] = '\0';

    if (flen < 1) return NULL;

    return result_create(FORMAT_CODABAR, final_result);
}
