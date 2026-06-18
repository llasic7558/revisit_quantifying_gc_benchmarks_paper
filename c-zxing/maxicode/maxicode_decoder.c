/*
 * MaxiCode decoder — ports com.google.zxing.maxicode.decoder.{Decoder,
 * BitMatrixParser, DecodedBitStreamParser} (ZXing 3.5.2).
 *
 * Flow (Decoder.decode):
 *   1. BitMatrixParser.readCodewords()  : 30x33 grid -> 144 6-bit codewords
 *   2. correctErrors(ALL)               : RS over the 20 primary codewords
 *   3. read mode = codewords[0] & 0x0F
 *   4. correctErrors(EVEN)/(ODD)        : RS over the secondary codewords
 *   5. assemble datawords, then DecodedBitStreamParser.decode(datawords, mode)
 *
 * RS uses GF(2^6) with primitive 0x43 (gf_maxicode). Java's
 * Decoder.correctErrors splits the secondary codewords into EVEN/ODD
 * interleaved RS blocks; that split is reproduced faithfully.
 *
 * DecodedBitStreamParser is a SET A–E shift/latch state machine. Decoded
 * characters are Java chars (UTF-16 code units, all in the BMP here); the
 * final string is emitted as UTF-8 to match the frozen Java oracle, which is
 * written UTF-8 by gen_java_oracle.java.
 */
#include "maxicode.h"

/* ── BitMatrixParser.BITNR: maps (x, y) module -> data bit index ──────── */
/* Verbatim from ZXing 3.5.2 BitMatrixParser. -1/-2/-3 mark non-data cells. */
static const int BITNR[33][30] = {
    {121,120,127,126,133,132,139,138,145,144,151,150,157,156,163,162,169,168,175,174,181,180,187,186,193,192,199,198, -2, -2},
    {123,122,129,128,135,134,141,140,147,146,153,152,159,158,165,164,171,170,177,176,183,182,189,188,195,194,201,200,816, -3},
    {125,124,131,130,137,136,143,142,149,148,155,154,161,160,167,166,173,172,179,178,185,184,191,190,197,196,203,202,818,817},
    {283,282,277,276,271,270,265,264,259,258,253,252,247,246,241,240,235,234,229,228,223,222,217,216,211,210,205,204,819, -3},
    {285,284,279,278,273,272,267,266,261,260,255,254,249,248,243,242,237,236,231,230,225,224,219,218,213,212,207,206,821,820},
    {287,286,281,280,275,274,269,268,263,262,257,256,251,250,245,244,239,238,233,232,227,226,221,220,215,214,209,208,822, -3},
    {289,288,295,294,301,300,307,306,313,312,319,318,325,324,331,330,337,336,343,342,349,348,355,354,361,360,367,366,824,823},
    {291,290,297,296,303,302,309,308,315,314,321,320,327,326,333,332,339,338,345,344,351,350,357,356,363,362,369,368,825, -3},
    {293,292,299,298,305,304,311,310,317,316,323,322,329,328,335,334,341,340,347,346,353,352,359,358,365,364,371,370,827,826},
    {409,408,403,402,397,396,391,390, 79, 78, -2, -2, 13, 12, 37, 36,  2, -1, 44, 43,109,108,385,384,379,378,373,372,828, -3},
    {411,410,405,404,399,398,393,392, 81, 80, 40, -2, 15, 14, 39, 38,  3, -1, -1, 45,111,110,387,386,381,380,375,374,830,829},
    {413,412,407,406,401,400,395,394, 83, 82, 41, -3, -3, -3, -3, -3,  5,  4, 47, 46,113,112,389,388,383,382,377,376,831, -3},
    {415,414,421,420,427,426,103,102, 55, 54, 16, -3, -3, -3, -3, -3, -3, -3, 20, 19, 85, 84,433,432,439,438,445,444,833,832},
    {417,416,423,422,429,428,105,104, 57, 56, -3, -3, -3, -3, -3, -3, -3, -3, 22, 21, 87, 86,435,434,441,440,447,446,834, -3},
    {419,418,425,424,431,430,107,106, 59, 58, -3, -3, -3, -3, -3, -3, -3, -3, -3, 23, 89, 88,437,436,443,442,449,448,836,835},
    {481,480,475,474,469,468, 48, -2, 30, -3, -3, -3, -3, -3, -3, -3, -3, -3, -3,  0, 53, 52,463,462,457,456,451,450,837, -3},
    {483,482,477,476,471,470, 49, -1, -2, -3, -3, -3, -3, -3, -3, -3, -3, -3, -3, -3, -2, -1,465,464,459,458,453,452,839,838},
    {485,484,479,478,473,472, 51, 50, 31, -3, -3, -3, -3, -3, -3, -3, -3, -3, -3,  1, -2, 42,467,466,461,460,455,454,840, -3},
    {487,486,493,492,499,498, 97, 96, 61, 60, -3, -3, -3, -3, -3, -3, -3, -3, -3, 26, 91, 90,505,504,511,510,517,516,842,841},
    {489,488,495,494,501,500, 99, 98, 63, 62, -3, -3, -3, -3, -3, -3, -3, -3, 28, 27, 93, 92,507,506,513,512,519,518,843, -3},
    {491,490,497,496,503,502,101,100, 65, 64, 17, -3, -3, -3, -3, -3, -3, -3, 18, 29, 95, 94,509,508,515,514,521,520,845,844},
    {559,558,553,552,547,546,541,540, 73, 72, 32, -3, -3, -3, -3, -3, -3, 10, 67, 66,115,114,535,534,529,528,523,522,846, -3},
    {561,560,555,554,549,548,543,542, 75, 74, -2, -1,  7,  6, 35, 34, 11, -2, 69, 68,117,116,537,536,531,530,525,524,848,847},
    {563,562,557,556,551,550,545,544, 77, 76, -2, 33,  9,  8, 25, 24, -1, -2, 71, 70,119,118,539,538,533,532,527,526,849, -3},
    {565,564,571,570,577,576,583,582,589,588,595,594,601,600,607,606,613,612,619,618,625,624,631,630,637,636,643,642,851,850},
    {567,566,573,572,579,578,585,584,591,590,597,596,603,602,609,608,615,614,621,620,627,626,633,632,639,638,645,644,852, -3},
    {569,568,575,574,581,580,587,586,593,592,599,598,605,604,611,610,617,616,623,622,629,628,635,634,641,640,647,646,854,853},
    {727,726,721,720,715,714,709,708,703,702,697,696,691,690,685,684,679,678,673,672,667,666,661,660,655,654,649,648,855, -3},
    {729,728,723,722,717,716,711,710,705,704,699,698,693,692,687,686,681,680,675,674,669,668,663,662,657,656,651,650,857,856},
    {731,730,725,724,719,718,713,712,707,706,701,700,695,694,689,688,683,682,677,676,671,670,665,664,659,658,653,652,858, -3},
    {733,732,739,738,745,744,751,750,757,756,763,762,769,768,775,774,781,780,787,786,793,792,799,798,805,804,811,810,860,859},
    {735,734,741,740,747,746,753,752,759,758,765,764,771,770,777,776,783,782,789,788,795,794,801,800,807,806,813,812,861, -3},
    {737,736,743,742,749,748,755,754,761,760,767,766,773,772,779,778,785,784,791,790,797,796,803,802,809,808,815,814,863,862}
};

/* ── DecodedBitStreamParser markers (private-use char values from Java) ── */
#define SHIFTA      0xFFF0u
#define SHIFTB      0xFFF1u
#define SHIFTC      0xFFF2u
#define SHIFTD      0xFFF3u
#define SHIFTE      0xFFF4u
#define TWOSHIFTA   0xFFF5u
#define THREESHIFTA 0xFFF6u
#define LATCHA      0xFFF7u
#define LATCHB      0xFFF8u
#define LOCK        0xFFF9u
#define ECI         0xFFFAu
#define NS          0xFFFBu
#define PAD         0xFFFCu
#define FS          0x001Cu
#define GS          0x001Du
#define RS          0x001Eu

/* The five code sets, each 64 entries (codewords are 6-bit). Transcribed
 * verbatim from DecodedBitStreamParser.SETS. */
static const uint16_t SETS[5][64] = {
    /* SET 0 */
    {
        0x000D,'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O','P','Q',
        'R','S','T','U','V','W','X','Y','Z',
        ECI,FS,GS,RS,NS,' ',PAD,
        '"','#','$','%','&','\'','(',')','*','+',',','-','.','/',
        '0','1','2','3','4','5','6','7','8','9',':',
        SHIFTB,SHIFTC,SHIFTD,SHIFTE,LATCHB
    },
    /* SET 1 */
    {
        '`','a','b','c','d','e','f','g','h','i','j','k','l','m','n','o','p','q',
        'r','s','t','u','v','w','x','y','z',
        ECI,FS,GS,RS,NS,'{',PAD,
        '}','~',0x007F,';','<','=','>','?','[','\\',']','^','_',' ',',','.','/',':','@','!','|',
        PAD,TWOSHIFTA,THREESHIFTA,PAD,
        SHIFTA,SHIFTC,SHIFTD,SHIFTE,LATCHA
    },
    /* SET 2 */
    {
        0x00C0,0x00C1,0x00C2,0x00C3,0x00C4,0x00C5,0x00C6,0x00C7,0x00C8,0x00C9,
        0x00CA,0x00CB,0x00CC,0x00CD,0x00CE,0x00CF,0x00D0,0x00D1,0x00D2,0x00D3,
        0x00D4,0x00D5,0x00D6,0x00D7,0x00D8,0x00D9,0x00DA,
        ECI,FS,GS,RS,NS,
        0x00DB,0x00DC,0x00DD,0x00DE,0x00DF,0x00AA,0x00AC,0x00B1,0x00B2,0x00B3,
        0x00B5,0x00B9,0x00BA,0x00BC,0x00BD,0x00BE,0x0080,0x0081,0x0082,0x0083,
        0x0084,0x0085,0x0086,0x0087,0x0088,0x0089,
        LATCHA,' ',LOCK,SHIFTD,SHIFTE,LATCHB
    },
    /* SET 3 */
    {
        0x00E0,0x00E1,0x00E2,0x00E3,0x00E4,0x00E5,0x00E6,0x00E7,0x00E8,0x00E9,
        0x00EA,0x00EB,0x00EC,0x00ED,0x00EE,0x00EF,0x00F0,0x00F1,0x00F2,0x00F3,
        0x00F4,0x00F5,0x00F6,0x00F7,0x00F8,0x00F9,0x00FA,
        ECI,FS,GS,RS,NS,
        0x00FB,0x00FC,0x00FD,0x00FE,0x00FF,0x00A1,0x00A8,0x00AB,0x00AF,0x00B0,
        0x00B4,0x00B7,0x00B8,0x00BB,0x00BF,0x008A,0x008B,0x008C,0x008D,0x008E,
        0x008F,0x0090,0x0091,0x0092,0x0093,0x0094,
        LATCHA,' ',SHIFTC,LOCK,SHIFTE,LATCHB
    },
    /* SET 4 */
    {
        0x0000,0x0001,0x0002,0x0003,0x0004,0x0005,0x0006,0x0007,0x0008,0x0009,
        0x000A,0x000B,0x000C,0x000D,0x000E,0x000F,0x0010,0x0011,0x0012,0x0013,
        0x0014,0x0015,0x0016,0x0017,0x0018,0x0019,0x001A,
        ECI,PAD,PAD,0x001B,NS,FS,GS,RS,
        0x001F,0x009F,0x00A0,0x00A2,0x00A3,0x00A4,0x00A5,0x00A6,0x00A7,0x00A9,
        0x00AD,0x00AE,0x00B6,0x0095,0x0096,0x0097,0x0098,0x0099,0x009A,0x009B,
        0x009C,0x009D,0x009E,
        LATCHA,' ',SHIFTC,SHIFTD,LOCK,LATCHB
    }
};

/* getInt bit-index tables (1-based bit positions), from Java. */
static const int COUNTRY_BYTES[]        = { 53, 54, 43, 44, 45, 46, 47, 48, 37, 38 };
static const int SERVICE_CLASS_BYTES[]  = { 55, 56, 57, 58, 59, 60, 49, 50, 51, 52 };
static const int POSTCODE_2_LENGTH_BYTES[] = { 39, 40, 41, 42, 31, 32 };
static const int POSTCODE_2_BYTES[]     = { 33, 34, 35, 36, 25, 26, 27, 28, 29, 30, 19,
    20, 21, 22, 23, 24, 13, 14, 15, 16, 17, 18, 7, 8, 9, 10, 11, 12, 1, 2 };
static const int POSTCODE_3_BYTES[6][6] = {
    { 39, 40, 41, 42, 31, 32},
    { 33, 34, 35, 36, 25, 26},
    { 27, 28, 29, 30, 19, 20},
    { 21, 22, 23, 24, 13, 14},
    { 15, 16, 17, 18,  7,  8},
    {  9, 10, 11, 12,  1,  2}
};

/* ── Growable UTF-16 (Java char) buffer ──────────────────────────────── */

typedef struct {
    uint16_t *d;
    int len;
    int cap;
} U16Buf;

static bool u16_reserve(U16Buf *b, int n) {
    if (b->len + n <= b->cap) return true;
    int nc = b->cap ? b->cap * 2 : 64;
    while (nc < b->len + n) nc *= 2;
    uint16_t *nd = (uint16_t *)realloc(b->d, (size_t)nc * sizeof(uint16_t));
    if (!nd) return false;
    b->d = nd;
    b->cap = nc;
    return true;
}

static void u16_append(U16Buf *b, uint16_t c) {
    if (u16_reserve(b, 1)) b->d[b->len++] = c;
}

/* Insert n chars at index pos (clamped to [0,len]); mirrors StringBuilder.insert. */
static void u16_insert(U16Buf *b, int pos, const uint16_t *src, int n) {
    if (pos < 0) pos = 0;
    if (pos > b->len) pos = b->len;
    if (!u16_reserve(b, n)) return;
    memmove(b->d + pos + n, b->d + pos, (size_t)(b->len - pos) * sizeof(uint16_t));
    memcpy(b->d + pos, src, (size_t)n * sizeof(uint16_t));
    b->len += n;
}

static bool u16_starts_with(const U16Buf *b, const uint16_t *p, int n) {
    if (b->len < n) return false;
    for (int i = 0; i < n; i++) if (b->d[i] != p[i]) return false;
    return true;
}

/* ── BitMatrixParser.readCodewords ───────────────────────────────────── */

static void read_codewords(const BitMatrix *bits, uint8_t *result /* [144] */) {
    memset(result, 0, 144);
    int height = bits->height;  /* 33 */
    int width = bits->width;    /* 30 */
    for (int y = 0; y < height; y++) {
        const int *row = BITNR[y];
        for (int x = 0; x < width; x++) {
            int bit = row[x];
            if (bit >= 0 && bm_get(bits, x, y)) {
                result[bit / 6] |= (uint8_t)(1 << (5 - (bit % 6)));
            }
        }
    }
}

/* ── Decoder.correctErrors (ALL=0, EVEN=1, ODD=2) ─────────────────────── */

static int correct_errors(uint8_t *cw, int start, int data_cw, int ec_cw, int mode) {
    int total = data_cw + ec_cw;
    int divisor = (mode == 0) ? 1 : 2;
    int n = total / divisor;
    int ints[130];
    for (int i = 0; i < total; i++) {
        if (mode == 0 || (i % 2) == (mode - 1)) {
            ints[i / divisor] = cw[i + start] & 0xFF;
        }
    }
    if (rs_decode(gf_maxicode(), ints, n, ec_cw / divisor) != 0) {
        return -1;  /* Java: ChecksumException */
    }
    for (int i = 0; i < data_cw; i++) {
        if (mode == 0 || (i % 2) == (mode - 1)) {
            cw[i + start] = (uint8_t)ints[i / divisor];
        }
    }
    return 0;
}

/* ── DecodedBitStreamParser helpers ──────────────────────────────────── */

static int get_bit(int bit, const uint8_t *bytes) {
    bit--;
    return (bytes[bit / 6] & (1 << (5 - (bit % 6)))) == 0 ? 0 : 1;
}

static int get_int(const uint8_t *bytes, const int *x, int xlen) {
    int val = 0;
    for (int i = 0; i < xlen; i++) {
        val += get_bit(x[i], bytes) << (xlen - i - 1);
    }
    return val;
}

/* DecimalFormat-style: decimal of v, zero-padded to at least width digits.
 * Matches new DecimalFormat(repeat('0', width)).format(v) for v >= 0. */
static void format_padded(U16Buf *b, int v, int width) {
    char tmp[32];
    int n = snprintf(tmp, sizeof(tmp), "%0*d", width, v);
    for (int i = 0; i < n; i++) u16_append(b, (uint16_t)(unsigned char)tmp[i]);
}

/* DecodedBitStreamParser.getMessage: SET A–E shift/latch state machine. */
static void get_message(U16Buf *out, const uint8_t *bytes, int start, int len) {
    int shift = -1;
    int set = 0;
    int lastset = 0;
    for (int i = start; i < start + len; i++) {
        uint16_t c = SETS[set][bytes[i]];
        switch (c) {
            case LATCHA:
                set = 0; shift = -1;
                break;
            case LATCHB:
                set = 1; shift = -1;
                break;
            case SHIFTA:
            case SHIFTB:
            case SHIFTC:
            case SHIFTD:
            case SHIFTE:
                lastset = set;
                set = c - SHIFTA;
                shift = 1;
                break;
            case TWOSHIFTA:
                lastset = set; set = 0; shift = 2;
                break;
            case THREESHIFTA:
                lastset = set; set = 0; shift = 3;
                break;
            case NS: {
                int b1 = bytes[++i];
                int b2 = bytes[++i];
                int b3 = bytes[++i];
                int b4 = bytes[++i];
                int b5 = bytes[++i];
                int nsval = (b1 << 24) + (b2 << 18) + (b3 << 12) + (b4 << 6) + b5;
                format_padded(out, nsval, 9);
                break;
            }
            case LOCK:
                shift = -1;
                break;
            default:
                u16_append(out, c);
        }
        if (shift-- == 0) {
            set = lastset;
        }
    }
    while (out->len > 0 && out->d[out->len - 1] == PAD) {
        out->len--;
    }
}

/* ── DecodedBitStreamParser.decode ───────────────────────────────────── */

/* Returns false on FormatException (postcode-2 length > 10). */
static bool decode_bitstream(const uint8_t *bytes, int mode, U16Buf *result) {
    switch (mode) {
        case 2:
        case 3: {
            U16Buf postcode = {0};
            if (mode == 2) {
                int pc = get_int(bytes, POSTCODE_2_BYTES,
                                 (int)(sizeof(POSTCODE_2_BYTES) / sizeof(int)));
                int ps2len = get_int(bytes, POSTCODE_2_LENGTH_BYTES,
                                     (int)(sizeof(POSTCODE_2_LENGTH_BYTES) / sizeof(int)));
                if (ps2len > 10) { free(postcode.d); return false; }
                format_padded(&postcode, pc, ps2len);
            } else {
                for (int k = 0; k < 6; k++) {
                    int v = get_int(bytes, POSTCODE_3_BYTES[k], 6);
                    u16_append(&postcode, SETS[0][v]);
                }
            }
            int country = get_int(bytes, COUNTRY_BYTES,
                                  (int)(sizeof(COUNTRY_BYTES) / sizeof(int)));
            int service = get_int(bytes, SERVICE_CLASS_BYTES,
                                  (int)(sizeof(SERVICE_CLASS_BYTES) / sizeof(int)));

            get_message(result, bytes, 10, 84);

            /* Build "postcode GS country GS service GS" insert string. */
            U16Buf ins = {0};
            for (int i = 0; i < postcode.len; i++) u16_append(&ins, postcode.d[i]);
            u16_append(&ins, GS);
            format_padded(&ins, country, 3);
            u16_append(&ins, GS);
            format_padded(&ins, service, 3);
            u16_append(&ins, GS);

            static const uint16_t prefix[] = { '[', ')', '>', RS, '0', '1', GS };
            if (u16_starts_with(result, prefix, 7)) {
                u16_insert(result, 9, ins.d, ins.len);
            } else {
                u16_insert(result, 0, ins.d, ins.len);
            }
            free(postcode.d);
            free(ins.d);
            break;
        }
        case 4:
            get_message(result, bytes, 1, 93);
            break;
        case 5:
            get_message(result, bytes, 1, 77);
            break;
        default:
            break;
    }
    return true;
}

/* ── UTF-8 emission ──────────────────────────────────────────────────── */

static char *u16_to_utf8(const U16Buf *b) {
    /* Worst case 3 bytes per BMP code unit. */
    char *out = (char *)malloc((size_t)b->len * 3 + 1);
    if (!out) return NULL;
    int o = 0;
    for (int i = 0; i < b->len; i++) {
        unsigned c = b->d[i];
        if (c < 0x80) {
            out[o++] = (char)c;
        } else if (c < 0x800) {
            out[o++] = (char)(0xC0 | (c >> 6));
            out[o++] = (char)(0x80 | (c & 0x3F));
        } else {
            out[o++] = (char)(0xE0 | (c >> 12));
            out[o++] = (char)(0x80 | ((c >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (c & 0x3F));
        }
    }
    out[o] = '\0';
    return out;
}

/* ── Top-level Decoder.decode ────────────────────────────────────────── */

char *maxicode_decode_bits(const BitMatrix *bits) {
    uint8_t codewords[144];
    read_codewords(bits, codewords);

    if (correct_errors(codewords, 0, 10, 10, 0 /* ALL */) != 0) {
        return NULL;
    }
    int mode = codewords[0] & 0x0F;

    /* datawords: oversized + zeroed so NS lookahead never reads OOB. */
    uint8_t datawords[112];
    memset(datawords, 0, sizeof(datawords));
    int dwlen;
    switch (mode) {
        case 2:
        case 3:
        case 4:
            if (correct_errors(codewords, 20, 84, 40, 1 /* EVEN */) != 0) return NULL;
            if (correct_errors(codewords, 20, 84, 40, 2 /* ODD  */) != 0) return NULL;
            dwlen = 94;
            break;
        case 5:
            if (correct_errors(codewords, 20, 68, 56, 1 /* EVEN */) != 0) return NULL;
            if (correct_errors(codewords, 20, 68, 56, 2 /* ODD  */) != 0) return NULL;
            dwlen = 78;
            break;
        default:
            return NULL;  /* Java: FormatException */
    }

    memcpy(datawords, codewords, 10);
    memcpy(datawords + 10, codewords + 20, (size_t)(dwlen - 10));

    U16Buf result = {0};
    if (!decode_bitstream(datawords, mode, &result)) {
        free(result.d);
        return NULL;
    }
    char *text = u16_to_utf8(&result);
    free(result.d);
    return text;
}
