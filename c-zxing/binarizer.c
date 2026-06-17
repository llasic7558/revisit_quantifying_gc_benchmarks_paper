/*
 * HybridBinarizer and GlobalHistogramBinarizer.
 * Ported from ZXing 3.5.2 Java source.
 */
#include "zxing.h"

/* ── Constants matching ZXing ────────────────────────────────────── */

#define BLOCK_SIZE_POWER 3
#define BLOCK_SIZE       8   /* 1 << BLOCK_SIZE_POWER */
#define BLOCK_SIZE_MASK  7   /* BLOCK_SIZE - 1 */
#define MINIMUM_DIMENSION 40
#define MIN_DYNAMIC_RANGE 24

#define LUMINANCE_BITS    5
#define LUMINANCE_SHIFT   3  /* 8 - LUMINANCE_BITS */
#define LUMINANCE_BUCKETS 32

/* ── GlobalHistogramBinarizer helpers ────────────────────────────── */

static int estimate_black_point(const int *buckets) {
    /* Find tallest peak */
    int max_bucket_count = 0;
    int first_peak = 0;
    int num_buckets = LUMINANCE_BUCKETS;

    for (int i = 0; i < num_buckets; i++) {
        if (buckets[i] > max_bucket_count) {
            max_bucket_count = buckets[i];
            first_peak = i;
        }
    }

    /* Find second peak (farthest from first with decent count) */
    int second_peak = 0;
    int second_peak_score = 0;
    for (int i = 0; i < num_buckets; i++) {
        int dist = i - first_peak;
        int score = buckets[i] * dist * dist;
        if (score > second_peak_score) {
            second_peak_score = score;
            second_peak = i;
        }
    }

    /* Ensure first_peak < second_peak */
    if (first_peak > second_peak) {
        int tmp = first_peak;
        first_peak = second_peak;
        second_peak = tmp;
    }

    if (second_peak - first_peak <= num_buckets / 16)
        return -1; /* not enough contrast */

    /* Find valley between peaks */
    int best_valley = second_peak - 1;
    int best_valley_score = -1;
    for (int i = second_peak - 1; i > first_peak; i--) {
        int from_first = i - first_peak;
        int score = from_first * from_first * (second_peak - i) *
                    (max_bucket_count - buckets[i]);
        if (score > best_valley_score) {
            best_valley_score = score;
            best_valley = i;
        }
    }

    return best_valley << LUMINANCE_SHIFT;
}

bool global_histogram_row(const LuminanceSource *src, int y, BitArray *row) {
    int width = src->width;
    const uint8_t *luminances = src->data + y * width;

    /* Ensure row size */
    if (row->size < width) {
        ba_free(row);
        /* Reconstruct — caller should handle this better but this is safe */
        BitArray *new_row = ba_create(width);
        *row = *new_row;
        free(new_row); /* free the struct shell only */
    } else {
        ba_clear(row);
    }

    /* Build histogram */
    int buckets[LUMINANCE_BUCKETS];
    memset(buckets, 0, sizeof(buckets));
    for (int x = 0; x < width; x++)
        buckets[luminances[x] >> LUMINANCE_SHIFT]++;

    int threshold = estimate_black_point(buckets);
    if (threshold < 0) return false;

    /* Apply threshold with smoothing for wider images */
    if (width < 3) {
        for (int x = 0; x < width; x++)
            if (luminances[x] < threshold)
                ba_set(row, x);
    } else {
        int left = luminances[0] & 0xFF;
        int center = luminances[1] & 0xFF;
        for (int x = 1; x < width - 1; x++) {
            int right = luminances[x + 1] & 0xFF;
            /* Smoothed: (4*center - left - right) / 2 < threshold */
            if (((center * 4) - left - right) / 2 < threshold)
                ba_set(row, x);
            left = center;
            center = right;
        }
    }
    return true;
}

/* ── HybridBinarizer ─────────────────────────────────────────────── */

static int **calculate_black_points(const uint8_t *luminances, int sub_width,
                                     int sub_height, int width, int height) {
    int max_y_offset = height - BLOCK_SIZE;
    int max_x_offset = width - BLOCK_SIZE;

    int **black_points = (int **)TRACKED_MALLOC(sub_height * sizeof(int *));
    for (int i = 0; i < sub_height; i++)
        black_points[i] = (int *)TRACKED_CALLOC(sub_width, sizeof(int));

    for (int y = 0; y < sub_height; y++) {
        int y_offset = y << BLOCK_SIZE_POWER;
        if (y_offset > max_y_offset) y_offset = max_y_offset;

        for (int x = 0; x < sub_width; x++) {
            int x_offset = x << BLOCK_SIZE_POWER;
            if (x_offset > max_x_offset) x_offset = max_x_offset;

            int sum = 0;
            int min_val = 255;
            int max_val = 0;

            int offset = y_offset * width + x_offset;
            for (int yy = 0; yy < BLOCK_SIZE; yy++) {
                for (int xx = 0; xx < BLOCK_SIZE; xx++) {
                    int pixel = luminances[offset + xx];
                    sum += pixel;
                    if (pixel < min_val) min_val = pixel;
                    if (pixel > max_val) max_val = pixel;
                }

                /* If dynamic range found, just count remaining pixels */
                if (max_val - min_val > MIN_DYNAMIC_RANGE) {
                    yy++;
                    offset += width;
                    for (; yy < BLOCK_SIZE; yy++) {
                        for (int xx = 0; xx < BLOCK_SIZE; xx++)
                            sum += luminances[offset + xx];
                        offset += width;
                    }
                    break;
                }
                offset += width;
            }

            /* average = sum / 64, but use shift: sum >> 6 */
            int average = sum >> 6;

            if (max_val - min_val <= MIN_DYNAMIC_RANGE) {
                /* Flat area: use min/2 as threshold, but check neighbors */
                average = min_val / 2;
                if (y > 0 && x > 0) {
                    /* Java HybridBinarizer.calculateBlackPoints (verified against
                     * 3.5.2 bytecode): the LEFT neighbor (same row, prev col)
                     * carries the 2x weight, not the top neighbor:
                     *   (blackPoints[y-1][x] + 2*blackPoints[y][x-1]
                     *      + blackPoints[y-1][x-1]) / 4 */
                    int bp = (black_points[y - 1][x] +
                              2 * black_points[y][x - 1] +
                              black_points[y - 1][x - 1]) / 4;
                    if (min_val < bp)
                        average = bp;
                }
            }

            black_points[y][x] = average;
        }
    }

    return black_points;
}

static int cap(int value, int max_val) {
    return value < 2 ? 2 : (value < max_val ? value : max_val);
}

static void threshold_block(const uint8_t *luminances, int x_offset, int y_offset,
                             int threshold, int stride, BitMatrix *matrix) {
    int offset = y_offset * stride + x_offset;
    for (int y = 0; y < BLOCK_SIZE; y++) {
        for (int x = 0; x < BLOCK_SIZE; x++) {
            /* Pixel <= threshold means black (set bit) */
            if ((luminances[offset + x] & 0xFF) <= threshold)
                bm_set(matrix, x_offset + x, y_offset + y);
        }
        offset += stride;
    }
}

static void calculate_threshold_for_block(const uint8_t *luminances,
                                           int sub_width, int sub_height,
                                           int width, int height,
                                           int **black_points,
                                           BitMatrix *matrix) {
    int max_y_offset = height - BLOCK_SIZE;
    int max_x_offset = width - BLOCK_SIZE;

    for (int y = 0; y < sub_height; y++) {
        int y_offset = y << BLOCK_SIZE_POWER;
        if (y_offset > max_y_offset) y_offset = max_y_offset;

        int top = cap(y, sub_height - 3);

        for (int x = 0; x < sub_width; x++) {
            int x_offset = x << BLOCK_SIZE_POWER;
            if (x_offset > max_x_offset) x_offset = max_x_offset;

            int left = cap(x, sub_width - 3);

            /* Sum 5x5 neighborhood of black points */
            int sum = 0;
            for (int z = -2; z <= 2; z++) {
                int *row = black_points[top + z];
                sum += row[left - 2] + row[left - 1] + row[left] +
                       row[left + 1] + row[left + 2];
            }
            int average = sum / 25;

            threshold_block(luminances, x_offset, y_offset, average, width, matrix);
        }
    }
}

BitMatrix *global_histogram_binarize(const LuminanceSource *src) {
    int width = src->width;
    int height = src->height;
    BitMatrix *matrix = bm_create(width, height);
    if (!matrix) return NULL;

    int buckets[LUMINANCE_BUCKETS];
    memset(buckets, 0, sizeof(buckets));
    for (int i = 0; i < width * height; i++)
        buckets[src->data[i] >> LUMINANCE_SHIFT]++;

    int threshold = estimate_black_point(buckets);
    if (threshold < 0) threshold = 128;

    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            if (src->data[y * width + x] <= threshold)
                bm_set(matrix, x, y);

    return matrix;
}

BitMatrix *hybrid_binarize(const LuminanceSource *src) {
    int width = src->width;
    int height = src->height;

    if (width < MINIMUM_DIMENSION || height < MINIMUM_DIMENSION) {
        /* Fall back to global histogram for small images */
        BitMatrix *matrix = bm_create(width, height);
        if (!matrix) return NULL;

        /* Simple global threshold */
        int buckets[LUMINANCE_BUCKETS];
        memset(buckets, 0, sizeof(buckets));
        for (int i = 0; i < width * height; i++)
            buckets[src->data[i] >> LUMINANCE_SHIFT]++;

        int threshold = estimate_black_point(buckets);
        if (threshold < 0) threshold = 128;

        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
                if (src->data[y * width + x] <= threshold)
                    bm_set(matrix, x, y);

        return matrix;
    }

    const uint8_t *luminances = src->data;

    int sub_width = width >> BLOCK_SIZE_POWER;
    if ((width & BLOCK_SIZE_MASK) != 0) sub_width++;

    int sub_height = height >> BLOCK_SIZE_POWER;
    if ((height & BLOCK_SIZE_MASK) != 0) sub_height++;

    int **black_points = calculate_black_points(luminances, sub_width, sub_height,
                                                 width, height);

    BitMatrix *matrix = bm_create(width, height);
    if (!matrix) {
        for (int i = 0; i < sub_height; i++) TRACKED_FREE(black_points[i]);
        TRACKED_FREE(black_points);
        return NULL;
    }

    calculate_threshold_for_block(luminances, sub_width, sub_height,
                                   width, height, black_points, matrix);

    for (int i = 0; i < sub_height; i++)
        TRACKED_FREE(black_points[i]);
    TRACKED_FREE(black_points);

    return matrix;
}
