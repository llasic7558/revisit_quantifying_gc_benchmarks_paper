/*
 * 1D barcode detection framework.
 * Ported from ZXing OneDReader.doDecode().
 */
#include "zxing.h"

/* ── record_pattern ─────────────────────────────────────────────── */

bool record_pattern(const BitArray *row, int start, int *counters, int len) {
    memset(counters, 0, len * sizeof(int));
    int end = row->size;
    if (start >= end) return false;

    bool is_white = !ba_get(row, start);
    int counter_pos = 0;

    for (int i = start; i < end; i++) {
        if (ba_get(row, i) != is_white) {
            counters[counter_pos]++;
        } else {
            counter_pos++;
            if (counter_pos == len)
                return true;
            counters[counter_pos] = 1;
            is_white = !is_white;
        }
    }
    /* If we've filled the last counter, it's a valid pattern */
    if (counter_pos == len - 1)
        return true;
    return false;
}

void record_pattern_reverse(const BitArray *row, int start, int *counters, int len) {
    /* Count patterns going left from start */
    memset(counters, 0, len * sizeof(int));
    int counter_pos = 0;
    if (start < 0 || start >= row->size) return;

    bool is_white = !ba_get(row, start);

    for (int i = start; i >= 0; i--) {
        if (ba_get(row, i) != is_white) {
            counters[counter_pos]++;
        } else {
            counter_pos++;
            if (counter_pos == len) break;
            counters[counter_pos] = 1;
            is_white = !is_white;
        }
    }
    /* Reverse the counters so they read left-to-right */
    for (int i = 0; i < len / 2; i++) {
        int tmp = counters[i];
        counters[i] = counters[len - 1 - i];
        counters[len - 1 - i] = tmp;
    }
}

/* ── pattern_match_variance ─────────────────────────────────────── */

float pattern_match_variance(const int *counters, const int *pattern, int len, float max_individual) {
    int total = 0, pattern_length = 0;
    for (int i = 0; i < len; i++) {
        total += counters[i];
        pattern_length += pattern[i];
    }
    if (total < pattern_length) return 1e30f;
    if (total == 0 || pattern_length == 0) return 1e30f;

    float unit_bar_width = (float)total / (float)pattern_length;
    float max_ind = max_individual * unit_bar_width;
    float total_variance = 0.0f;

    for (int i = 0; i < len; i++) {
        float scaled = pattern[i] * unit_bar_width;
        float variance = (float)counters[i] - scaled;
        if (variance < 0.0f) variance = -variance;
        if (variance > max_ind)
            return 1e30f;
        total_variance += variance;
    }
    return total_variance / (float)total;
}

/* ── detect_1d (OneDReader.doDecode) ────────────────────────────── */

/* Typedef for row decoder function pointer */
typedef DecodeResult *(*row_decoder_t)(int row_number, const BitArray *row);

DecodeResult *detect_1d(const BitMatrix *matrix, const DecodeHints *hints) {
    int height = matrix->height;
    int width = matrix->width;
    bool try_harder = hints && hints->try_harder;
    /* Match Java ZXing row stepping: tryHarder uses height >> 8, else height >> 5 */
    int row_step = height >> (try_harder ? 8 : 5);
    if (row_step < 1) row_step = 1;
    int max_lines = try_harder ? height : 25;

    /* List of decoders to try */
    row_decoder_t decoders[11];
    int num_decoders = 0;

    bool try_all = true;
    if (hints) {
        /* Check if any format is specifically requested */
        for (int i = 0; i < FORMAT_UNKNOWN; i++) {
            if (hints->formats[i]) { try_all = false; break; }
        }
    }

    if (try_all || (hints && hints->formats[FORMAT_EAN_13]))
        decoders[num_decoders++] = decode_ean13_row;
    if (try_all || (hints && hints->formats[FORMAT_EAN_8]))
        decoders[num_decoders++] = decode_ean8_row;
    if (try_all || (hints && hints->formats[FORMAT_UPC_A]))
        decoders[num_decoders++] = decode_upca_row;
    if (try_all || (hints && hints->formats[FORMAT_UPC_E]))
        decoders[num_decoders++] = decode_upce_row;
    if (try_all || (hints && hints->formats[FORMAT_CODE_128]))
        decoders[num_decoders++] = decode_code128_row;
    if (try_all || (hints && hints->formats[FORMAT_CODE_39]))
        decoders[num_decoders++] = decode_code39_row;
    if (try_all || (hints && hints->formats[FORMAT_CODE_93]))
        decoders[num_decoders++] = decode_code93_row;
    if (try_all || (hints && hints->formats[FORMAT_CODABAR]))
        decoders[num_decoders++] = decode_codabar_row;
    if (try_all || (hints && hints->formats[FORMAT_ITF]))
        decoders[num_decoders++] = decode_itf_row;
    /* RSS-14 / RSS Expanded are intentionally NOT run here. Java reads 1D
     * barcodes only via getBlackRow (GlobalHistogramBinarizer) — see
     * detect_1d_global_histogram. RSSExpandedReader's stacked accumulator must
     * see exactly the rows Java's OneDReader.doDecode sees; feeding it the
     * hybrid-matrix / rotated / inverted rows scanned here would let it stitch
     * spurious stacked sequences Java never encounters (corpus false positives
     * on falsepositives/, partial/, rss14-2/). */

    BitArray *row = ba_create(width);
    if (!row) return NULL;

    int middle = height / 2;
    DecodeResult *best = NULL;

    for (int x = 0; x < max_lines; x++) {
        /* Alternate above and below middle: 0, -1, 1, -2, 2, ... */
        int row_steps_above_or_below = (x + 1) / 2;
        bool is_above = (x & 1) == 0;
        int row_number = middle + row_step * (is_above ? row_steps_above_or_below : -row_steps_above_or_below);
        if (row_number < 0 || row_number >= height)
            break;

        bm_get_row(matrix, row_number, row);

        /* Try normal and reversed orientations */
        for (int pass = 0; pass < 2; pass++) {
            if (pass == 1) ba_reverse(row);

            for (int d = 0; d < num_decoders; d++) {
                DecodeResult *result = decoders[d](row_number, row);
                if (result) {
                    /* Reject very short results from non-EAN formats (likely false positives) */
                    int tlen = (int)strlen(result->text);
                    bool too_short = false;
                    switch (result->format) {
                        case FORMAT_CODE_39:
                        case FORMAT_CODE_93:
                        case FORMAT_CODE_128:
                        case FORMAT_CODABAR:
                        case FORMAT_ITF:
                            /* Non-UPC/EAN 1D formats need at least 4 chars to
                             * avoid false positives on noisy images */
                            if (tlen < 4) too_short = true;
                            break;
                        default:
                            break;
                    }
                    /* Also reject results where all chars are the same (false positive) */
                    if (!too_short && tlen > 1) {
                        bool all_same = true;
                        for (int ci = 1; ci < tlen; ci++) {
                            if (result->text[ci] != result->text[0]) {
                                all_same = false;
                                break;
                            }
                        }
                        if (all_same) too_short = true;
                    }
                    if (too_short) {
                        result_free(result);
                        continue;
                    }
                    /* EAN-13 starting with '0' is UPC-A: convert format and strip leading 0 */
                    if (result->format == FORMAT_EAN_13 && result->text[0] == '0') {
                        DecodeResult *upca = result_create(FORMAT_UPC_A, result->text + 1);
                        if (upca && result->result_points_count > 0)
                            result_set_points(upca, result->result_points,
                                              result->result_points_count);
                        result_free(result);
                        result = upca;
                    }

                    /* Prefer longer barcodes: if we have EAN-8, keep scanning
                     * for EAN-13/UPC-A which might be the complete barcode */
                    if (!best) {
                        best = result;
                    } else if (strlen(result->text) > strlen(best->text)) {
                        result_free(best);
                        best = result;
                    } else {
                        result_free(result);
                    }

                    /* If we have a non-EAN-8 result, return immediately */
                    if (best->format != FORMAT_EAN_8) {
                        ba_free(row);
                        return best;
                    }
                    /* For EAN-8, continue scanning a few more rows */
                    goto next_row;
                }
            }
        }
        next_row:;
    }

    ba_free(row);
    return best;
}

/* ── detect_1d with per-row GlobalHistogramBinarizer ───────────── */

DecodeResult *detect_1d_global_histogram(const LuminanceSource *src,
                                          const DecodeHints *hints) {
    int height = src->height;
    int width = src->width;
    /* Match Java ZXing OneDReader.doDecode() row stepping */
    bool try_harder = hints && hints->try_harder;
    int row_step = height >> (try_harder ? 8 : 5);
    if (row_step < 1) row_step = 1;
    int max_lines = try_harder ? height : 15;

    row_decoder_t decoders[11];
    int num_decoders = 0;

    bool try_all = true;
    if (hints) {
        for (int i = 0; i < FORMAT_UNKNOWN; i++) {
            if (hints->formats[i]) { try_all = false; break; }
        }
    }

    if (try_all || (hints && hints->formats[FORMAT_EAN_13]))
        decoders[num_decoders++] = decode_ean13_row;
    if (try_all || (hints && hints->formats[FORMAT_EAN_8]))
        decoders[num_decoders++] = decode_ean8_row;
    if (try_all || (hints && hints->formats[FORMAT_UPC_A]))
        decoders[num_decoders++] = decode_upca_row;
    if (try_all || (hints && hints->formats[FORMAT_UPC_E]))
        decoders[num_decoders++] = decode_upce_row;
    if (try_all || (hints && hints->formats[FORMAT_CODE_128]))
        decoders[num_decoders++] = decode_code128_row;
    if (try_all || (hints && hints->formats[FORMAT_CODE_39]))
        decoders[num_decoders++] = decode_code39_row;
    if (try_all || (hints && hints->formats[FORMAT_CODE_93]))
        decoders[num_decoders++] = decode_code93_row;
    if (try_all || (hints && hints->formats[FORMAT_CODABAR]))
        decoders[num_decoders++] = decode_codabar_row;
    if (try_all || (hints && hints->formats[FORMAT_ITF]))
        decoders[num_decoders++] = decode_itf_row;
    if (try_all || (hints && hints->formats[FORMAT_RSS_14]))
        decoders[num_decoders++] = decode_rss14_row;
    if (try_all || (hints && hints->formats[FORMAT_RSS_EXPANDED]))
        decoders[num_decoders++] = decode_rss_expanded_row;

    BitArray *row = ba_create(width);
    if (!row) return NULL;

    int middle = height / 2;
    DecodeResult *best = NULL;

    for (int x = 0; x < max_lines; x++) {
        int row_steps_above_or_below = (x + 1) / 2;
        bool is_above = (x & 1) == 0;
        int row_number = middle + row_step * (is_above ? row_steps_above_or_below : -row_steps_above_or_below);
        if (row_number < 0 || row_number >= height) break;

        /* Binarize this row using per-row global histogram */
        if (!global_histogram_row(src, row_number, row))
            continue;

        for (int pass = 0; pass < 2; pass++) {
            if (pass == 1) ba_reverse(row);

            for (int d = 0; d < num_decoders; d++) {
                DecodeResult *result = decoders[d](row_number, row);
                if (result) {
                    int tlen = (int)strlen(result->text);
                    /* Reject short non-UPC/EAN results */
                    bool reject = false;
                    if ((result->format == FORMAT_CODE_39 ||
                         result->format == FORMAT_CODE_93 ||
                         result->format == FORMAT_CODE_128 ||
                         result->format == FORMAT_CODABAR ||
                         result->format == FORMAT_ITF) && tlen < 4)
                        reject = true;
                    /* Reject all-same-char results (false positives) */
                    if (!reject && tlen > 1) {
                        bool all_same = true;
                        for (int ci = 1; ci < tlen; ci++)
                            if (result->text[ci] != result->text[0]) { all_same = false; break; }
                        if (all_same) reject = true;
                    }
                    if (reject) {
                        result_free(result);
                        continue;
                    }
                    if (result->format == FORMAT_EAN_13 && result->text[0] == '0') {
                        DecodeResult *upca = result_create(FORMAT_UPC_A, result->text + 1);
                        if (upca && result->result_points_count > 0)
                            result_set_points(upca, result->result_points,
                                              result->result_points_count);
                        result_free(result);
                        result = upca;
                    }

                    if (!best) {
                        best = result;
                    } else if (strlen(result->text) > strlen(best->text)) {
                        result_free(best);
                        best = result;
                    } else {
                        result_free(result);
                    }

                    if (best->format != FORMAT_EAN_8) {
                        ba_free(row);
                        return best;
                    }
                    goto next_gh_row;
                }
            }
        }
        next_gh_row:;
    }

    ba_free(row);
    return best;
}
