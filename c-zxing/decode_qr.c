/*
 * QR Code decoder.
 * Ported from ZXing 3.5.2 Java source:
 *   - QRCodeReader, FinderPatternFinder, Detector
 *   - AlignmentPatternFinder, PerspectiveTransform, DefaultGridSampler
 *   - Decoder, BitMatrixParser, Version, FormatInformation
 *   - DataMask, DataBlock, DecodedBitStreamParser
 */
#include "zxing.h"

/* ================================================================== */
/*  Forward declarations                                               */
/* ================================================================== */

/* ── Version tables ─────────────────────────────────────────────────── */

typedef struct {
    int count;       /* number of blocks */
    int data_cw;     /* data codewords per block */
} ECBlockInfo;

typedef struct {
    int ec_cw_per_block;  /* EC codewords per block */
    int num_groups;
    ECBlockInfo groups[2];
} ECBlocks;

typedef struct {
    int version_number;
    int alignment_pattern_centers[7];
    int num_alignment;
    int total_codewords;
    ECBlocks ec_blocks[4];  /* L=0, M=1, Q=2, H=3 */
    int dimension;          /* 4*version + 17 */
} QRVersion;

/* Error correction levels */
#define EC_L 0
#define EC_M 1
#define EC_Q 2
#define EC_H 3

/* ── Version table (all 40 versions) ────────────────────────────────── */

/*
 * Version table: 40 QR Code versions.
 * ECBlocks: {ec_cw_per_block, num_groups, {{count, data_cw}, {count, data_cw}}}
 *   num_groups = 1 if there's only one ECB block type, 2 if two.
 *   count = number of blocks of that type.
 *   data_cw = data codewords per block in that group.
 *
 * ec_blocks[0]=L, [1]=M, [2]=Q, [3]=H
 */
static const QRVersion QR_VERSIONS[] = {
    /* Version 1: 21x21 */
    {1, {0}, 0, 26,
     {{7,  1, {{1,19}}},          {10, 1, {{1,16}}},          {13, 1, {{1,13}}},           {17, 1, {{1,9}}}}, 21},
    /* Version 2: 25x25 */
    {2, {6,18}, 2, 44,
     {{10, 1, {{1,34}}},          {16, 1, {{1,28}}},          {22, 1, {{1,22}}},           {28, 1, {{1,16}}}}, 25},
    /* Version 3: 29x29 */
    {3, {6,22}, 2, 70,
     {{15, 1, {{1,55}}},          {26, 1, {{1,44}}},          {18, 1, {{2,17}}},           {22, 1, {{2,13}}}}, 29},
    /* Version 4: 33x33 */
    {4, {6,26}, 2, 100,
     {{20, 1, {{1,80}}},          {18, 1, {{2,32}}},          {26, 1, {{2,24}}},           {16, 1, {{4,9}}}}, 33},
    /* Version 5: 37x37 */
    {5, {6,30}, 2, 134,
     {{26, 1, {{1,108}}},         {24, 1, {{2,43}}},          {18, 2, {{2,15},{2,16}}},    {22, 2, {{2,11},{2,12}}}}, 37},
    /* Version 6: 41x41 */
    {6, {6,34}, 2, 172,
     {{18, 1, {{2,68}}},          {16, 1, {{4,27}}},          {24, 1, {{4,19}}},           {28, 1, {{4,15}}}}, 41},
    /* Version 7: 45x45 */
    {7, {6,22,38}, 3, 196,
     {{20, 1, {{2,78}}},          {18, 1, {{4,31}}},          {18, 2, {{2,14},{4,15}}},    {26, 2, {{4,13},{1,14}}}}, 45},
    /* Version 8: 49x49 */
    {8, {6,24,42}, 3, 242,
     {{24, 1, {{2,97}}},          {22, 2, {{2,38},{2,39}}},   {22, 2, {{4,18},{2,19}}},    {26, 2, {{4,14},{2,15}}}}, 49},
    /* Version 9: 53x53 */
    {9, {6,26,46}, 3, 292,
     {{30, 1, {{2,116}}},         {22, 2, {{3,36},{2,37}}},   {20, 2, {{4,16},{4,17}}},    {24, 2, {{4,12},{4,13}}}}, 53},
    /* Version 10: 57x57 */
    {10, {6,28,50}, 3, 346,
     {{18, 2, {{2,68},{2,69}}},   {26, 2, {{4,43},{1,44}}},   {24, 2, {{6,19},{2,20}}},    {28, 2, {{6,15},{2,16}}}}, 57},
    /* Version 11: 61x61 */
    {11, {6,30,54}, 3, 404,
     {{20, 1, {{4,81}}},          {30, 2, {{1,50},{4,51}}},   {28, 2, {{4,22},{4,23}}},    {24, 2, {{3,12},{8,13}}}}, 61},
    /* Version 12: 65x65 */
    {12, {6,32,58}, 3, 466,
     {{24, 2, {{2,92},{2,93}}},   {22, 2, {{6,36},{2,37}}},   {26, 2, {{4,20},{6,21}}},    {28, 2, {{7,14},{4,15}}}}, 65},
    /* Version 13: 69x69 */
    {13, {6,34,62}, 3, 532,
     {{26, 1, {{4,107}}},         {22, 2, {{8,37},{1,38}}},   {24, 2, {{8,20},{4,21}}},    {22, 2, {{12,11},{4,12}}}}, 69},
    /* Version 14: 73x73 */
    {14, {6,26,46,66}, 4, 581,
     {{30, 2, {{3,115},{1,116}}}, {24, 2, {{4,40},{5,41}}},   {20, 2, {{11,16},{5,17}}},   {24, 2, {{11,12},{5,13}}}}, 73},
    /* Version 15: 77x77 */
    {15, {6,26,48,70}, 4, 655,
     {{22, 2, {{5,87},{1,88}}},   {24, 2, {{5,41},{5,42}}},   {30, 2, {{5,24},{7,25}}},    {24, 2, {{11,12},{7,13}}}}, 77},
    /* Version 16: 81x81 */
    {16, {6,26,50,74}, 4, 733,
     {{24, 2, {{5,98},{1,99}}},   {28, 2, {{7,45},{3,46}}},   {24, 2, {{15,19},{2,20}}},   {30, 2, {{3,15},{13,16}}}}, 81},
    /* Version 17: 85x85 */
    {17, {6,30,54,78}, 4, 815,
     {{28, 2, {{1,107},{5,108}}}, {28, 2, {{10,46},{1,47}}},  {28, 2, {{1,22},{15,23}}},   {28, 2, {{2,14},{17,15}}}}, 85},
    /* Version 18: 89x89 */
    {18, {6,30,56,82}, 4, 901,
     {{30, 2, {{5,120},{1,121}}}, {26, 2, {{9,43},{4,44}}},   {28, 2, {{17,22},{1,23}}},   {28, 2, {{2,14},{19,15}}}}, 89},
    /* Version 19: 93x93 */
    {19, {6,30,58,86}, 4, 991,
     {{28, 2, {{3,113},{4,114}}}, {26, 2, {{3,44},{11,45}}},  {26, 2, {{17,21},{4,22}}},   {26, 2, {{9,13},{16,14}}}}, 93},
    /* Version 20: 97x97 */
    {20, {6,34,62,90}, 4, 1085,
     {{28, 2, {{3,107},{5,108}}}, {26, 2, {{3,41},{13,42}}},  {30, 2, {{15,24},{5,25}}},   {28, 2, {{15,15},{10,16}}}}, 97},
    /* Version 21: 101x101 */
    {21, {6,28,50,72,94}, 5, 1156,
     {{28, 2, {{4,116},{4,117}}}, {26, 1, {{17,42}}},         {28, 2, {{17,22},{6,23}}},   {30, 2, {{19,16},{6,17}}}}, 101},
    /* Version 22: 105x105 */
    {22, {6,26,50,74,98}, 5, 1258,
     {{28, 2, {{2,111},{7,112}}}, {28, 1, {{17,46}}},         {30, 2, {{7,24},{16,25}}},   {24, 1, {{34,13}}}}, 105},
    /* Version 23: 109x109 */
    {23, {6,30,54,78,102}, 5, 1364,
     {{30, 2, {{4,121},{5,122}}}, {28, 2, {{4,47},{14,48}}},  {30, 2, {{11,24},{14,25}}},  {30, 2, {{16,15},{14,16}}}}, 109},
    /* Version 24: 113x113 */
    {24, {6,28,54,80,106}, 5, 1474,
     {{30, 2, {{6,117},{4,118}}}, {28, 2, {{6,45},{14,46}}},  {30, 2, {{11,24},{16,25}}},  {30, 2, {{30,16},{2,17}}}}, 113},
    /* Version 25: 117x117 */
    {25, {6,32,58,84,110}, 5, 1588,
     {{26, 2, {{8,106},{4,107}}}, {28, 2, {{8,47},{13,48}}},  {30, 2, {{7,24},{22,25}}},   {30, 2, {{22,15},{13,16}}}}, 117},
    /* Version 26: 121x121 */
    {26, {6,30,58,86,114}, 5, 1706,
     {{28, 2, {{10,114},{2,115}}},{28, 2, {{19,46},{4,47}}},  {28, 2, {{28,22},{6,23}}},   {30, 2, {{33,16},{4,17}}}}, 121},
    /* Version 27: 125x125 */
    {27, {6,34,62,90,118}, 5, 1828,
     {{30, 2, {{8,122},{4,123}}}, {28, 2, {{22,45},{3,46}}},  {30, 2, {{8,23},{26,24}}},   {30, 2, {{12,15},{28,16}}}}, 125},
    /* Version 28: 129x129 */
    {28, {6,26,50,74,98,122}, 6, 1921,
     {{30, 2, {{3,117},{10,118}}},{28, 2, {{3,45},{23,46}}},  {30, 2, {{4,24},{31,25}}},   {30, 2, {{11,15},{31,16}}}}, 129},
    /* Version 29: 133x133 */
    {29, {6,30,54,78,102,126}, 6, 2051,
     {{30, 2, {{7,116},{7,117}}}, {28, 2, {{21,45},{7,46}}},  {30, 2, {{1,23},{37,24}}},   {30, 2, {{19,15},{26,16}}}}, 133},
    /* Version 30: 137x137 */
    {30, {6,26,52,78,104,130}, 6, 2185,
     {{30, 2, {{5,115},{10,116}}},{28, 2, {{19,47},{10,48}}}, {30, 2, {{15,24},{25,25}}},  {30, 2, {{23,15},{25,16}}}}, 137},
    /* Version 31: 141x141 */
    {31, {6,30,56,82,108,134}, 6, 2323,
     {{30, 2, {{13,115},{3,116}}},{28, 2, {{2,46},{29,47}}},  {30, 2, {{42,24},{1,25}}},   {30, 2, {{23,15},{28,16}}}}, 141},
    /* Version 32: 145x145 */
    {32, {6,34,60,86,112,138}, 6, 2465,
     {{30, 1, {{17,115}}},        {28, 2, {{10,46},{23,47}}}, {30, 2, {{10,24},{35,25}}},  {30, 2, {{19,15},{35,16}}}}, 145},
    /* Version 33: 149x149 */
    {33, {6,30,58,86,114,142}, 6, 2611,
     {{30, 2, {{17,115},{1,116}}},{28, 2, {{14,46},{21,47}}}, {30, 2, {{29,24},{19,25}}},  {30, 2, {{11,15},{46,16}}}}, 149},
    /* Version 34: 153x153 */
    {34, {6,34,62,90,118,146}, 6, 2761,
     {{30, 2, {{13,115},{6,116}}},{28, 2, {{14,46},{23,47}}}, {30, 2, {{44,24},{7,25}}},   {30, 2, {{59,16},{1,17}}}}, 153},
    /* Version 35: 157x157 */
    {35, {6,30,54,78,102,126,150}, 7, 2876,
     {{30, 2, {{12,121},{7,122}}},{28, 2, {{12,47},{26,48}}}, {30, 2, {{39,24},{14,25}}},  {30, 2, {{22,15},{41,16}}}}, 157},
    /* Version 36: 161x161 */
    {36, {6,24,50,76,102,128,154}, 7, 3034,
     {{30, 2, {{6,121},{14,122}}},{28, 2, {{6,47},{34,48}}},  {30, 2, {{46,24},{10,25}}},  {30, 2, {{2,15},{64,16}}}}, 161},
    /* Version 37: 165x165 */
    {37, {6,28,54,80,106,132,158}, 7, 3196,
     {{30, 2, {{17,122},{4,123}}},{28, 2, {{29,46},{14,47}}}, {30, 2, {{49,24},{10,25}}},  {30, 2, {{24,15},{46,16}}}}, 165},
    /* Version 38: 169x169 */
    {38, {6,32,58,84,110,136,162}, 7, 3362,
     {{30, 2, {{4,122},{18,123}}},{28, 2, {{13,46},{32,47}}}, {30, 2, {{48,24},{14,25}}},  {30, 2, {{42,15},{32,16}}}}, 169},
    /* Version 39: 173x173 */
    {39, {6,26,54,82,110,138,166}, 7, 3532,
     {{30, 2, {{20,117},{4,118}}},{28, 2, {{40,47},{7,48}}},  {30, 2, {{43,24},{22,25}}},  {30, 2, {{10,15},{67,16}}}}, 173},
    /* Version 40: 177x177 */
    {40, {6,30,58,86,114,142,170}, 7, 3706,
     {{30, 2, {{19,118},{6,119}}},{28, 2, {{18,47},{31,48}}}, {30, 2, {{34,24},{34,25}}},  {30, 2, {{20,15},{61,16}}}}, 177},
};

static const QRVersion *qr_get_version(int version_number) {
    if (version_number < 1 || version_number > 40) return NULL;
    return &QR_VERSIONS[version_number - 1];
}

/* ── Format Information ─────────────────────────────────────────────── */

/* 32 format info decode entries: each is {bits_masked, ec_level, data_mask} */
typedef struct {
    int bits;
    int ec_level;
    int data_mask;
} FormatInfo;

static const FormatInfo FORMAT_INFO_DECODE_LOOKUP[] = {
    {0x5412, EC_M, 0}, {0x5125, EC_M, 1}, {0x5E7C, EC_M, 2}, {0x5B4B, EC_M, 3},
    {0x45F9, EC_M, 4}, {0x40CE, EC_M, 5}, {0x4F97, EC_M, 6}, {0x4AA0, EC_M, 7},
    {0x77C4, EC_L, 0}, {0x72F3, EC_L, 1}, {0x7DAA, EC_L, 2}, {0x789D, EC_L, 3},
    {0x662F, EC_L, 4}, {0x6318, EC_L, 5}, {0x6C41, EC_L, 6}, {0x6976, EC_L, 7},
    {0x1689, EC_H, 0}, {0x13BE, EC_H, 1}, {0x1CE7, EC_H, 2}, {0x19D0, EC_H, 3},
    {0x0762, EC_H, 4}, {0x0255, EC_H, 5}, {0x0D0C, EC_H, 6}, {0x083B, EC_H, 7},
    {0x355F, EC_Q, 0}, {0x3068, EC_Q, 1}, {0x3F31, EC_Q, 2}, {0x3A06, EC_Q, 3},
    {0x24B4, EC_Q, 4}, {0x2183, EC_Q, 5}, {0x2EDA, EC_Q, 6}, {0x2BED, EC_Q, 7},
};

static int popcount32(uint32_t v) {
    v = v - ((v >> 1) & 0x55555555);
    v = (v & 0x33333333) + ((v >> 2) & 0x33333333);
    return (((v + (v >> 4)) & 0x0F0F0F0F) * 0x01010101) >> 24;
}

static bool decode_format_info(int raw_info1, int raw_info2, int *ec_level, int *data_mask) {
    int best_diff = 32;
    int best_format = -1;

    for (int i = 0; i < 32; i++) {
        int target = FORMAT_INFO_DECODE_LOOKUP[i].bits;
        if (target == raw_info1 || target == raw_info2) {
            *ec_level = FORMAT_INFO_DECODE_LOOKUP[i].ec_level;
            *data_mask = FORMAT_INFO_DECODE_LOOKUP[i].data_mask;
            return true;
        }
        int diff1 = popcount32((uint32_t)(raw_info1 ^ target));
        if (diff1 < best_diff) { best_diff = diff1; best_format = i; }
        if (raw_info1 != raw_info2) {
            int diff2 = popcount32((uint32_t)(raw_info2 ^ target));
            if (diff2 < best_diff) { best_diff = diff2; best_format = i; }
        }
    }
    if (best_diff <= 3 && best_format >= 0) {
        *ec_level = FORMAT_INFO_DECODE_LOOKUP[best_format].ec_level;
        *data_mask = FORMAT_INFO_DECODE_LOOKUP[best_format].data_mask;
        return true;
    }
    return false;
}

/* ── Version Information (for versions >= 7) ───────────────────────── */

static const int VERSION_DECODE_INFO[] = {
    0x07C94, 0x085BC, 0x09A99, 0x0A4D3, 0x0BBF6, 0x0C762, 0x0D847, 0x0E60D,
    0x0F928, 0x10B78, 0x1145D, 0x12A17, 0x13532, 0x149A6, 0x15683, 0x168C9,
    0x177EC, 0x18EC4, 0x191E1, 0x1AFAB, 0x1B08E, 0x1CC1A, 0x1D33F, 0x1ED75,
    0x1F250, 0x209D5, 0x216F0, 0x228BA, 0x2379F, 0x24B0B, 0x2542E, 0x26A64,
    0x27541, 0x28C69,
};

static int decode_version_info(int version_bits) {
    int best_diff = 32;
    int best_version = -1;
    for (int i = 0; i < 34; i++) {
        int target = VERSION_DECODE_INFO[i];
        if (target == version_bits) return i + 7;
        int diff = popcount32((uint32_t)(version_bits ^ target));
        if (diff < best_diff) { best_diff = diff; best_version = i + 7; }
    }
    return (best_diff <= 3) ? best_version : -1;
}

/* ── Data Masks ─────────────────────────────────────────────────────── */

static bool data_mask(int reference, int x, int y) {
    switch (reference) {
        case 0: return ((y + x) & 1) == 0;
        case 1: return (y & 1) == 0;
        case 2: return x % 3 == 0;
        case 3: return (y + x) % 3 == 0;
        case 4: return ((y / 2 + x / 3) & 1) == 0;
        case 5: return ((y * x) % 2 + (y * x) % 3) == 0;
        case 6: return (((y * x) % 2 + (y * x) % 3) & 1) == 0;
        case 7: return (((y + x) % 2 + (y * x) % 3) & 1) == 0;
        default: return false;
    }
}

/* ── Finder Pattern Finding ─────────────────────────────────────────── */

typedef struct {
    float x, y;
    float estimated_module_size;
    int count;
} FinderPattern;

#define MAX_FINDER_PATTERNS 128

typedef struct {
    FinderPattern patterns[MAX_FINDER_PATTERNS];
    int count;
} FinderPatternList;

static bool found_pattern_cross_check(const int *state_count) {
    int total = 0;
    for (int i = 0; i < 5; i++) {
        if (state_count[i] == 0) return false;
        total += state_count[i];
    }
    if (total < 7) return false;

    float module_size = total / 7.0f;
    float max_variance = module_size / 2.0f;
    return fabsf(module_size - state_count[0]) < max_variance &&
           fabsf(module_size - state_count[1]) < max_variance &&
           fabsf(3.0f * module_size - state_count[2]) < 3.0f * max_variance &&
           fabsf(module_size - state_count[3]) < max_variance &&
           fabsf(module_size - state_count[4]) < max_variance;
}

static float center_from_end(const int *state_count, int end) {
    return (float)(end - state_count[4] - state_count[3]) - state_count[2] / 2.0f;
}

static float cross_check_vertical(const BitMatrix *image, int start_row, int center_col,
                                    int max_count, int original_total) {
    int max_rows = image->height;
    int state_count[5] = {0};

    /* Scan up from start_row */
    int row = start_row;
    while (row >= 0 && bm_get(image, center_col, row)) { state_count[2]++; row--; }
    if (row < 0) return -1.0f;
    while (row >= 0 && !bm_get(image, center_col, row) && state_count[1] <= max_count) { state_count[1]++; row--; }
    if (row < 0 || state_count[1] > max_count) return -1.0f;
    while (row >= 0 && bm_get(image, center_col, row) && state_count[0] <= max_count) { state_count[0]++; row--; }
    if (state_count[0] > max_count) return -1.0f;

    /* Scan down from start_row+1 */
    row = start_row + 1;
    while (row < max_rows && bm_get(image, center_col, row)) { state_count[2]++; row++; }
    if (row >= max_rows) return -1.0f;
    while (row < max_rows && !bm_get(image, center_col, row) && state_count[3] <= max_count) { state_count[3]++; row++; }
    if (row >= max_rows || state_count[3] > max_count) return -1.0f;
    while (row < max_rows && bm_get(image, center_col, row) && state_count[4] <= max_count) { state_count[4]++; row++; }
    if (state_count[4] > max_count) return -1.0f;

    int total = state_count[0] + state_count[1] + state_count[2] + state_count[3] + state_count[4];
    if (5 * abs(total - original_total) >= 2 * original_total) return -1.0f;

    return found_pattern_cross_check(state_count) ? center_from_end(state_count, row) : -1.0f;
}

static float cross_check_horizontal(const BitMatrix *image, int center_row, int start_col,
                                      int max_count, int original_total) {
    int max_cols = image->width;
    int state_count[5] = {0};

    int col = start_col;
    while (col >= 0 && bm_get(image, col, center_row)) { state_count[2]++; col--; }
    if (col < 0) return -1.0f;
    while (col >= 0 && !bm_get(image, col, center_row) && state_count[1] <= max_count) { state_count[1]++; col--; }
    if (col < 0 || state_count[1] > max_count) return -1.0f;
    while (col >= 0 && bm_get(image, col, center_row) && state_count[0] <= max_count) { state_count[0]++; col--; }
    if (state_count[0] > max_count) return -1.0f;

    col = start_col + 1;
    while (col < max_cols && bm_get(image, col, center_row)) { state_count[2]++; col++; }
    if (col >= max_cols) return -1.0f;
    while (col < max_cols && !bm_get(image, col, center_row) && state_count[3] <= max_count) { state_count[3]++; col++; }
    if (col >= max_cols || state_count[3] > max_count) return -1.0f;
    while (col < max_cols && bm_get(image, col, center_row) && state_count[4] <= max_count) { state_count[4]++; col++; }
    if (state_count[4] > max_count) return -1.0f;

    int total = state_count[0] + state_count[1] + state_count[2] + state_count[3] + state_count[4];
    if (5 * abs(total - original_total) >= 2 * original_total) return -1.0f;

    return found_pattern_cross_check(state_count) ? center_from_end(state_count, col) : -1.0f;
}

static bool handle_possible_center(FinderPatternList *list, const int *state_count,
                                    const BitMatrix *image, int i, int j) {
    int total = state_count[0] + state_count[1] + state_count[2] + state_count[3] + state_count[4];
    float centerJ = center_from_end(state_count, j);
    float centerI = cross_check_vertical(image, i, (int)centerJ, state_count[2], total);
    if (centerI < 0) return false;

    centerJ = cross_check_horizontal(image, (int)centerI, (int)centerJ, state_count[2], total);
    if (centerJ < 0) return false;

    float module_size = (float)total / 7.0f;

    /* Check if this is close to an existing pattern */
    for (int k = 0; k < list->count; k++) {
        FinderPattern *fp = &list->patterns[k];
        if (fabsf(fp->y - centerI) < 10.0f && fabsf(fp->x - centerJ) < 10.0f &&
            fabsf(module_size - fp->estimated_module_size) < 1.0f) {
            /* Combine */
            fp->x = (fp->x * fp->count + centerJ) / (fp->count + 1);
            fp->y = (fp->y * fp->count + centerI) / (fp->count + 1);
            fp->estimated_module_size = (fp->estimated_module_size * fp->count + module_size) / (fp->count + 1);
            fp->count++;
            return true;
        }
    }

    /* Add new pattern */
    if (list->count < MAX_FINDER_PATTERNS) {
        FinderPattern *fp = &list->patterns[list->count++];
        fp->x = centerJ;
        fp->y = centerI;
        fp->estimated_module_size = module_size;
        fp->count = 1;
        return true;
    }
    return false;
}

static int finder_pattern_compare(const void *a, const void *b) {
    const FinderPattern *fa = (const FinderPattern *)a;
    const FinderPattern *fb = (const FinderPattern *)b;
    /* Sort by module size, then by count (descending) */
    if (fa->estimated_module_size < fb->estimated_module_size) return -1;
    if (fa->estimated_module_size > fb->estimated_module_size) return 1;
    if (fa->count > fb->count) return -1;
    if (fa->count < fb->count) return 1;
    return 0;
}

static float distance_fp(const FinderPattern *a, const FinderPattern *b) {
    float dx = a->x - b->x;
    float dy = a->y - b->y;
    return sqrtf(dx * dx + dy * dy);
}

/* Run the finder-pattern cross-scan over the whole image, accumulating
 * candidate centers into `list`. Shared by the single-QR selector
 * (find_finder_patterns) and the multi-QR collector. */
static void scan_finder_patterns(const BitMatrix *image, FinderPatternList *list) {
    int height = image->height;
    int width = image->width;
    list->count = 0;

    int iSkip = (3 * height) / (4 * 97);  /* heuristic from ZXing */
    if (iSkip < 3) iSkip = 3;

    for (int i = iSkip - 1; i < height; i += iSkip) {
        int state_count[5] = {0};
        int current_state = 0;

        for (int j = 0; j < width; j++) {
            if (bm_get(image, j, i)) {
                /* Black pixel */
                if ((current_state & 1) == 1) current_state++;
                state_count[current_state]++;
            } else {
                /* White pixel */
                if ((current_state & 1) == 0) {
                    if (current_state == 4) {
                        if (found_pattern_cross_check(state_count)) {
                            handle_possible_center(list, state_count, image, i, j);
                        }
                        state_count[0] = state_count[2];
                        state_count[1] = state_count[3];
                        state_count[2] = state_count[4];
                        state_count[3] = 1;
                        state_count[4] = 0;
                        current_state = 3;
                    } else {
                        current_state++;
                        state_count[current_state]++;
                    }
                } else {
                    state_count[current_state]++;
                }
            }
        }
        if (found_pattern_cross_check(state_count)) {
            handle_possible_center(list, state_count, image, i, width);
        }
    }
}

static bool find_finder_patterns(const BitMatrix *image, FinderPattern out[3]) {
    FinderPatternList list;
    scan_finder_patterns(image, &list);

    if (list.count < 3) return false;

    /* Sort by module size and pick best 3 */
    qsort(list.patterns, list.count, sizeof(FinderPattern), finder_pattern_compare);

    /* Find the 3 patterns with the most similar module sizes */
    float best_diff = 1e30f;
    int best[3] = {0, 1, 2};

    for (int i = 0; i < list.count - 2; i++) {
        for (int j = i + 1; j < list.count - 1; j++) {
            for (int k = j + 1; k < list.count; k++) {
                float diff = fabsf(list.patterns[i].estimated_module_size - list.patterns[j].estimated_module_size) +
                             fabsf(list.patterns[j].estimated_module_size - list.patterns[k].estimated_module_size);
                if (diff < best_diff) {
                    best_diff = diff;
                    best[0] = i; best[1] = j; best[2] = k;
                }
            }
        }
    }

    FinderPattern fp[3] = {list.patterns[best[0]], list.patterns[best[1]], list.patterns[best[2]]};

    /* Order: bottom-left, top-left, top-right */
    /* 1. Find the pair with the greatest distance — that's the diagonal (bl, tr) */
    float d01 = distance_fp(&fp[0], &fp[1]);
    float d02 = distance_fp(&fp[0], &fp[2]);
    float d12 = distance_fp(&fp[1], &fp[2]);

    FinderPattern top_left, top_right, bottom_left;
    if (d12 >= d01 && d12 >= d02) {
        /* fp[0] is top-left */
        top_left = fp[0]; bottom_left = fp[1]; top_right = fp[2];
    } else if (d02 >= d01 && d02 >= d12) {
        top_left = fp[1]; bottom_left = fp[0]; top_right = fp[2];
    } else {
        top_left = fp[2]; bottom_left = fp[0]; top_right = fp[1];
    }

    /* Ensure bottom_left, top_left, top_right are counter-clockwise */
    float cross_product = (top_left.x - bottom_left.x) * (top_right.y - bottom_left.y) -
                          (top_left.y - bottom_left.y) * (top_right.x - bottom_left.x);
    if (cross_product < 0) {
        FinderPattern tmp = bottom_left;
        bottom_left = top_right;
        top_right = tmp;
    }

    out[0] = bottom_left;
    out[1] = top_left;
    out[2] = top_right;
    return true;
}

/* ── Perspective Transform ──────────────────────────────────────────── */

typedef struct {
    float a11, a12, a13;
    float a21, a22, a23;
    float a31, a32, a33;
} PerspectiveTransform;

static PerspectiveTransform pt_quad_to_quad(
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3,
    float x0p, float y0p, float x1p, float y1p, float x2p, float y2p, float x3p, float y3p);

static PerspectiveTransform pt_quad_to_square(
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) {
    float dx3 = x0 - x1 + x2 - x3;
    float dy3 = y0 - y1 + y2 - y3;

    if (fabsf(dx3) < 1e-10f && fabsf(dy3) < 1e-10f) {
        /* Affine */
        PerspectiveTransform t;
        t.a11 = x1 - x0; t.a21 = x2 - x1; t.a31 = x0;
        t.a12 = y1 - y0; t.a22 = y2 - y1; t.a32 = y0;
        t.a13 = 0; t.a23 = 0; t.a33 = 1;
        return t;
    } else {
        float dx1 = x1 - x2;
        float dx2 = x3 - x2;
        float dy1 = y1 - y2;
        float dy2 = y3 - y2;
        float denom = dx1 * dy2 - dx2 * dy1;
        float a13 = (dx3 * dy2 - dx2 * dy3) / denom;
        float a23 = (dx1 * dy3 - dx3 * dy1) / denom;

        PerspectiveTransform t;
        t.a11 = x1 - x0 + a13 * x1;
        t.a21 = x3 - x0 + a23 * x3;
        t.a31 = x0;
        t.a12 = y1 - y0 + a13 * y1;
        t.a22 = y3 - y0 + a23 * y3;
        t.a32 = y0;
        t.a13 = a13;
        t.a23 = a23;
        t.a33 = 1;
        return t;
    }
}

static PerspectiveTransform pt_square_to_quad(
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) {
    PerspectiveTransform q2s = pt_quad_to_square(x0, y0, x1, y1, x2, y2, x3, y3);
    /* Adjoint = inverse (for projective transform) */
    PerspectiveTransform t;
    t.a11 = q2s.a22 * q2s.a33 - q2s.a23 * q2s.a32;
    t.a21 = q2s.a23 * q2s.a31 - q2s.a21 * q2s.a33;
    t.a31 = q2s.a21 * q2s.a32 - q2s.a22 * q2s.a31;
    t.a12 = q2s.a13 * q2s.a32 - q2s.a12 * q2s.a33;
    t.a22 = q2s.a11 * q2s.a33 - q2s.a13 * q2s.a31;
    t.a32 = q2s.a12 * q2s.a31 - q2s.a11 * q2s.a32;
    t.a13 = q2s.a12 * q2s.a23 - q2s.a13 * q2s.a22;
    t.a23 = q2s.a13 * q2s.a21 - q2s.a11 * q2s.a23;
    t.a33 = q2s.a11 * q2s.a22 - q2s.a12 * q2s.a21;
    return t;
}

static PerspectiveTransform pt_multiply(const PerspectiveTransform *a, const PerspectiveTransform *b) {
    PerspectiveTransform t;
    t.a11 = a->a11 * b->a11 + a->a21 * b->a12 + a->a31 * b->a13;
    t.a21 = a->a11 * b->a21 + a->a21 * b->a22 + a->a31 * b->a23;
    t.a31 = a->a11 * b->a31 + a->a21 * b->a32 + a->a31 * b->a33;
    t.a12 = a->a12 * b->a11 + a->a22 * b->a12 + a->a32 * b->a13;
    t.a22 = a->a12 * b->a21 + a->a22 * b->a22 + a->a32 * b->a23;
    t.a32 = a->a12 * b->a31 + a->a22 * b->a32 + a->a32 * b->a33;
    t.a13 = a->a13 * b->a11 + a->a23 * b->a12 + a->a33 * b->a13;
    t.a23 = a->a13 * b->a21 + a->a23 * b->a22 + a->a33 * b->a23;
    t.a33 = a->a13 * b->a31 + a->a23 * b->a32 + a->a33 * b->a33;
    return t;
}

static PerspectiveTransform pt_quad_to_quad(
    float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3,
    float x0p, float y0p, float x1p, float y1p, float x2p, float y2p, float x3p, float y3p) {
    /*
     * pt_quad_to_square is actually squareToQuad (computes square->quad).
     * pt_square_to_quad is actually quadToSquare (computes quad->square via adjoint).
     * To map source_quad -> dest_quad we need:
     *   quadToSquare(source) * squareToQuad(dest) = source->square * square->dest = source->dest
     * Previously the calls were swapped, producing dest->source instead.
     */
    PerspectiveTransform q2s = pt_square_to_quad(x0, y0, x1, y1, x2, y2, x3, y3);
    PerspectiveTransform s2q = pt_quad_to_square(x0p, y0p, x1p, y1p, x2p, y2p, x3p, y3p);
    return pt_multiply(&s2q, &q2s);
}

static void pt_transform_points(const PerspectiveTransform *t, float *points, int n_points) {
    for (int i = 0; i < n_points * 2; i += 2) {
        float x = points[i];
        float y = points[i + 1];
        float denom = t->a13 * x + t->a23 * y + t->a33;
        points[i]     = (t->a11 * x + t->a21 * y + t->a31) / denom;
        points[i + 1] = (t->a12 * x + t->a22 * y + t->a32) / denom;
    }
}

/* ── Grid Sampler ───────────────────────────────────────────────────── */

static BitMatrix *sample_grid(const BitMatrix *image, int dimension,
                               PerspectiveTransform *transform) {
    if (dimension <= 0) return NULL;
    BitMatrix *bits = bm_create(dimension, dimension);
    if (!bits) return NULL;

    float *points = (float *)TRACKED_MALLOC(2 * dimension * sizeof(float));
    if (!points) { bm_free(bits); return NULL; }

    for (int y = 0; y < dimension; y++) {
        int max = 2 * dimension;
        for (int x = 0; x < dimension; x++) {
            points[x * 2] = (float)x + 0.5f;
            points[x * 2 + 1] = (float)y + 0.5f;
        }
        pt_transform_points(transform, points, dimension);
        for (int x = 0; x < max; x += 2) {
            int px = (int)points[x];
            int py = (int)points[x + 1];
            if (px >= 0 && px < image->width && py >= 0 && py < image->height) {
                if (bm_get(image, px, py))
                    bm_set(bits, x / 2, y);
            }
        }
    }

    TRACKED_FREE(points);
    return bits;
}

/* ── Alignment Pattern Finding ──────────────────────────────────────── */

/* Score a candidate alignment center at (cx, cy) by checking the
 * expected B W B W B cross pattern both horizontally and vertically.
 * Returns a quality score (lower = better), or -1 on failure. */
static float score_alignment_candidate(const BitMatrix *image, int cx, int cy, float ms) {
    int ims = (int)(ms + 0.5f);
    if (ims < 1) ims = 1;
    int w = image->width, h = image->height;

    /* The alignment pattern center pixel must be BLACK */
    if (cx < 0 || cx >= w || cy < 0 || cy >= h) return -1;
    if (!bm_get(image, cx, cy)) return -1;

    /* Check horizontal: B at center, W at +-1mod, B at +-2mod */
    int checks_ok = 0;
    int checks_total = 0;
    for (int d = ims; d <= 2 * ims; d++) {
        /* White ring at ~1 module distance */
        if (d <= (int)(1.5f * ms)) {
            if (cx - d >= 0) { checks_total++; if (!bm_get(image, cx - d, cy)) checks_ok++; }
            if (cx + d < w)  { checks_total++; if (!bm_get(image, cx + d, cy)) checks_ok++; }
            if (cy - d >= 0) { checks_total++; if (!bm_get(image, cx, cy - d)) checks_ok++; }
            if (cy + d < h)  { checks_total++; if (!bm_get(image, cx, cy + d)) checks_ok++; }
        }
        /* Black ring at ~2 module distance */
        if (d >= (int)(1.5f * ms)) {
            if (cx - d >= 0) { checks_total++; if (bm_get(image, cx - d, cy)) checks_ok++; }
            if (cx + d < w)  { checks_total++; if (bm_get(image, cx + d, cy)) checks_ok++; }
            if (cy - d >= 0) { checks_total++; if (bm_get(image, cx, cy - d)) checks_ok++; }
            if (cy + d < h)  { checks_total++; if (bm_get(image, cx, cy + d)) checks_ok++; }
        }
    }
    /* Also check the cardinal directions at exact module distances */
    for (int sign = -1; sign <= 1; sign += 2) {
        int d1 = (int)(ms + 0.5f);  /* ~1 module */
        int d2 = (int)(2.0f * ms + 0.5f);  /* ~2 modules */
        /* Horizontal */
        int hx1 = cx + sign * d1;
        int hx2 = cx + sign * d2;
        if (hx1 >= 0 && hx1 < w) { checks_total++; if (!bm_get(image, hx1, cy)) checks_ok++; }
        if (hx2 >= 0 && hx2 < w) { checks_total++; if (bm_get(image, hx2, cy)) checks_ok++; }
        /* Vertical */
        int vy1 = cy + sign * d1;
        int vy2 = cy + sign * d2;
        if (vy1 >= 0 && vy1 < h) { checks_total++; if (!bm_get(image, cx, vy1)) checks_ok++; }
        if (vy2 >= 0 && vy2 < h) { checks_total++; if (bm_get(image, cx, vy2)) checks_ok++; }
    }

    if (checks_total < 8) return -1;
    float match_rate = (float)checks_ok / (float)checks_total;
    if (match_rate < 0.6f) return -1;
    return 1.0f - match_rate;  /* lower is better */
}

static bool find_alignment_pattern(const BitMatrix *image, float module_size,
                                    int est_x, int est_y, float *out_x, float *out_y) {
    /* Search in a region around the estimated alignment position */
    int search_r = (int)(module_size * 7.0f);
    if (search_r < 5) search_r = 5;

    float best_score = 1e30f;
    int best_x = -1, best_y = -1;

    for (int dy = -search_r; dy <= search_r; dy++) {
        int cy = est_y + dy;
        if (cy < 0 || cy >= image->height) continue;
        for (int dx = -search_r; dx <= search_r; dx++) {
            int cx = est_x + dx;
            if (cx < 0 || cx >= image->width) continue;

            float s = score_alignment_candidate(image, cx, cy, module_size);
            if (s >= 0) {
                /* Weight by distance from estimate too */
                float dist = sqrtf((float)(dx * dx + dy * dy));
                float combined = s + dist / (float)(search_r * 2);
                if (combined < best_score) {
                    best_score = combined;
                    best_x = cx;
                    best_y = cy;
                }
            }
        }
    }

    if (best_x >= 0 && best_y >= 0) {
        *out_x = (float)best_x;
        *out_y = (float)best_y;
        return true;
    }

    return false;
}

/* ── QR Detector ────────────────────────────────────────────────────── */

static int compute_dimension(const FinderPattern *top_left, const FinderPattern *top_right,
                              const FinderPattern *bottom_left, float module_size) {
    float tltr_dist = distance_fp(top_left, top_right);
    float tlbl_dist = distance_fp(top_left, bottom_left);
    int dimension = (int)roundf((tltr_dist / module_size + tlbl_dist / module_size) / 2.0f) + 7;
    switch (dimension & 3) {
        case 0: dimension++; break;
        case 2: dimension--; break;
        case 3: dimension -= 2; break;
        default: break;
    }
    return dimension;
}

static BitMatrix *detect_qr(const BitMatrix *image, const FinderPattern fp[3]) {
    FinderPattern bottom_left = fp[0];
    FinderPattern top_left = fp[1];
    FinderPattern top_right = fp[2];

    float module_size = (bottom_left.estimated_module_size +
                          top_left.estimated_module_size +
                          top_right.estimated_module_size) / 3.0f;

    int dimension = compute_dimension(&top_left, &top_right, &bottom_left, module_size);
    if (dimension < 21 || dimension > 177 || ((dimension - 17) % 4) != 0) {
        return NULL;
    }

    int version_number = (dimension - 17) / 4;
    const QRVersion *version = qr_get_version(version_number);
    if (!version) return NULL;

    /* Compute bottom-right point for perspective transform */
    float br_x = top_right.x + bottom_left.x - top_left.x;
    float br_y = top_right.y + bottom_left.y - top_left.y;

    float align_x = br_x, align_y = br_y;
    bool has_alignment = false;

    /* Try to find alignment pattern for versions >= 2 */
    if (version->num_alignment >= 2) {
        int modules_between_fp = dimension - 7;
        /* Estimate bottom-right image position for alignment search */
        float corr = 1.0f - 3.0f / (float)modules_between_fp;
        int est_align_x = (int)(top_left.x + corr * (br_x - top_left.x));
        int est_align_y = (int)(top_left.y + corr * (br_y - top_left.y));

        float found_ax, found_ay;
        if (find_alignment_pattern(image, module_size,
                                    est_align_x, est_align_y,
                                    &found_ax, &found_ay)) {
            align_x = found_ax;
            align_y = found_ay;
            has_alignment = true;
        }
    }

    /* Perspective transform:
     * Map from module grid to image coordinates.
     * When alignment pattern is found, source BR = (dim-6.5, dim-6.5) (alignment center).
     * When no alignment pattern, source BR = (dim-3.5, dim-3.5) (estimated corner).
     */
    float dimm = (float)dimension - 3.5f;
    float src_br_x = has_alignment ? (dimm - 3.0f) : dimm;
    float src_br_y = has_alignment ? (dimm - 3.0f) : dimm;
    PerspectiveTransform transform = pt_quad_to_quad(
        3.5f, 3.5f,              /* top-left module */
        dimm, 3.5f,              /* top-right module */
        src_br_x, src_br_y,     /* bottom-right module */
        3.5f, dimm,              /* bottom-left module */
        top_left.x, top_left.y,
        top_right.x, top_right.y,
        align_x, align_y,
        bottom_left.x, bottom_left.y
    );

    BitMatrix *grid = sample_grid(image, dimension, &transform);
    return grid;
}

/* ── BitMatrix Parser (read format info, version, codewords) ────────── */

static bool read_format_information(const BitMatrix *bits, int *ec_level, int *data_mask) {
    int dimension = bits->width;

    /* Read format info around top-left finder pattern.
     * Matches ZXing Java's copyBit: each bit is shifted left into the accumulator,
     * so the first bit read ends up as the MSB (bit 14). */
    int format1 = 0;
    for (int i = 0; i < 6; i++)
        format1 = (format1 << 1) | (bm_get(bits, i, 8) ? 1 : 0);
    /* skip column 6 (timing pattern) */
    format1 = (format1 << 1) | (bm_get(bits, 7, 8) ? 1 : 0);
    format1 = (format1 << 1) | (bm_get(bits, 8, 8) ? 1 : 0);
    format1 = (format1 << 1) | (bm_get(bits, 8, 7) ? 1 : 0);
    /* skip row 6 (timing pattern) */
    for (int j = 5; j >= 0; j--)
        format1 = (format1 << 1) | (bm_get(bits, 8, j) ? 1 : 0);

    /* Read format info around top-right and bottom-left */
    int format2 = 0;
    for (int j = 0; j < 8; j++)
        format2 = (format2 << 1) | (bm_get(bits, dimension - 1 - j, 8) ? 1 : 0);
    for (int j = dimension - 7; j < dimension; j++)
        format2 = (format2 << 1) | (bm_get(bits, 8, j) ? 1 : 0);
    return decode_format_info(format1, format2, ec_level, data_mask);
}

static int read_version(const BitMatrix *bits) {
    int dimension = bits->width;
    int provisional_version = (dimension - 17) / 4;
    if (provisional_version <= 6) return provisional_version;

    /* Read version info bits from bottom-left (6x3 block below bottom-left finder) */
    int version_bits1 = 0;
    for (int y = 5; y >= 0; y--)
        for (int x = dimension - 9; x >= dimension - 11; x--)
            version_bits1 = (version_bits1 << 1) | (bm_get(bits, x, y) ? 1 : 0);

    int v1 = decode_version_info(version_bits1);

    /* Read version info bits from top-right */
    int version_bits2 = 0;
    for (int x = 5; x >= 0; x--)
        for (int y = dimension - 9; y >= dimension - 11; y--)
            version_bits2 = (version_bits2 << 1) | (bm_get(bits, x, y) ? 1 : 0);

    int v2 = decode_version_info(version_bits2);

    if (v1 >= 7 && v1 <= 40) return v1;
    if (v2 >= 7 && v2 <= 40) return v2;
    return provisional_version;  /* fallback */
}

/* Check if module is a function pattern (finder, timing, etc.) */
static bool is_function_module(int x, int y, int dimension, const QRVersion *version) {
    /* Finder patterns + format info (top-left, top-right, bottom-left corners) */
    if (x <= 8 && y <= 8) return true;                               /* top-left */
    if (x >= dimension - 8 && y <= 8) return true;                   /* top-right */
    if (x <= 8 && y >= dimension - 8) return true;                   /* bottom-left */

    /* Timing patterns */
    if (x == 6 || y == 6) return true;

    /* Dark module */
    if (x == 8 && y == dimension - 8) return true;

    /* Alignment patterns */
    if (version->num_alignment > 0) {
        for (int i = 0; i < version->num_alignment; i++) {
            for (int j = 0; j < version->num_alignment; j++) {
                /* Skip alignment patterns that overlap with finder patterns */
                if (i == 0 && j == 0) continue;    /* top-left */
                if (i == 0 && j == version->num_alignment - 1) continue;  /* top-right */
                if (i == version->num_alignment - 1 && j == 0) continue;  /* bottom-left */

                int ax = version->alignment_pattern_centers[j];
                int ay = version->alignment_pattern_centers[i];
                if (abs(x - ax) <= 2 && abs(y - ay) <= 2) return true;
            }
        }
    }

    /* Version info (versions >= 7) */
    if (version->version_number >= 7) {
        if (x < 6 && y >= dimension - 11) return true;  /* bottom-left version */
        if (y < 6 && x >= dimension - 11) return true;  /* top-right version */
    }

    return false;
}

static uint8_t *read_codewords(const BitMatrix *bits, const QRVersion *version,
                                int ec_level_unused, int mask_pattern, int *out_len) {
    (void)ec_level_unused;
    int dimension = bits->width;
    int total_cw = version->total_codewords;

    uint8_t *result = (uint8_t *)TRACKED_MALLOC(total_cw);
    if (!result) return NULL;
    memset(result, 0, total_cw);

    int result_offset = 0;
    int current_byte = 0;
    int bits_read = 0;

    /* Read data bits in the zigzag pattern */
    bool reading_up = true;

    for (int col = dimension - 1; col > 0; col -= 2) {
        /* Skip the vertical timing pattern column */
        if (col == 6) col = 5;

        for (int count = 0; count < dimension; count++) {
            int row = reading_up ? (dimension - 1 - count) : count;

            for (int c = 0; c < 2; c++) {
                int x = col - c;
                if (x < 0) continue;

                if (!is_function_module(x, row, dimension, version)) {
                    bool bit = bm_get(bits, x, row);
                    if (data_mask(mask_pattern, x, row))
                        bit = !bit;

                    current_byte = (current_byte << 1) | (bit ? 1 : 0);
                    bits_read++;

                    if (bits_read == 8) {
                        if (result_offset < total_cw)
                            result[result_offset++] = (uint8_t)current_byte;
                        current_byte = 0;
                        bits_read = 0;
                    }
                }
            }
        }
        reading_up = !reading_up;
    }

    *out_len = result_offset;
    return result;
}

/* ── Data Block interleaving ────────────────────────────────────────── */

typedef struct {
    uint8_t *data;
    int data_len;
    int ec_len;
} DataBlock;

static DataBlock *get_data_blocks(const uint8_t *raw_codewords, int cw_len,
                                   const QRVersion *version, int ec_level, int *out_num_blocks) {
    const ECBlocks *ec = &version->ec_blocks[ec_level];
    int total_blocks = 0;
    for (int g = 0; g < ec->num_groups; g++)
        total_blocks += ec->groups[g].count;

    DataBlock *blocks = (DataBlock *)TRACKED_CALLOC(total_blocks, sizeof(DataBlock));
    if (!blocks) return NULL;

    int block_idx = 0;
    for (int g = 0; g < ec->num_groups; g++) {
        for (int i = 0; i < ec->groups[g].count; i++) {
            int data_cw = ec->groups[g].data_cw;
            int total = data_cw + ec->ec_cw_per_block;
            blocks[block_idx].data = (uint8_t *)TRACKED_MALLOC(total);
            if (!blocks[block_idx].data) {
                for (int j = 0; j < block_idx; j++) TRACKED_FREE(blocks[j].data);
                TRACKED_FREE(blocks);
                return NULL;
            }
            memset(blocks[block_idx].data, 0, total);
            blocks[block_idx].data_len = data_cw;
            blocks[block_idx].ec_len = ec->ec_cw_per_block;
            block_idx++;
        }
    }

    /* De-interleave: data codewords are interleaved by block */
    /* First, fill data codewords */
    int shortest_data = blocks[0].data_len;
    int raw_idx = 0;

    /* Fill shorter blocks first */
    for (int i = 0; i < shortest_data; i++) {
        for (int b = 0; b < total_blocks; b++) {
            if (raw_idx < cw_len)
                blocks[b].data[i] = raw_codewords[raw_idx++];
        }
    }

    /* Fill longer blocks (some have one more data codeword) */
    for (int b = 0; b < total_blocks; b++) {
        if (blocks[b].data_len > shortest_data) {
            if (raw_idx < cw_len)
                blocks[b].data[shortest_data] = raw_codewords[raw_idx++];
        }
    }

    /* Fill error correction codewords */
    for (int i = 0; i < ec->ec_cw_per_block; i++) {
        for (int b = 0; b < total_blocks; b++) {
            if (raw_idx < cw_len)
                blocks[b].data[blocks[b].data_len + i] = raw_codewords[raw_idx++];
        }
    }

    *out_num_blocks = total_blocks;
    return blocks;
}

/* ── Decoded Bit Stream Parser ──────────────────────────────────────── */

#define MODE_TERMINATOR     0
#define MODE_NUMERIC        1
#define MODE_ALPHANUMERIC   2
#define MODE_STRUCTURED_APPEND 3
#define MODE_BYTE           4
#define MODE_FNC1_FIRST     5
#define MODE_ECI            7
#define MODE_KANJI          8
#define MODE_FNC1_SECOND    9
#define MODE_HANZI          13

static const char ALPHANUMERIC_CHARS[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";

static int char_count_bits(int mode, int version) {
    /* Character count indicator bit lengths by version range:
     * [0]=versions 1-9, [1]=versions 10-26, [2]=versions 27-40 */
    static const int NUMERIC_BITS[3]      = {10, 12, 14};
    static const int ALPHANUMERIC_BITS[3] = {9, 11, 13};
    static const int BYTE_BITS[3]         = {8, 16, 16};
    static const int KANJI_BITS[3]        = {8, 10, 12};

    int idx;
    if (version <= 9) idx = 0;
    else if (version <= 26) idx = 1;
    else idx = 2;

    switch (mode) {
        case MODE_NUMERIC:       return NUMERIC_BITS[idx];
        case MODE_ALPHANUMERIC:  return ALPHANUMERIC_BITS[idx];
        case MODE_BYTE:          return BYTE_BITS[idx];
        case MODE_KANJI:         return KANJI_BITS[idx];
        default:                 return BYTE_BITS[idx];
    }
}

/* Read bits from byte array, bit by bit */
typedef struct {
    const uint8_t *bytes;
    int total_bits;
    int bit_pointer;
} BitSource;

static int bs_read(BitSource *bs, int num_bits) {
    if (bs->bit_pointer + num_bits > bs->total_bits) return -1;
    int result = 0;
    for (int i = 0; i < num_bits; i++) {
        int byte_idx = bs->bit_pointer >> 3;
        int bit_idx = 7 - (bs->bit_pointer & 7);
        if ((bs->bytes[byte_idx] >> bit_idx) & 1)
            result |= 1 << (num_bits - 1 - i);
        bs->bit_pointer++;
    }
    return result;
}

static int bs_available(const BitSource *bs) {
    return bs->total_bits - bs->bit_pointer;
}

static char *decode_data_codewords(const uint8_t *data_bytes, int data_len, int version) {
    /* Build a buffer for the decoded text */
    int buf_cap = data_len * 2 + 256;
    char *buf = (char *)TRACKED_MALLOC(buf_cap);
    if (!buf) return NULL;
    int buf_len = 0;

    BitSource bs;
    bs.bytes = data_bytes;
    bs.total_bits = data_len * 8;
    bs.bit_pointer = 0;

    while (bs_available(&bs) >= 4) {
        int mode = bs_read(&bs, 4);
        if (mode < 0) break;

        if (mode == MODE_TERMINATOR) break;

        if (mode == MODE_FNC1_FIRST || mode == MODE_FNC1_SECOND) {
            /* Skip FNC1 modes */
            continue;
        }

        if (mode == MODE_STRUCTURED_APPEND) {
            if (bs_available(&bs) < 16) break;
            bs_read(&bs, 16); /* skip */
            continue;
        }

        if (mode == MODE_ECI) {
            /* Read ECI designator */
            int first_byte = bs_read(&bs, 8);
            if (first_byte < 0) break;
            if ((first_byte & 0x80) == 0) {
                /* 1-byte ECI */
            } else if ((first_byte & 0xC0) == 0x80) {
                bs_read(&bs, 8); /* 2-byte ECI */
            } else if ((first_byte & 0xE0) == 0xC0) {
                bs_read(&bs, 16); /* 3-byte ECI */
            }
            continue;
        }

        int count_bits = char_count_bits(mode, version);
        int count = bs_read(&bs, count_bits);
        if (count < 0) break;

        if (mode == MODE_NUMERIC) {
            /* Groups of 3 digits encoded in 10 bits, 2 in 7, 1 in 4 */
            while (count >= 3) {
                int three = bs_read(&bs, 10);
                if (three < 0) goto done;
                if (buf_len + 3 >= buf_cap) break;
                buf[buf_len++] = '0' + (three / 100);
                buf[buf_len++] = '0' + ((three / 10) % 10);
                buf[buf_len++] = '0' + (three % 10);
                count -= 3;
            }
            if (count == 2) {
                int two = bs_read(&bs, 7);
                if (two < 0) goto done;
                buf[buf_len++] = '0' + (two / 10);
                buf[buf_len++] = '0' + (two % 10);
            } else if (count == 1) {
                int one = bs_read(&bs, 4);
                if (one < 0) goto done;
                buf[buf_len++] = '0' + one;
            }
        } else if (mode == MODE_ALPHANUMERIC) {
            /* Pairs of chars encoded in 11 bits, last single in 6 bits */
            while (count >= 2) {
                int pair = bs_read(&bs, 11);
                if (pair < 0) goto done;
                int c1 = pair / 45;
                int c2 = pair % 45;
                if (c1 < 45 && buf_len + 2 < buf_cap) {
                    buf[buf_len++] = ALPHANUMERIC_CHARS[c1];
                    buf[buf_len++] = ALPHANUMERIC_CHARS[c2];
                }
                count -= 2;
            }
            if (count == 1) {
                int single = bs_read(&bs, 6);
                if (single < 0) goto done;
                if (single < 45 && buf_len + 1 < buf_cap)
                    buf[buf_len++] = ALPHANUMERIC_CHARS[single];
            }
        } else if (mode == MODE_BYTE) {
            /* Raw bytes */
            for (int i = 0; i < count; i++) {
                int b = bs_read(&bs, 8);
                if (b < 0) goto done;
                if (buf_len + 1 < buf_cap)
                    buf[buf_len++] = (char)b;
            }
        } else if (mode == MODE_KANJI) {
            /* Kanji: each character is 13 bits */
            for (int i = 0; i < count; i++) {
                int two_bytes = bs_read(&bs, 13);
                if (two_bytes < 0) goto done;
                int assembled = ((two_bytes / 0xC0) << 8) | (two_bytes % 0xC0);
                if (assembled < 0x1F00)
                    assembled += 0x8140;
                else
                    assembled += 0xC140;
                /* UTF-8 encode the Shift-JIS character (simplified) */
                if (buf_len + 2 < buf_cap) {
                    buf[buf_len++] = (char)((assembled >> 8) & 0xFF);
                    buf[buf_len++] = (char)(assembled & 0xFF);
                }
            }
        } else {
            /* Unknown mode, skip remaining bits or break */
            break;
        }
    }

done:
    buf[buf_len] = '\0';
    return buf;
}

/* ── Main QR decode function ────────────────────────────────────────── */

/* Decode a single QR code given its three ordered finder patterns
 * (bottomLeft, topLeft, topRight). Factored out of decode_qr so the multi-QR
 * reader can decode each detected finder-pattern group. */
static DecodeResult *decode_qr_from_fp(const BitMatrix *matrix, const FinderPattern fp[3]) {
    /* Step 2: Detect and sample the grid */
    BitMatrix *sampled = detect_qr(matrix, fp);
    if (!sampled) return NULL;

    /* Step 3: Read format information */
    int ec_level, mask_pattern;
    if (!read_format_information(sampled, &ec_level, &mask_pattern)) {
        bm_free(sampled);
        return NULL;
    }

    /* Step 4: Read version */
    int version_number = read_version(sampled);
    const QRVersion *version = qr_get_version(version_number);
    if (!version) {
        bm_free(sampled);
        return NULL;
    }

    /* Step 5: Read codewords */
    int cw_len;
    uint8_t *raw_codewords = read_codewords(sampled, version, ec_level, mask_pattern, &cw_len);
    bm_free(sampled);

    if (!raw_codewords) return NULL;

    /* Step 6: Get data blocks (de-interleave) */
    int num_blocks;
    DataBlock *blocks = get_data_blocks(raw_codewords, cw_len, version, ec_level, &num_blocks);
    TRACKED_FREE(raw_codewords);

    if (!blocks) return NULL;

    /* Step 7: Error correction for each block */
    int total_data_bytes = 0;
    for (int b = 0; b < num_blocks; b++)
        total_data_bytes += blocks[b].data_len;

    uint8_t *data_bytes = (uint8_t *)TRACKED_MALLOC(total_data_bytes);
    if (!data_bytes) {
        for (int b = 0; b < num_blocks; b++) TRACKED_FREE(blocks[b].data);
        TRACKED_FREE(blocks);
        return NULL;
    }

    int data_offset = 0;
    GaloisField *gf = gf_qr_code();
    bool any_rs_ok = false;

    for (int b = 0; b < num_blocks; b++) {
        int total_len = blocks[b].data_len + blocks[b].ec_len;
        int *cw_ints = (int *)TRACKED_MALLOC(total_len * sizeof(int));
        if (!cw_ints) {
            TRACKED_FREE(data_bytes);
            for (int j = 0; j < num_blocks; j++) TRACKED_FREE(blocks[j].data);
            TRACKED_FREE(blocks);
            return NULL;
        }

        for (int i = 0; i < total_len; i++)
            cw_ints[i] = blocks[b].data[i] & 0xFF;

        int rs_result = rs_decode(gf, cw_ints, total_len, blocks[b].ec_len);
        if (rs_result == 0) any_rs_ok = true;

        for (int i = 0; i < blocks[b].data_len; i++)
            data_bytes[data_offset++] = (uint8_t)cw_ints[i];

        TRACKED_FREE(cw_ints);
    }

    /* If RS failed on ALL blocks, the data is unreliable */
    if (!any_rs_ok) {
        TRACKED_FREE(data_bytes);
        for (int b = 0; b < num_blocks; b++) TRACKED_FREE(blocks[b].data);
        TRACKED_FREE(blocks);
        return NULL;
    }

    for (int b = 0; b < num_blocks; b++) TRACKED_FREE(blocks[b].data);
    TRACKED_FREE(blocks);

    /* Step 8: Decode the data bit stream */
    char *text = decode_data_codewords(data_bytes, total_data_bytes, version_number);
    TRACKED_FREE(data_bytes);

    if (!text || text[0] == '\0') {
        TRACKED_FREE(text);
        return NULL;
    }

    DecodeResult *result = result_create(FORMAT_QR_CODE, text);
    TRACKED_FREE(text);

    /* Surface real corners (finder-pattern centers, as Java's QR Detector does:
     * bottomLeft, topLeft, topRight). The multi-barcode reader recurses around
     * the bounding box of these points. */
    if (result) {
        ResultPoint pts[3] = {
            { fp[0].x, fp[0].y },   /* bottom-left  */
            { fp[1].x, fp[1].y },   /* top-left     */
            { fp[2].x, fp[2].y },   /* top-right    */
        };
        result_set_points(result, pts, 3);
    }
    return result;
}

DecodeResult *decode_qr(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)hints;

    /* Step 1: Find finder patterns */
    FinderPattern fp[3];
    if (!find_finder_patterns(matrix, fp))
        return NULL;

    return decode_qr_from_fp(matrix, fp);
}

/* ── Multi-QR support (ports MultiFinderPatternFinder helpers) ───────── */

/* Collect all finder-pattern candidates with count >= 2 (Java's
 * MultiFinderPatternFinder.selectMultipleBestPatterns filters on getCount()>=2).
 * Returns the number written to out[], capped at max_out. */
int qr_collect_finder_candidates(const BitMatrix *m, QRFinderPattern *out, int max_out) {
    FinderPatternList list;
    scan_finder_patterns(m, &list);
    int n = 0;
    for (int i = 0; i < list.count && n < max_out; i++) {
        if (list.patterns[i].count >= 2) {
            out[n].x = list.patterns[i].x;
            out[n].y = list.patterns[i].y;
            out[n].module_size = list.patterns[i].estimated_module_size;
            n++;
        }
    }
    return n;
}

/* Decode a QR given three candidate finder patterns (any order). Orders them
 * (bottomLeft, topLeft, topRight) the same way find_finder_patterns does, then
 * runs the standard detect+decode path. NULL on failure. */
DecodeResult *qr_decode_from_patterns(const BitMatrix *m, const QRFinderPattern in[3]) {
    FinderPattern fp[3];
    for (int i = 0; i < 3; i++) {
        fp[i].x = in[i].x;
        fp[i].y = in[i].y;
        fp[i].estimated_module_size = in[i].module_size;
        fp[i].count = 2;
    }

    /* Order: bottom-left, top-left, top-right (mirrors find_finder_patterns). */
    float d01 = distance_fp(&fp[0], &fp[1]);
    float d02 = distance_fp(&fp[0], &fp[2]);
    float d12 = distance_fp(&fp[1], &fp[2]);
    FinderPattern top_left, top_right, bottom_left;
    if (d12 >= d01 && d12 >= d02) {
        top_left = fp[0]; bottom_left = fp[1]; top_right = fp[2];
    } else if (d02 >= d01 && d02 >= d12) {
        top_left = fp[1]; bottom_left = fp[0]; top_right = fp[2];
    } else {
        top_left = fp[2]; bottom_left = fp[0]; top_right = fp[1];
    }
    float cross_product = (top_left.x - bottom_left.x) * (top_right.y - bottom_left.y) -
                          (top_left.y - bottom_left.y) * (top_right.x - bottom_left.x);
    if (cross_product < 0) {
        FinderPattern tmp = bottom_left;
        bottom_left = top_right;
        top_right = tmp;
    }
    FinderPattern ordered[3] = { bottom_left, top_left, top_right };
    return decode_qr_from_fp(m, ordered);
}
