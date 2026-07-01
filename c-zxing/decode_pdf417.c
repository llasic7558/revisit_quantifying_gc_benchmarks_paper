/*
 * PDF417 decoder.
 * Ported from ZXing 3.5.2 Java source:
 *   - PDF417Reader, Detector, PDF417ScanningDecoder
 *   - DecodedBitStreamParser, ErrorCorrection
 *
 * PDF417 is a stacked linear barcode format.
 * Each row has a start pattern, left indicator, data codewords, right indicator, stop pattern.
 * Codewords are 17 modules wide, encoding values 0-928.
 */
#include "zxing.h"
#include "pdf417_tables.h"

/* ================================================================== */
/*  PDF417 Constants                                                   */
/* ================================================================== */

#define PDF_MODULE_WIDTH       17
#define PDF_CODEWORD_COUNT    929
#define PDF_MAX_CODEWORDS     928  /* max data + EC codewords */
#define PDF_START_PATTERN_LEN  8
#define PDF_STOP_PATTERN_LEN   9
#define PDF_MIN_ROWS            3
#define PDF_MAX_ROWS           90
#define PDF_MIN_COLS            1
#define PDF_MAX_COLS           30

/* Start and stop patterns */
static const int PDF_START_PATTERN[PDF_START_PATTERN_LEN] = {8, 1, 1, 1, 1, 1, 1, 3};
static const int PDF_STOP_PATTERN[PDF_STOP_PATTERN_LEN] __attribute__((unused)) = {7, 1, 1, 3, 1, 1, 1, 2, 1};

/* ================================================================== */
/*  Codeword table (symbol character values for each cluster)          */
/*  There are 3 clusters (0, 3, 6) that alternate row by row.          */
/*  Each cluster has 929 codeword bit patterns.                        */
/*  For brevity, we use the decoding approach based on bar/space widths */
/* ================================================================== */

/*
 * PDF417 uses bar/space patterns of 17 modules encoding values 0-928.
 * The patterns are in 3 clusters (tables). Each row uses one cluster:
 *   row % 3 == 0: cluster 0
 *   row % 3 == 1: cluster 3
 *   row % 3 == 2: cluster 6
 *
 * Rather than storing all 929*3 patterns, we compute the codeword value
 * from the bar/space widths using the PDF417 decoding algorithm.
 */

/* PDF417 codeword pattern tables — partial, for bar-width ratios.
 * The full 929-entry tables for each of 3 clusters are large.
 * We use a compact ratio-based decoder instead. */

/* Convert 8 bar/space widths to a 17-bit pattern (ZXing getBitValue) */
static int pdf417_get_bit_value(const int *modules) {
    int result = 0;
    for (int i = 0; i < 8; i++) {
        for (int bit = 0; bit < modules[i]; bit++) {
            result = (result << 1) | ((i % 2 == 0) ? 1 : 0);
        }
    }
    return result;
}

/* Binary search SYMBOL_TABLE for a 17-bit pattern, return codeword value */
static int pdf417_get_codeword(int symbol) {
    int lo = 0, hi = PDF417_SYMBOL_TABLE_LEN - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (PDF417_SYMBOL_TABLE[mid] == symbol)
            return (PDF417_CODEWORD_TABLE[mid] - 1) % PDF417_NUMBER_OF_CODEWORDS;
        else if (PDF417_SYMBOL_TABLE[mid] < symbol)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
}

/* Resample widths to module counts summing to 17 (ZXing sampleBitCounts) */
static void pdf417_sample_bit_counts(const int *widths, int *modules) {
    float total = 0;
    for (int i = 0; i < 8; i++) total += widths[i];
    if (total == 0) { for (int i = 0; i < 8; i++) modules[i] = 1; return; }

    int module_total = 0;
    for (int i = 0; i < 8; i++) {
        modules[i] = (int)((float)widths[i] * 17.0f / total + 0.5f);
        if (modules[i] < 1) modules[i] = 1;
        module_total += modules[i];
    }
    /* Adjust to exactly 17 */
    while (module_total > 17) {
        /* Reduce the element with largest error (most over-counted) */
        float best_err = -1;
        int best_idx = 0;
        for (int i = 0; i < 8; i++) {
            if (modules[i] > 1) {
                float expected = (float)widths[i] * 17.0f / total;
                float err = (float)modules[i] - expected;
                if (err > best_err) { best_err = err; best_idx = i; }
            }
        }
        modules[best_idx]--;
        module_total--;
    }
    while (module_total < 17) {
        float best_err = 1e9f;
        int best_idx = 0;
        for (int i = 0; i < 8; i++) {
            float expected = (float)widths[i] * 17.0f / total;
            float err = expected - (float)modules[i];
            if (err > best_err || (err == best_err && modules[i] < modules[best_idx])) {
                best_err = err;
                best_idx = i;
            }
        }
        modules[best_idx]++;
        module_total++;
    }
}

/* Decode a 17-bit symbol value into 8 run-length modules */
static void pdf417_symbol_to_modules(int symbol, int *modules) {
    /* Walk the 17 bits from MSB to LSB, counting runs of same value */
    memset(modules, 0, 8 * sizeof(int));
    int idx = 0;
    int prev = -1;
    for (int bit = 16; bit >= 0 && idx < 8; bit--) {
        int val = (symbol >> bit) & 1;
        if (val == prev) {
            modules[idx]++;
        } else {
            if (prev >= 0) idx++;
            if (idx < 8) modules[idx] = 1;
            prev = val;
        }
    }
}

/* Precomputed ratios table — built once on first call */
static float pdf417_ratios[PDF417_SYMBOL_TABLE_LEN][8];
static bool pdf417_ratios_init = false;

static void pdf417_init_ratios(void) {
    if (pdf417_ratios_init) return;
    for (int s = 0; s < PDF417_SYMBOL_TABLE_LEN; s++) {
        int modules[8];
        pdf417_symbol_to_modules(PDF417_SYMBOL_TABLE[s], modules);
        for (int i = 0; i < 8; i++)
            pdf417_ratios[s][i] = (float)modules[i] / 17.0f;
    }
    pdf417_ratios_init = true;
}

/* Closest-match fallback: find SYMBOL_TABLE entry with minimum ratio distance */
static int pdf417_get_closest_codeword(const int *widths) {
    float total = 0;
    for (int i = 0; i < 8; i++) total += widths[i];
    if (total == 0) return -1;

    pdf417_init_ratios();

    float ratios[8];
    for (int i = 0; i < 8; i++) ratios[i] = (float)widths[i] / total;

    float best_dist = 1e9f;
    int best_idx = -1;

    for (int s = 0; s < PDF417_SYMBOL_TABLE_LEN; s++) {
        float dist = 0;
        for (int i = 0; i < 8; i++) {
            float d = ratios[i] - pdf417_ratios[s][i];
            dist += d * d;
        }
        if (dist < best_dist) {
            best_dist = dist;
            best_idx = s;
        }
    }

    if (best_idx >= 0)
        return (PDF417_CODEWORD_TABLE[best_idx] - 1) % PDF417_NUMBER_OF_CODEWORDS;
    return -1;
}

/* Decode a codeword from 8 bar/space widths */
static int __attribute__((unused)) pdf417_decode_codeword(const int *widths) {
    int modules[8];
    pdf417_sample_bit_counts(widths, modules);
    int bit_value = pdf417_get_bit_value(modules);
    int cw = pdf417_get_codeword(bit_value);
    if (cw >= 0) return cw;
    return pdf417_get_closest_codeword(widths);
}

/* ================================================================== */
/*  PDF417 Detector                                                    */
/*  Find start/stop patterns to identify PDF417 boundaries.            */
/* ================================================================== */

typedef struct {
    int start_col;
    int end_col;
    int *codewords;   /* codeword values for this row */
    int num_codewords;
} PDF417Row;

static bool pdf417_find_start(const BitArray *row, int *start, int *end) {
    int w = row->size;
    int counters[8] = {0};

    for (int col = 0; col < w; col++) {
        if (ba_get(row, col)) {
            /* Found first black pixel, try to match start pattern */
            int pos = col;
            memset(counters, 0, sizeof(counters));
            int counter_idx = 0;

            while (pos < w && counter_idx < 8) {
                bool current_black = (counter_idx & 1) == 0;
                if (ba_get(row, pos) == current_black) {
                    counters[counter_idx]++;
                    pos++;
                } else {
                    counter_idx++;
                    if (counter_idx < 8)
                        counters[counter_idx] = 1;
                    pos++;
                }
            }

            if (counter_idx >= 7) {
                float variance = pattern_match_variance(counters, PDF_START_PATTERN, 8, 0.8f);
                if (variance < 0.25f) {
                    *start = col;
                    *end = pos;
                    return true;
                }
            }
            col = pos - 1;  /* skip ahead */
        }
    }
    return false;
}

/* ================================================================== */
/*  PDF417 Data Decoding                                               */
/*  Modes: Text Compaction, Byte Compaction, Numeric Compaction        */
/* ================================================================== */

#define PDF_TEXT_MODE      0
#define PDF_BYTE_MODE      1
#define PDF_NUMERIC_MODE   2

/* Text compaction sub-modes */
#define TC_ALPHA 0
#define TC_LOWER 1
#define TC_MIXED 2
#define TC_PUNCT 3

static const char TC_MIXED_TABLE[] =
    "0123456789&\r\t,:#-.$/+%*=^ ";
static const char TC_PUNCT_TABLE[] =
    ";<>@[\\]_`~!\r\t,:\n-.$/\"|*()?{}'";

typedef struct {
    char *data;
    int len, cap;
} PDF417Buf;

static void pb_init(PDF417Buf *b) {
    b->cap = 512;
    b->data = (char *)TRACKED_MALLOC(b->cap);
    b->len = 0;
    if (b->data) b->data[0] = '\0';
}

static void pb_append(PDF417Buf *b, char c) {
    if (b->len + 1 >= b->cap) {
        b->cap *= 2;
        b->data = (char *)TRACKED_REALLOC(b->data, b->cap);
    }
    if (b->data) {
        b->data[b->len++] = c;
        b->data[b->len] = '\0';
    }
}

/* Ports PDF417 DecodedBitStreamParser.decodeBase900toBase10.
 * A numeric group is up to 15 base-900 codewords (big-endian) encoding a decimal
 * number whose leading digit is a '1' sentinel that is stripped. Uses a decimal
 * big-integer (LSD-first byte array) since a 15-codeword group can reach ~44
 * digits — well beyond 64 bits. */
static void pdf417_decode_base900(const int *cw, int count, PDF417Buf *out) {
    if (count <= 0) return;
    unsigned char dec[64];
    int dlen = 1;
    dec[0] = 0;
    for (int i = 0; i < count; i++) {
        long carry = cw[i];
        for (int d = 0; d < dlen; d++) {
            long v = (long)dec[d] * 900 + carry;
            dec[d] = (unsigned char)(v % 10);
            carry = v / 10;
        }
        while (carry > 0 && dlen < (int)sizeof(dec)) {
            dec[dlen++] = (unsigned char)(carry % 10);
            carry /= 10;
        }
    }
    int top = dlen - 1;
    /* Java: resultString.charAt(0) must be '1' (sentinel), which is stripped. */
    if (dec[top] == 1) top--;
    for (int d = top; d >= 0; d--)
        pb_append(out, (char)('0' + dec[d]));
}

static char *pdf417_decode_codewords_data(const int *codewords, int num_cw) {
    if (num_cw < 2) return NULL;

    /* First codeword is symbol length descriptor */
    int data_count = codewords[0];
    (void)data_count;

    PDF417Buf result;
    pb_init(&result);
    if (!result.data) return NULL;

    int mode = PDF_TEXT_MODE;
    int sub_mode = TC_ALPHA;
    int i = 1;

    while (i < num_cw) {
        int cw = codewords[i];

        /* Mode latch codewords */
        if (cw == 900) { mode = PDF_TEXT_MODE; sub_mode = TC_ALPHA; i++; continue; }
        if (cw == 901) { mode = PDF_BYTE_MODE; i++; continue; }
        if (cw == 902) { mode = PDF_NUMERIC_MODE; i++; continue; }
        if (cw == 913) {
            /* Byte mode shift — single byte from next codeword */
            i++;
            if (i < num_cw) pb_append(&result, (char)(codewords[i] % 256));
            i++;
            continue;
        }
        if (cw >= 903 && cw <= 912) { i++; continue; } /* Reserved */
        if (cw >= 922 && cw <= 928) { i++; continue; } /* Special modes, skip */

        if (mode == PDF_TEXT_MODE) {
            /* Collect all text compaction values into a flat array.
             * Each codeword produces 2 values (high, low). Process them
             * sequentially so shifts that cross CW boundaries work. */
            int tc_vals[256];
            int tc_count = 0;

            /* Gather values from consecutive text-mode codewords */
            while (i < num_cw && tc_count < 254) {
                int tcw = codewords[i];
                if (tcw == 900 || tcw == 901 || tcw == 902 || tcw == 913 ||
                    (tcw >= 903 && tcw <= 912) || (tcw >= 922 && tcw <= 928))
                    break; /* mode switch — stop gathering */
                tc_vals[tc_count++] = tcw / 30;
                tc_vals[tc_count++] = tcw % 30;
                i++;
            }

            /* Process the value stream */
            for (int vi = 0; vi < tc_count; vi++) {
                int val = tc_vals[vi];

                if (sub_mode == TC_ALPHA) {
                    if (val < 26) pb_append(&result, (char)('A' + val));
                    else if (val == 26) pb_append(&result, ' ');
                    else if (val == 27) sub_mode = TC_LOWER;
                    else if (val == 28) sub_mode = TC_MIXED;
                    else if (val == 29) {
                        /* Punct shift: NEXT value from punct table, then back */
                        vi++;
                        if (vi < tc_count && tc_vals[vi] < (int)sizeof(TC_PUNCT_TABLE) - 1)
                            pb_append(&result, TC_PUNCT_TABLE[tc_vals[vi]]);
                    }
                } else if (sub_mode == TC_LOWER) {
                    if (val < 26) pb_append(&result, (char)('a' + val));
                    else if (val == 26) pb_append(&result, ' ');
                    else if (val == 27) {
                        /* Alpha shift: NEXT value as uppercase, then back to lower */
                        vi++;
                        if (vi < tc_count) {
                            int next = tc_vals[vi];
                            if (next < 26) pb_append(&result, (char)('A' + next));
                            else if (next == 26) pb_append(&result, ' ');
                        }
                    }
                    else if (val == 28) sub_mode = TC_MIXED;
                    else if (val == 29) {
                        vi++;
                        if (vi < tc_count && tc_vals[vi] < (int)sizeof(TC_PUNCT_TABLE) - 1)
                            pb_append(&result, TC_PUNCT_TABLE[tc_vals[vi]]);
                    }
                } else if (sub_mode == TC_MIXED) {
                    if (val < (int)sizeof(TC_MIXED_TABLE) - 1)
                        pb_append(&result, TC_MIXED_TABLE[val]);
                    else if (val == 25) sub_mode = TC_PUNCT;
                    else if (val == 26) pb_append(&result, ' ');
                    else if (val == 27) sub_mode = TC_LOWER;
                    else if (val == 28) sub_mode = TC_ALPHA;
                    else if (val == 29) {
                        vi++;
                        if (vi < tc_count && tc_vals[vi] < (int)sizeof(TC_PUNCT_TABLE) - 1)
                            pb_append(&result, TC_PUNCT_TABLE[tc_vals[vi]]);
                    }
                } else if (sub_mode == TC_PUNCT) {
                    if (val < (int)sizeof(TC_PUNCT_TABLE) - 1)
                        pb_append(&result, TC_PUNCT_TABLE[val]);
                    else if (val == 29) sub_mode = TC_ALPHA;
                }
            }
        } else if (mode == PDF_BYTE_MODE) {
            /* Each codeword is a byte value (mod 256) */
            pb_append(&result, (char)(cw % 256));
            i++;
            /* Check if we should switch back */
            if (i < num_cw && (codewords[i] == 900 || codewords[i] == 901 || codewords[i] == 902))
                mode = PDF_TEXT_MODE; /* let mode switch handle it */
        } else if (mode == PDF_NUMERIC_MODE) {
            /* Numeric compaction: gather up to 15 consecutive numeric-data
             * codewords into a base-900 group, then convert to base-10.
             * Java DecodedBitStreamParser.numericCompaction flushes every
             * MAX_NUMERIC_CODEWORDS (15) or at a mode latch. */
            int group[15];
            int gc = 0;
            while (i < num_cw && gc < 15) {
                int ncw = codewords[i];
                if (ncw == 900 || ncw == 901 || ncw == 902 || ncw == 913 ||
                    (ncw >= 903 && ncw <= 912) || (ncw >= 922 && ncw <= 928))
                    break; /* mode latch — stop gathering */
                group[gc++] = ncw;
                i++;
            }
            pdf417_decode_base900(group, gc, &result);
        }
    }

    return result.data;
}

/* ================================================================== */
/*  Column-major scanning PDF417 decoder (ZXing approach)              */
/*  Detects bounding box, scans columns to find codewords, assembles   */
/*  a 2D matrix, applies RS error correction, then decodes text.       */
/* ================================================================== */

/* Detected codeword with position and metadata */
typedef struct {
    int start_x;
    int end_x;
    int value;
    int bucket;   /* ((m0-m2+m4-m6) % 9 + 9) % 9 */
    bool valid;
} PDF417Codeword;

/* Read 8 bar/space modules starting at start_x on the given image row.
 * Returns a decoded codeword, or one with valid=false on failure. */
static PDF417Codeword pdf417_read_codeword(const BitMatrix *matrix, int img_row,
                                            int start_x, float expected_width) {
    PDF417Codeword cw = {0, 0, -1, -1, false};
    int width = matrix->width;

    /* Skip to first black pixel at or after start_x */
    int pos = start_x;
    while (pos < width && !bm_get(matrix, pos, img_row)) pos++;
    if (pos >= width - 8) return cw;

    cw.start_x = pos;

    int widths[8] = {0};
    int ci = 0;
    bool expect_black = true;

    while (pos < width && ci < 8) {
        if (bm_get(matrix, pos, img_row) == expect_black) {
            widths[ci]++;
            pos++;
        } else {
            ci++;
            if (ci < 8) {
                widths[ci] = 1;
                expect_black = !expect_black;
                pos++;
            }
        }
    }

    if (ci < 7) return cw;

    cw.end_x = pos;

    /* Check width reasonableness if we have an expected width */
    if (expected_width > 0) {
        float actual_width = (float)(cw.end_x - cw.start_x);
        if (actual_width < expected_width * 0.5f || actual_width > expected_width * 2.0f)
            return cw;
    }

    /* Compute bucket from raw widths */
    int modules[8];
    pdf417_sample_bit_counts(widths, modules);
    cw.bucket = ((modules[0] - modules[2] + modules[4] - modules[6]) % 9 + 9) % 9;

    /* Decode codeword: try exact match first, then closest */
    int bit_value = pdf417_get_bit_value(modules);
    int val = pdf417_get_codeword(bit_value);
    if (val >= 0) {
        cw.value = val;
        cw.valid = true;
    } else {
        val = pdf417_get_closest_codeword(widths);
        if (val >= 0) {
            cw.value = val;
            cw.valid = true;
        }
    }

    return cw;
}

/* Find stop pattern (searching from right side of a row) */
static bool pdf417_find_stop(const BitMatrix *matrix, int img_row, int *stop_start) {
    int width = matrix->width;
    /* Scan from right to find last black pixel, then work backwards */
    int pos = width - 1;
    while (pos > 0 && !bm_get(matrix, pos, img_row)) pos--;
    if (pos < 20) return false;

    /* Now read the stop pattern backwards: 9 modules {7,1,1,3,1,1,1,2,1} */
    int end_x = pos + 1;
    int counters[9] = {0};
    int ci = 0;
    bool expect_black = true;

    while (pos >= 0 && ci < 9) {
        if (bm_get(matrix, pos, img_row) == expect_black) {
            counters[ci]++;
            pos--;
        } else {
            ci++;
            if (ci < 9) {
                counters[ci] = 1;
                expect_black = !expect_black;
                pos--;
            }
        }
    }

    if (ci < 8) return false;

    /* Reverse counters since we read right-to-left */
    for (int i = 0; i < 4; i++) {
        int tmp = counters[i];
        counters[i] = counters[8 - i];
        counters[8 - i] = tmp;
    }

    /* Relaxed match against stop pattern */
    float variance = pattern_match_variance(counters, PDF_STOP_PATTERN, 9, 0.8f);
    if (variance < 0.35f) {
        *stop_start = pos + 1;
        (void)end_x;
        return true;
    }
    return false;
}

DecodeResult *decode_pdf417(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)hints;
    int width = matrix->width;
    int height = matrix->height;

    if (width < 50 || height < 10) return NULL;

    BitArray *row_buf = ba_create(width);
    if (!row_buf) return NULL;

    /* ── Phase 1: Detect bounding box ── */
    /* Scan rows to find start/stop patterns and determine boundaries */
    int bb_top = -1, bb_bottom = -1;
    int bb_left_start = -1, bb_left_end = -1;
    int bb_right = -1;

    /* Accumulate start pattern positions for robust estimation */
    int start_sum_s = 0, start_sum_e = 0, start_count = 0;
    int stop_sum = 0, stop_count = 0;

    /* Sample rows to find boundaries (every few rows for speed) */
    int step = height > 200 ? 3 : 1;
    for (int y = 0; y < height; y += step) {
        bm_get_row(matrix, y, row_buf);
        int s, e;
        if (pdf417_find_start(row_buf, &s, &e)) {
            if (bb_top < 0) bb_top = y;
            bb_bottom = y;
            start_sum_s += s;
            start_sum_e += e;
            start_count++;
        }
        int ss;
        if (pdf417_find_stop(matrix, y, &ss)) {
            stop_sum += ss;
            stop_count++;
        }
    }

    ba_free(row_buf);

    if (start_count < 3 || bb_top < 0) return NULL;

    bb_left_start = start_sum_s / start_count;
    bb_left_end = start_sum_e / start_count;
    if (stop_count > 0) {
        bb_right = stop_sum / stop_count;
    } else {
        bb_right = width;
    }

    float start_pattern_width = (float)(bb_left_end - bb_left_start);
    float module_width = start_pattern_width / 17.0f;
    if (module_width < 0.5f) return NULL;

    float codeword_width = module_width * 17.0f;
    int bb_height = bb_bottom - bb_top + 1;

    /* ── Phase 2: Initial column/row estimates ── */
    /* Estimate number of columns from barcode width */
    /* bb_right is start of stop pattern, bb_left_end is end of start pattern.
     * The region between them contains: left indicator + data columns + right indicator */
    float data_width = (float)(bb_right - bb_left_end);
    int est_num_cols = (int)(data_width / codeword_width + 0.5f);
    if (est_num_cols < PDF_MIN_COLS) est_num_cols = PDF_MIN_COLS;
    if (est_num_cols > PDF_MAX_COLS + 2) est_num_cols = PDF_MAX_COLS + 2;

    /* Total columns including left/right indicators */
    int total_cols = est_num_cols; /* includes left indicator + data + right indicator */

    /* Estimate number of rows: scan middle column to count codeword transitions */
    /* Use a rough estimate first, refine from row indicators later */
    float est_row_height = codeword_width * 0.6f; /* typical aspect ratio */
    if (est_row_height < 3.0f) est_row_height = 3.0f;
    int est_num_rows = (int)((float)bb_height / est_row_height + 0.5f);
    if (est_num_rows < PDF_MIN_ROWS) est_num_rows = PDF_MIN_ROWS;
    if (est_num_rows > PDF_MAX_ROWS) est_num_rows = PDF_MAX_ROWS;

    /* ── Phase 3: Column-major scanning ── */
    /* Allocate codeword storage: [row][col] */
    /* We'll use a flat array, max_rows * max_total_cols */
    int max_det_rows = PDF_MAX_ROWS;
    int max_det_cols = PDF_MAX_COLS + 2; /* +2 for left/right indicators */

    PDF417Codeword *det_cw = (PDF417Codeword *)TRACKED_CALLOC(
        (size_t)max_det_rows * (size_t)max_det_cols, sizeof(PDF417Codeword));
    if (!det_cw) return NULL;

    /* Initialize all as invalid */
    for (int i = 0; i < max_det_rows * max_det_cols; i++)
        det_cw[i].valid = false;

    /* For each logical column, scan all pixel rows in the bounding box */
    /* Track per-row startX for the next column based on previous column's endX */
    int *row_start_x = (int *)TRACKED_CALLOC(max_det_rows, sizeof(int));
    if (!row_start_x) { TRACKED_FREE(det_cw); return NULL; }

    /* Initialize start positions: column 0 starts right after the start pattern */
    for (int r = 0; r < max_det_rows; r++)
        row_start_x[r] = bb_left_end;

    /* Determine pixel row for each logical row */
    float row_height = (float)bb_height / (float)est_num_rows;
    if (row_height < 1.0f) row_height = 1.0f;

    /* Scan each column */
    for (int col = 0; col < total_cols && col < max_det_cols; col++) {
        for (int r = 0; r < est_num_rows && r < max_det_rows; r++) {
            /* Pixel row: center of the logical row */
            int img_row = bb_top + (int)((float)r * row_height + row_height * 0.5f);
            if (img_row < 0) img_row = 0;
            if (img_row >= height) img_row = height - 1;

            int sx = row_start_x[r];
            if (sx < 0) sx = 0;
            if (sx >= width - 8) continue;

            PDF417Codeword cw = pdf417_read_codeword(matrix, img_row, sx, codeword_width);
            if (cw.valid) {
                det_cw[r * max_det_cols + col] = cw;
                /* Update start position for next column on this row */
                row_start_x[r] = cw.end_x;
            } else {
                /* If we failed, try a few nearby rows */
                bool found = false;
                for (int dy = 1; dy <= 3 && !found; dy++) {
                    for (int sign = -1; sign <= 1; sign += 2) {
                        int try_row = img_row + sign * dy;
                        if (try_row < bb_top || try_row > bb_bottom) continue;
                        cw = pdf417_read_codeword(matrix, try_row, sx, codeword_width);
                        if (cw.valid) {
                            det_cw[r * max_det_cols + col] = cw;
                            row_start_x[r] = cw.end_x;
                            found = true;
                            break;
                        }
                    }
                }
                if (!found) {
                    /* Advance start_x by expected codeword width for next column */
                    row_start_x[r] = sx + (int)codeword_width;
                }
            }
        }
    }

    /* ── Phase 4: Parse row indicators to determine actual dimensions ── */
    /* Left indicator (column 0) encodes metadata based on row_num % 3 */
    int detected_num_rows = -1;
    int detected_num_cols = -1;
    int detected_ec_level = -1;

    int row_count_upper = -1;
    int row_count_lower = -1;

    for (int r = 0; r < est_num_rows && r < max_det_rows; r++) {
        PDF417Codeword *lcw = &det_cw[r * max_det_cols + 0]; /* left indicator */
        if (!lcw->valid) continue;

        int cluster = lcw->bucket;
        int cw_val = lcw->value;
        if (cw_val < 0 || cw_val >= PDF_CODEWORD_COUNT) continue;

        /* Determine which metadata field based on cluster/bucket:
         * bucket 0 (cluster 0, row%3==0): row count upper
         * bucket 3 (cluster 3, row%3==1): EC level + row count lower
         * bucket 6 (cluster 6, row%3==2): column count */
        if (cluster == 0) {
            row_count_upper = cw_val / 30;
        } else if (cluster == 3) {
            detected_ec_level = cw_val / 30;
            row_count_lower = cw_val % 30;
        } else if (cluster == 6) {
            detected_num_cols = cw_val / 30 + 1;
        }
    }

    if (row_count_upper >= 0 && row_count_lower >= 0)
        detected_num_rows = row_count_upper * 3 + row_count_lower + 1;

    /* Use detected values or fall back to estimates.
     * For column count, validate against geometric estimate — the indicator
     * might be misread, so don't trust it if it's too far from expected. */
    int num_rows = (detected_num_rows >= PDF_MIN_ROWS && detected_num_rows <= PDF_MAX_ROWS)
                   ? detected_num_rows : est_num_rows;
    int geom_data_cols = est_num_cols - 2; /* geometric estimate minus indicators */
    if (geom_data_cols < 1) geom_data_cols = 1;
    int num_data_cols;
    if (detected_num_cols >= PDF_MIN_COLS && detected_num_cols <= PDF_MAX_COLS
        && detected_num_cols >= geom_data_cols - 1 && detected_num_cols <= geom_data_cols + 1) {
        num_data_cols = detected_num_cols;
    } else {
        num_data_cols = geom_data_cols;
    }

    int ec_level = (detected_ec_level >= 0 && detected_ec_level <= 8)
                   ? detected_ec_level : -1;
    int num_ec_cw = (ec_level >= 0) ? (1 << (ec_level + 1)) : -1;

    /* ── Phase 4b: Re-scan with corrected row count if it changed ── */
    if (detected_num_rows > 0 && detected_num_rows != est_num_rows) {
        /* Re-initialize and re-scan with correct row count */
        for (int i = 0; i < max_det_rows * max_det_cols; i++)
            det_cw[i].valid = false;

        row_height = (float)bb_height / (float)num_rows;
        if (row_height < 1.0f) row_height = 1.0f;

        total_cols = num_data_cols + 2; /* left indicator + data + right indicator */
        if (total_cols > max_det_cols) total_cols = max_det_cols;

        for (int r = 0; r < max_det_rows; r++)
            row_start_x[r] = bb_left_end;

        for (int col = 0; col < total_cols; col++) {
            for (int r = 0; r < num_rows && r < max_det_rows; r++) {
                int img_row = bb_top + (int)((float)r * row_height + row_height * 0.5f);
                if (img_row < 0) img_row = 0;
                if (img_row >= height) img_row = height - 1;

                int sx = row_start_x[r];
                if (sx < 0) sx = 0;
                if (sx >= width - 8) continue;

                PDF417Codeword cw = pdf417_read_codeword(matrix, img_row, sx, codeword_width);
                if (cw.valid) {
                    det_cw[r * max_det_cols + col] = cw;
                    row_start_x[r] = cw.end_x;
                } else {
                    bool found = false;
                    for (int dy = 1; dy <= 3 && !found; dy++) {
                        for (int sign = -1; sign <= 1; sign += 2) {
                            int try_row = img_row + sign * dy;
                            if (try_row < bb_top || try_row > bb_bottom) continue;
                            cw = pdf417_read_codeword(matrix, try_row, sx, codeword_width);
                            if (cw.valid) {
                                det_cw[r * max_det_cols + col] = cw;
                                row_start_x[r] = cw.end_x;
                                found = true;
                                break;
                            }
                        }
                    }
                    if (!found)
                        row_start_x[r] = sx + (int)codeword_width;
                }
            }
        }
    } else {
        total_cols = num_data_cols + 2;
        if (total_cols > max_det_cols) total_cols = max_det_cols;
    }

    TRACKED_FREE(row_start_x);

    /* ── Phase 5: Assemble codeword matrix ── */
    /* Build a 2D matrix of data codewords (excluding indicators) */
    int *cw_matrix = (int *)TRACKED_MALLOC(sizeof(int) * (size_t)num_rows * (size_t)num_data_cols);
    if (!cw_matrix) { TRACKED_FREE(det_cw); return NULL; }

    /* Initialize to -1 (erasure) */
    for (int i = 0; i < num_rows * num_data_cols; i++)
        cw_matrix[i] = -1;

    /* Fill from detected codewords: columns 1..num_data_cols are data */
    for (int r = 0; r < num_rows && r < max_det_rows; r++) {
        for (int c = 1; c <= num_data_cols && c < total_cols - 1; c++) {
            PDF417Codeword *dcw = &det_cw[r * max_det_cols + c];
            if (dcw->valid && dcw->value >= 0 && dcw->value < PDF_CODEWORD_COUNT) {
                cw_matrix[r * num_data_cols + (c - 1)] = dcw->value;
            }
        }
    }

    TRACKED_FREE(det_cw);

    /* ── Phase 6: Flatten to 1D and apply error correction ── */
    int total_cw = num_rows * num_data_cols;
    if (total_cw < 3) {
        TRACKED_FREE(cw_matrix);
        return NULL;
    }

    int *codewords = (int *)TRACKED_MALLOC(sizeof(int) * (size_t)total_cw);
    if (!codewords) { TRACKED_FREE(cw_matrix); return NULL; }

    /* Track erasure positions */
    int *erasures = (int *)TRACKED_MALLOC(sizeof(int) * (size_t)total_cw);
    int num_erasures = 0;

    for (int r = 0; r < num_rows; r++) {
        for (int c = 0; c < num_data_cols; c++) {
            int idx = r * num_data_cols + c;
            int val = cw_matrix[idx];
            if (val < 0) {
                codewords[idx] = 0; /* placeholder for erasure */
                if (erasures) erasures[num_erasures++] = idx;
            } else {
                codewords[idx] = val;
            }
        }
    }

    TRACKED_FREE(cw_matrix);

    /* Determine EC codeword count from symbol length descriptor or detected EC level */
    int symbol_len = codewords[0];
    int data_cw_count;
    int ec_cw_count;

    if (num_ec_cw > 0 && num_ec_cw < total_cw) {
        ec_cw_count = num_ec_cw;
        data_cw_count = total_cw - ec_cw_count;
    } else if (symbol_len > 0 && symbol_len < total_cw) {
        data_cw_count = symbol_len;
        ec_cw_count = total_cw - symbol_len;
    } else {
        /* Fallback: assume EC level 2 (8 EC codewords) */
        ec_cw_count = 8;
        data_cw_count = total_cw - ec_cw_count;
        if (data_cw_count < 2) {
            ec_cw_count = 2;
            data_cw_count = total_cw - ec_cw_count;
        }
    }

    if (data_cw_count < 2 || ec_cw_count < 2) {
        TRACKED_FREE(codewords);
        TRACKED_FREE(erasures);
        return NULL;
    }

    /* Apply RS error correction */
    if (ec_cw_count > 0 && ec_cw_count < total_cw) {
        rs_decode_pdf417(codewords, total_cw, ec_cw_count);
    }

    TRACKED_FREE(erasures);

    /* ── Phase 7: Decode text ── */
    char *text = pdf417_decode_codewords_data(codewords, data_cw_count);
    TRACKED_FREE(codewords);

    if (!text || text[0] == '\0') {
        TRACKED_FREE(text);
        return NULL;
    }

    DecodeResult *result = result_create(FORMAT_PDF_417, text);
    TRACKED_FREE(text);
    return result;
}
