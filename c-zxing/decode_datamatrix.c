/*
 * Data Matrix decoder.
 * Ported from ZXing 3.5.2 Java source:
 *   - DataMatrixReader, Detector, Decoder
 *   - BitMatrixParser, Version, DecodedBitStreamParser
 */
#include "zxing.h"

/* ================================================================== */
/*  Data Matrix Version table                                          */
/* ================================================================== */

typedef struct {
    int rows, cols;           /* symbol size */
    int data_regions_row;     /* number of data region rows */
    int data_regions_col;     /* number of data region columns */
    int data_cw;              /* data codewords */
    int ec_cw;                /* error correction codewords */
    int rs_block_data;        /* data codewords per RS block */
    int rs_block_ec;          /* EC codewords per RS block */
} DMVersion;

static const DMVersion DM_VERSIONS[] = {
    {10, 10, 1, 1, 3, 5, 3, 5},
    {12, 12, 1, 1, 5, 7, 5, 7},
    {14, 14, 1, 1, 8, 10, 8, 10},
    {16, 16, 1, 1, 12, 12, 12, 12},
    {18, 18, 1, 1, 18, 14, 18, 14},
    {20, 20, 1, 1, 22, 18, 22, 18},
    {22, 22, 1, 1, 30, 20, 30, 20},
    {24, 24, 1, 1, 36, 24, 36, 24},
    {26, 26, 1, 1, 44, 28, 44, 28},
    {32, 32, 2, 2, 62, 36, 62, 36},
    {36, 36, 2, 2, 86, 42, 86, 42},
    {40, 40, 2, 2, 114, 48, 114, 48},
    {44, 44, 2, 2, 144, 56, 144, 56},
    {48, 48, 2, 2, 174, 68, 174, 68},
    {52, 52, 2, 2, 204, 84, 102, 42},
    {64, 64, 4, 4, 280, 112, 140, 56},
    {72, 72, 4, 4, 368, 144, 92, 36},
    {80, 80, 4, 4, 456, 192, 114, 48},
    {88, 88, 4, 4, 576, 224, 144, 56},
    {96, 96, 4, 4, 696, 272, 174, 68},
    {104, 104, 4, 4, 816, 336, 136, 56},
    {120, 120, 6, 6, 1050, 408, 175, 68},
    {132, 132, 6, 6, 1304, 496, 163, 62},
    {144, 144, 6, 6, 1558, 620, 156, 62},
    /* Rectangular forms */
    {8, 18, 1, 1, 5, 7, 5, 7},
    {8, 32, 1, 2, 10, 11, 10, 11},
    {12, 26, 1, 1, 16, 14, 16, 14},
    {12, 36, 1, 2, 22, 18, 22, 18},
    {16, 36, 1, 2, 32, 24, 16, 12},
    {16, 48, 1, 2, 49, 28, 49, 28},
};
#define DM_NUM_VERSIONS ((int)(sizeof(DM_VERSIONS)/sizeof(DM_VERSIONS[0])))

static const DMVersion *dm_get_version(int rows, int cols) {
    for (int i = 0; i < DM_NUM_VERSIONS; i++) {
        if (DM_VERSIONS[i].rows == rows && DM_VERSIONS[i].cols == cols)
            return &DM_VERSIONS[i];
    }
    return NULL;
}

/* ================================================================== */
/*  BitMatrix Parser: extract data codewords using the special DM      */
/*  placement pattern (utah, corner cases).                            */
/* ================================================================== */

/* DM uses a complex mapping from module coordinates to codeword bits.
 * For simplicity and correctness, we implement the "readCodewords" method
 * which walks modules in the canonical order. */

/* Module reading helper */
typedef struct {
    const BitMatrix *bits;
    int rows, cols;  /* mapped (data) dimensions: total minus finder lines */
    bool *read;
} DMBitReader;

static bool dm_module(DMBitReader *r, int row, int col) {
    /* Wrap around */
    if (row < 0) { row += r->rows; col += 4 - ((r->rows + 4) % 8); }
    if (col < 0) { col += r->cols; row += 4 - ((r->cols + 4) % 8); }
    if (row >= r->rows) row -= r->rows;
    if (col >= r->cols) col -= r->cols;
    int idx = row * r->cols + col;
    if (idx >= 0 && idx < r->rows * r->cols)
        r->read[idx] = true;
    if (row >= 0 && row < r->rows && col >= 0 && col < r->cols)
        return bm_get(r->bits, col, row);
    return false;
}

static int dm_utah(DMBitReader *r, int row, int col) {
    int v = 0;
    if (dm_module(r, row - 2, col - 2)) v |= 128;
    if (dm_module(r, row - 2, col - 1)) v |= 64;
    if (dm_module(r, row - 1, col - 2)) v |= 32;
    if (dm_module(r, row - 1, col - 1)) v |= 16;
    if (dm_module(r, row - 1, col))     v |= 8;
    if (dm_module(r, row,     col - 2)) v |= 4;
    if (dm_module(r, row,     col - 1)) v |= 2;
    if (dm_module(r, row,     col))     v |= 1;
    return v;
}

/* Corner case 1 */
static int dm_corner1(DMBitReader *r) {
    int nr = r->rows, nc = r->cols;
    int v = 0;
    if (dm_module(r, nr - 1, 0))      v |= 128;
    if (dm_module(r, nr - 1, 1))      v |= 64;
    if (dm_module(r, nr - 1, 2))      v |= 32;
    if (dm_module(r, 0, nc - 2))      v |= 16;
    if (dm_module(r, 0, nc - 1))      v |= 8;
    if (dm_module(r, 1, nc - 1))      v |= 4;
    if (dm_module(r, 2, nc - 1))      v |= 2;
    if (dm_module(r, 3, nc - 1))      v |= 1;
    return v;
}

/* Corner case 2 */
static int dm_corner2(DMBitReader *r) {
    int nr = r->rows, nc = r->cols;
    int v = 0;
    if (dm_module(r, nr - 3, 0))      v |= 128;
    if (dm_module(r, nr - 2, 0))      v |= 64;
    if (dm_module(r, nr - 1, 0))      v |= 32;
    if (dm_module(r, 0, nc - 4))      v |= 16;
    if (dm_module(r, 0, nc - 3))      v |= 8;
    if (dm_module(r, 0, nc - 2))      v |= 4;
    if (dm_module(r, 0, nc - 1))      v |= 2;
    if (dm_module(r, 1, nc - 1))      v |= 1;
    return v;
}

/* Corner case 3 */
static int dm_corner3(DMBitReader *r) {
    int nr = r->rows, nc = r->cols;
    int v = 0;
    if (dm_module(r, nr - 3, 0))      v |= 128;
    if (dm_module(r, nr - 2, 0))      v |= 64;
    if (dm_module(r, nr - 1, 0))      v |= 32;
    if (dm_module(r, 0, nc - 2))      v |= 16;
    if (dm_module(r, 0, nc - 1))      v |= 8;
    if (dm_module(r, 1, nc - 1))      v |= 4;
    if (dm_module(r, 2, nc - 1))      v |= 2;
    if (dm_module(r, 3, nc - 1))      v |= 1;
    return v;
}

/* Corner case 4 */
static int dm_corner4(DMBitReader *r) {
    int nr = r->rows, nc = r->cols;
    int v = 0;
    if (dm_module(r, nr - 1, 0))      v |= 128;
    if (dm_module(r, nr - 1, nc - 1)) v |= 64;
    if (dm_module(r, 0, nc - 3))      v |= 32;
    if (dm_module(r, 0, nc - 2))      v |= 16;
    if (dm_module(r, 0, nc - 1))      v |= 8;
    if (dm_module(r, 1, nc - 3))      v |= 4;
    if (dm_module(r, 1, nc - 2))      v |= 2;
    if (dm_module(r, 1, nc - 1))      v |= 1;
    return v;
}

/* Extract the "mapped" bit matrix by removing finder/alignment lines */
static BitMatrix *dm_extract_data_bits(const BitMatrix *image, const DMVersion *ver) {
    int sym_rows = ver->rows;
    int sym_cols = ver->cols;
    int dr_rows = ver->data_regions_row;
    int dr_cols = ver->data_regions_col;

    /* Data region dimensions (each bounded by finder/alignment lines) */
    int region_h = (sym_rows / dr_rows) - 2;
    int region_w = (sym_cols / dr_cols) - 2;

    int mapped_rows = region_h * dr_rows;
    int mapped_cols = region_w * dr_cols;

    BitMatrix *mapped = bm_create(mapped_cols, mapped_rows);
    if (!mapped) return NULL;

    for (int dr = 0; dr < dr_rows; dr++) {
        for (int dc = 0; dc < dr_cols; dc++) {
            /* Source offset: skip finder lines */
            int src_row_offset = dr * (region_h + 2) + 1;
            int src_col_offset = dc * (region_w + 2) + 1;
            /* Dest offset in mapped matrix */
            int dst_row_offset = dr * region_h;
            int dst_col_offset = dc * region_w;

            for (int y = 0; y < region_h; y++) {
                for (int x = 0; x < region_w; x++) {
                    if (bm_get(image, src_col_offset + x, src_row_offset + y))
                        bm_set(mapped, dst_col_offset + x, dst_row_offset + y);
                }
            }
        }
    }
    return mapped;
}

static uint8_t *dm_read_codewords(const BitMatrix *mapped, int mapped_rows, int mapped_cols,
                                    int total_cw, int *out_len) {
    uint8_t *result = (uint8_t *)TRACKED_MALLOC(total_cw);
    if (!result) return NULL;
    memset(result, 0, total_cw);

    bool *read_flag = (bool *)TRACKED_CALLOC(mapped_rows * mapped_cols, sizeof(bool));
    if (!read_flag) { TRACKED_FREE(result); return NULL; }

    DMBitReader reader;
    reader.bits = mapped;
    reader.rows = mapped_rows;
    reader.cols = mapped_cols;
    reader.read = read_flag;

    int idx = 0;
    int row = 4, col = 0;

    while (row < mapped_rows || col < mapped_cols) {
        /* Check corner cases */
        if (row == mapped_rows && col == 0) {
            if (idx < total_cw) result[idx++] = (uint8_t)dm_corner1(&reader);
            row -= 2; col += 2;
        } else if (row == mapped_rows - 2 && col == 0 && mapped_cols % 4 != 0) {
            if (idx < total_cw) result[idx++] = (uint8_t)dm_corner2(&reader);
            row -= 2; col += 2;
        } else if (row == mapped_rows + 4 && col == 2 && mapped_cols % 8 == 0) {
            if (idx < total_cw) result[idx++] = (uint8_t)dm_corner3(&reader);
            row -= 2; col += 2;
        } else if (row == mapped_rows - 2 && col == 0 && mapped_cols % 4 == 0) {
            if (idx < total_cw) result[idx++] = (uint8_t)dm_corner4(&reader);
            row -= 2; col += 2;
        }

        /* Sweep upward and to the right */
        while (row >= 0 && col < mapped_cols) {
            if (row < mapped_rows && col >= 0 && !read_flag[row * mapped_cols + col]) {
                if (idx < total_cw) result[idx++] = (uint8_t)dm_utah(&reader, row, col);
            }
            row -= 2;
            col += 2;
        }
        row += 1;
        col += 3;

        /* Sweep downward and to the left */
        while (row < mapped_rows && col >= 0) {
            if (row >= 0 && col < mapped_cols && !read_flag[row * mapped_cols + col]) {
                if (idx < total_cw) result[idx++] = (uint8_t)dm_utah(&reader, row, col);
            }
            row += 2;
            col -= 2;
        }
        row += 3;
        col += 1;

        if (row >= mapped_rows && col >= mapped_cols) break;
    }

    TRACKED_FREE(read_flag);
    *out_len = idx;
    return result;
}

/* ================================================================== */
/*  DM Decoded Bit Stream Parser                                       */
/* ================================================================== */

/* Data Matrix encoding modes */
#define DM_ASCII     0
#define DM_C40       1
#define DM_TEXT      2
#define DM_ANSIX12   3
#define DM_EDIFACT   4
#define DM_BASE256   5

static const char C40_BASIC_SET[] =
    " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const char TEXT_BASIC_SET[] =
    " 0123456789abcdefghijklmnopqrstuvwxyz";

/* Append a character to dynamic buffer */
typedef struct {
    char *data;
    int len;
    int cap;
} DynStr;

static void ds_init(DynStr *s) {
    s->cap = 256;
    s->data = (char *)TRACKED_MALLOC(s->cap);
    s->len = 0;
    if (s->data) s->data[0] = '\0';
}

static void ds_append_char(DynStr *s, char c) {
    if (s->len + 1 >= s->cap) {
        s->cap *= 2;
        s->data = (char *)TRACKED_REALLOC(s->data, s->cap);
    }
    if (s->data) {
        s->data[s->len++] = c;
        s->data[s->len] = '\0';
    }
}

static char *dm_decode_data(const uint8_t *data, int data_len) {
    DynStr result;
    ds_init(&result);
    if (!result.data) return NULL;

    int mode = DM_ASCII;
    int i = 0;

    while (i < data_len) {
        if (mode == DM_ASCII) {
            int val = data[i] & 0xFF;
            i++;
            if (val == 0) {
                break;
            } else if (val <= 128) {
                ds_append_char(&result, (char)(val - 1));
            } else if (val == 129) {
                break;
            } else if (val <= 229) {
                int pair = val - 130;
                ds_append_char(&result, '0' + pair / 10);
                ds_append_char(&result, '0' + pair % 10);
            } else if (val == 230) {
                mode = DM_C40;
            } else if (val == 231) {
                mode = DM_BASE256;
            } else if (val == 235) {
                if (i < data_len) {
                    int next = (data[i] & 0xFF) - 1 + 128;
                    ds_append_char(&result, (char)next);
                    i++;
                }
            } else if (val == 238) {
                mode = DM_ANSIX12;
            } else if (val == 239) {
                mode = DM_TEXT;
            } else if (val == 240) {
                mode = DM_EDIFACT;
            }
        } else if (mode == DM_C40 || mode == DM_TEXT) {
            if (i + 1 >= data_len) break;
            int d1 = data[i] & 0xFF;
            int d2 = data[i + 1] & 0xFF;

            if (d1 == 254) {
                /* Unlatch: d1 is the unlatch marker (single byte, not a pair).
                 * Only consume d1; d2 is the first byte of ASCII mode. */
                i += 1;
                mode = DM_ASCII;
                continue;
            }
            i += 2;

            int v = (d1 << 8) | d2;
            int c1 = (v - 1) / 1600;
            int c2 = ((v - 1) / 40) % 40;
            int c3 = (v - 1) % 40;

            int chars[3] = {c1, c2, c3};
            const char *basic_set = (mode == DM_C40) ? C40_BASIC_SET : TEXT_BASIC_SET;
            int shift = 0;

            for (int k = 0; k < 3; k++) {
                int c = chars[k];
                if (shift == 0) {
                    if (c == 0) { shift = 1; continue; }
                    else if (c == 1) { shift = 2; continue; }
                    else if (c == 2) { shift = 3; continue; }
                    else if (c >= 3 && c < 3 + (int)strlen(basic_set))
                        ds_append_char(&result, basic_set[c - 3]);
                } else if (shift == 1) {
                    if (c < 32) ds_append_char(&result, (char)c);
                    shift = 0;
                } else if (shift == 2) {
                    static const char punct[] = "!\"#$%&'()*+,-./:;<=>?@[\\]^_";
                    if (c < (int)sizeof(punct) - 1)
                        ds_append_char(&result, punct[c]);
                    shift = 0;
                } else if (shift == 3) {
                    /* Shift 3: c=0 is backtick, c=1..26 are letters, c=27..31 are {|}~DEL */
                    if (c == 0) {
                        ds_append_char(&result, '`');
                    } else if (c >= 1 && c <= 26) {
                        if (mode == DM_C40)
                            ds_append_char(&result, (char)('a' + c - 1));
                        else
                            ds_append_char(&result, (char)('A' + c - 1));
                    } else if (c >= 27 && c <= 30) {
                        ds_append_char(&result, (char)('{' + c - 27));
                    } else if (c == 31) {
                        ds_append_char(&result, (char)127); /* DEL */
                    }
                    shift = 0;
                }
            }
        } else if (mode == DM_ANSIX12) {
            if (i + 1 >= data_len) break;
            int d1 = data[i] & 0xFF;
            int d2 = data[i + 1] & 0xFF;

            if (d1 == 254) { i += 1; mode = DM_ASCII; continue; }
            i += 2;

            int v = (d1 << 8) | d2;
            int c1 = (v - 1) / 1600;
            int c2 = ((v - 1) / 40) % 40;
            int c3 = (v - 1) % 40;
            int x12chars[3] = {c1, c2, c3};

            for (int k = 0; k < 3; k++) {
                int c = x12chars[k];
                if (c == 0) ds_append_char(&result, '\r');
                else if (c == 1) ds_append_char(&result, '*');
                else if (c == 2) ds_append_char(&result, '>');
                else if (c == 3) ds_append_char(&result, ' ');
                else if (c >= 4 && c <= 13) ds_append_char(&result, (char)('0' + c - 4));
                else if (c >= 14 && c <= 39) ds_append_char(&result, (char)('A' + c - 14));
            }
        } else if (mode == DM_EDIFACT) {
            if (i + 2 >= data_len) break;
            int d1 = data[i] & 0xFF;
            int d2 = data[i + 1] & 0xFF;
            int d3 = data[i + 2] & 0xFF;
            i += 3;

            int v = (d1 << 16) | (d2 << 8) | d3;
            for (int k = 3; k >= 0; k--) {
                int c = (v >> (k * 6)) & 0x3F;
                if (c == 0x1F) { mode = DM_ASCII; break; }
                if (c >= 32 && c <= 94)
                    ds_append_char(&result, (char)c);
            }
        } else if (mode == DM_BASE256) {
            if (i >= data_len) break;
            int d1 = data[i++] & 0xFF;
            int length;
            if (d1 == 0) {
                if (i >= data_len) break;
                length = data[i++] & 0xFF;
            } else if (d1 <= 249) {
                length = d1;
            } else {
                if (i >= data_len) break;
                length = 250 * (d1 - 249) + (data[i++] & 0xFF);
            }
            for (int k = 0; k < length && i < data_len; k++) {
                int pseudo_rand = ((149 * (i + 1)) % 255) + 1;
                int val = ((data[i] & 0xFF) - pseudo_rand + 256) % 256;
                ds_append_char(&result, (char)val);
                i++;
            }
            mode = DM_ASCII;
        }
    }

    return result.data;
}

/* ================================================================== */
/*  Data Matrix Detector                                               */
/*  Finds the DM barcode in a binarized image and samples the grid.    */
/*  Simplified port of ZXing's Detector.                               */
/* ================================================================== */

static BitMatrix *dm_extract_pure_bits(const BitMatrix *image) {
    int w = image->width, h = image->height;

    /* Step 1: Find bounding box of all black pixels */
    int bbox_top = -1, bbox_bottom = -1, bbox_left = w, bbox_right = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            if (bm_get(image, x, y)) {
                if (bbox_top < 0) bbox_top = y;
                bbox_bottom = y;
                if (x < bbox_left) bbox_left = x;
                if (x > bbox_right) bbox_right = x;
            }
        }
    }
    if (bbox_top < 0) return NULL;
    if (bbox_right - bbox_left < 8 || bbox_bottom - bbox_top < 8) return NULL;

    int center_x = (bbox_left + bbox_right) / 2;
    int bbox_h = bbox_bottom - bbox_top + 1;

    /* Step 2: Find the solid left column of the L-shape */
    int search_y0 = bbox_top;
    int search_y1 = bbox_top + bbox_h * 3 / 4;
    int search_h = search_y1 - search_y0 + 1;

    int dm_left = -1;
    for (int x = bbox_left; x <= center_x; x++) {
        int bc = 0;
        for (int y = search_y0; y <= search_y1; y++)
            if (bm_get(image, x, y)) bc++;
        if (bc > search_h * 2 / 3) { dm_left = x; break; }
    }
    if (dm_left < 0) dm_left = bbox_left;

    /* Find vertical extent of solid left column (longest contiguous run) */
    int best_start = -1, best_len = 0;
    {
        int rs = -1, rl = 0;
        for (int y = bbox_top; y <= bbox_bottom; y++) {
            if (bm_get(image, dm_left, y)) {
                if (rs < 0) rs = y;
                rl++;
            } else {
                if (rl > best_len) { best_start = rs; best_len = rl; }
                rs = -1; rl = 0;
            }
        }
        if (rl > best_len) { best_start = rs; best_len = rl; }
    }
    if (best_len < 8) return NULL;

    int dm_top = best_start;
    int dm_bottom = best_start + best_len - 1;

    /* Find bottom solid row more precisely */
    int approx_h = dm_bottom - dm_top + 1;
    {
        int bb = dm_bottom, bbc = 0;
        for (int y = dm_bottom - 3; y <= dm_bottom + 3 && y < h; y++) {
            if (y < 0) continue;
            int bc = 0;
            for (int x = dm_left; x < w && x < dm_left + approx_h * 2; x++)
                if (bm_get(image, x, y)) bc++;
            if (bc > bbc) { bbc = bc; bb = y; }
        }
        dm_bottom = bb;
    }

    /* Find rightmost extent of solid bottom row */
    int dm_right = dm_left;
    for (int x = dm_left; x < w; x++) {
        if (bm_get(image, x, dm_bottom)) {
            dm_right = x;
        } else {
            if (x + 2 < w && bm_get(image, x + 1, dm_bottom)) continue;
            if (x + 3 < w && bm_get(image, x + 2, dm_bottom)) continue;
            break;
        }
    }

    int dm_w = dm_right - dm_left + 1;
    int dm_h = dm_bottom - dm_top + 1;
    if (dm_w < 8 || dm_h < 8) return NULL;

    /* Step 3: Count transitions on the alternating edges to get module count.
     *
     * Top edge (alternating clock track): count transitions left to right.
     * Right edge (alternating clock track): count transitions top to bottom.
     *
     * ZXing formula: module_count = (transitions / 2) + 1, rounded to even.
     */
    int trans_top = 0;
    {
        bool prev = bm_get(image, dm_left, dm_top);
        for (int x = dm_left + 1; x <= dm_right; x++) {
            bool cur = bm_get(image, x, dm_top);
            if (cur != prev) trans_top++;
            prev = cur;
        }
    }
    int trans_right = 0;
    {
        bool prev = bm_get(image, dm_right, dm_top);
        for (int y = dm_top + 1; y <= dm_bottom; y++) {
            bool cur = bm_get(image, dm_right, y);
            if (cur != prev) trans_right++;
            prev = cur;
        }
    }

    /* Each transition in the binarized image corresponds to a module boundary.
     * For N modules on an alternating edge, there are N-1 boundaries = N-1 transitions.
     * So module_count = transitions + 1. */
    int module_cols = trans_top + 1;
    int module_rows = trans_right + 1;
    /* DM dimensions must be even */
    if (module_cols & 1) module_cols++;
    if (module_rows & 1) module_rows++;
    if (module_cols < 8 || module_rows < 8) return NULL;

    /* Verify against known DM version */
    const DMVersion *test_ver = dm_get_version(module_rows, module_cols);
    if (!test_ver) {
        for (int dr = -2; dr <= 2; dr += 2) {
            for (int dc = -2; dc <= 2; dc += 2) {
                test_ver = dm_get_version(module_rows + dr, module_cols + dc);
                if (test_ver) {
                    module_rows += dr;
                    module_cols += dc;
                    goto dm_version_found;
                }
            }
        }
        return NULL;
    }
dm_version_found:
    ;

    /* Step 4: Sample the grid using transition-based boundaries.
     *
     * Instead of using a fixed module_w from the bounding box (which can
     * accumulate rounding error), record where each transition occurs on
     * the alternating top and right edges. Each transition marks a module
     * boundary. Sample at the midpoint between consecutive boundaries.
     *
     * This approach is similar to ZXing's GridSampler: it uses the actual
     * edge pattern to determine where each module's center is, rather than
     * assuming perfectly uniform spacing.
     */

    /* Collect column boundary positions from top edge transitions */
    int *col_bounds = (int *)TRACKED_MALLOC((module_cols + 2) * sizeof(int));
    if (!col_bounds) return NULL;
    {
        int bi = 0;
        col_bounds[bi++] = dm_left;
        bool prev = bm_get(image, dm_left, dm_top);
        for (int x = dm_left + 1; x <= dm_right && bi < module_cols; x++) {
            bool cur = bm_get(image, x, dm_top);
            if (cur != prev) {
                col_bounds[bi++] = x;
                prev = cur;
            }
        }
        /* Fill remaining with linear interpolation */
        float mod_w = (float)dm_w / module_cols;
        while (bi <= module_cols) {
            col_bounds[bi] = dm_left + (int)(bi * mod_w);
            bi++;
        }
    }

    /* Collect row boundary positions from right edge transitions */
    int *row_bounds = (int *)TRACKED_MALLOC((module_rows + 2) * sizeof(int));
    if (!row_bounds) { TRACKED_FREE(col_bounds); return NULL; }
    {
        int bi = 0;
        row_bounds[bi++] = dm_top;
        bool prev = bm_get(image, dm_right, dm_top);
        for (int y = dm_top + 1; y <= dm_bottom && bi < module_rows; y++) {
            bool cur = bm_get(image, dm_right, y);
            if (cur != prev) {
                row_bounds[bi++] = y;
                prev = cur;
            }
        }
        float mod_h = (float)dm_h / module_rows;
        while (bi <= module_rows) {
            row_bounds[bi] = dm_top + (int)(bi * mod_h);
            bi++;
        }
    }

    /* Sample each module at the center between its boundaries */
    BitMatrix *result = bm_create(module_cols, module_rows);
    if (!result) {
        TRACKED_FREE(col_bounds);
        TRACKED_FREE(row_bounds);
        return NULL;
    }

    for (int my = 0; my < module_rows; my++) {
        int y0 = row_bounds[my];
        int y1 = (my + 1 <= module_rows) ? row_bounds[my + 1] : dm_bottom + 1;
        int py = (y0 + y1) / 2;
        if (py >= h) py = h - 1;
        if (py < 0) py = 0;

        for (int mx = 0; mx < module_cols; mx++) {
            int x0 = col_bounds[mx];
            int x1 = (mx + 1 <= module_cols) ? col_bounds[mx + 1] : dm_right + 1;
            int px = (x0 + x1) / 2;
            if (px >= w) px = w - 1;
            if (px < 0) px = 0;

            if (bm_get(image, px, py))
                bm_set(result, mx, my);
        }
    }

    TRACKED_FREE(col_bounds);
    TRACKED_FREE(row_bounds);
    return result;
}

/* ================================================================== */
/*  Main Data Matrix decode function                                   */
/* ================================================================== */

static DecodeResult *dm_decode_bits(const BitMatrix *bits);

DecodeResult *decode_datamatrix(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)hints;

    /* Try pure bits extraction first (finds DM within the image) */
    BitMatrix *pure = dm_extract_pure_bits(matrix);
    if (pure) {
        DecodeResult *r = dm_decode_bits(pure);
        bm_free(pure);
        if (r) return r;
    }

    /* Fall back to trying the matrix directly */
    return dm_decode_bits(matrix);
}

static DecodeResult *dm_decode_bits(const BitMatrix *bits) {
    int w = bits->width, h = bits->height;

    /* Try to determine version from matrix dimensions */
    const DMVersion *ver = dm_get_version(h, w);
    if (!ver) {
        /* Try common sizes close to actual dimensions */
        for (int dh = -2; dh <= 2; dh++) {
            for (int dw = -2; dw <= 2; dw++) {
                ver = dm_get_version(h + dh, w + dw);
                if (ver) goto found;
            }
        }
        return NULL;
    }
found:
    ;

    /* Extract data region (remove finder/alignment lines) */
    BitMatrix *mapped = dm_extract_data_bits(bits, ver);
    if (!mapped) return NULL;

    int mapped_rows = mapped->height;
    int mapped_cols = mapped->width;
    int total_cw = ver->data_cw + ver->ec_cw;

    /* Read codewords */
    int cw_len;
    uint8_t *codewords = dm_read_codewords(mapped, mapped_rows, mapped_cols, total_cw, &cw_len);
    bm_free(mapped);
    if (!codewords) return NULL;

    /* Error correction */
    int num_blocks = (ver->data_cw + ver->rs_block_data - 1) / ver->rs_block_data;
    if (num_blocks < 1) num_blocks = 1;
    GaloisField *gf = gf_data_matrix();

    /* Simple single-block RS for small versions */
    if (num_blocks == 1) {
        int *cw_ints = (int *)TRACKED_MALLOC(total_cw * sizeof(int));
        if (cw_ints) {
            for (int i = 0; i < total_cw && i < cw_len; i++)
                cw_ints[i] = codewords[i] & 0xFF;
            /* Honor RS failure: Java's Decoder throws ChecksumException on an
             * uncorrectable block, yielding NotFound. Ignoring it lets a
             * misdetected grid (e.g. an Aztec symbol) decode to garbage, a
             * false positive Java never produces. */
            int rs = rs_decode(gf, cw_ints, total_cw, ver->ec_cw);
            for (int i = 0; i < ver->data_cw && i < cw_len; i++)
                codewords[i] = (uint8_t)cw_ints[i];
            TRACKED_FREE(cw_ints);
            if (rs != 0) { TRACKED_FREE(codewords); return NULL; }
        }
    } else {
        /* Multi-block: de-interleave, correct, re-interleave */
        int block_data = ver->rs_block_data;
        int block_ec = ver->rs_block_ec;
        int block_total = block_data + block_ec;

        for (int b = 0; b < num_blocks; b++) {
            int *block = (int *)TRACKED_MALLOC(block_total * sizeof(int));
            if (!block) continue;

            for (int i = 0; i < block_data; i++) {
                int src = b + i * num_blocks;
                block[i] = (src < cw_len) ? (codewords[src] & 0xFF) : 0;
            }
            for (int i = 0; i < block_ec; i++) {
                int src = ver->data_cw + b + i * num_blocks;
                block[block_data + i] = (src < cw_len) ? (codewords[src] & 0xFF) : 0;
            }

            rs_decode(gf, block, block_total, block_ec);

            for (int i = 0; i < block_data; i++) {
                int dst = b + i * num_blocks;
                if (dst < cw_len) codewords[dst] = (uint8_t)block[i];
            }
            TRACKED_FREE(block);
        }
    }

    /* Decode data codewords */
    char *text = dm_decode_data(codewords, ver->data_cw < cw_len ? ver->data_cw : cw_len);
    TRACKED_FREE(codewords);

    if (!text || text[0] == '\0') {
        TRACKED_FREE(text);
        return NULL;
    }

    DecodeResult *result = result_create(FORMAT_DATA_MATRIX, text);
    TRACKED_FREE(text);
    return result;
}
