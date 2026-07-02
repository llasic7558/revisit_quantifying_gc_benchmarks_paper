/*
 * RSS-14 and RSS Expanded decoders.
 *
 * RSS-14 is still a stub (returns NULL); it is out of Phase 4 scope.
 *
 * RSS Expanded (linear + stacked) is a faithful port of ZXing Java 3.5.2
 * com.google.zxing.oned.rss.expanded.RSSExpandedReader and its supporting
 * classes (AbstractRSSReader, DataCharacter, FinderPattern, RSSUtils,
 * ExpandedPair, ExpandedRow, BitArrayBuilder, and the decoders.* GS1
 * high-level decoder family). Java 3.5.2 is the sole behavioral oracle.
 *
 * The reader holds per-image state (the stacked `rows` accumulator) in
 * file-scope statics; the port is single-threaded (see Section 4.1 of the
 * design spec), matching every other c-zxing decoder. decode_rss_reset()
 * must be called once per image (from multi_format_decode) to mirror
 * RSSExpandedReader.reset().
 */
#include "zxing.h"

/* ───────────────────────── Constants (RSSExpandedReader) ───────────────── */

static const int SYMBOL_WIDEST[5]     = {7, 5, 4, 3, 1};
static const int EVEN_TOTAL_SUBSET[5] = {4, 20, 52, 104, 204};
static const int GSUM[5]              = {0, 348, 1388, 2948, 3988};

static const int FINDER_PATTERNS[6][4] = {
    {1,8,4,1}, /* A */
    {3,6,4,1}, /* B */
    {3,4,6,1}, /* C */
    {3,2,8,1}, /* D */
    {2,6,5,1}, /* E */
    {2,2,9,1}, /* F */
};

static const int WEIGHTS[23][8] = {
    {  1,   3,   9,  27,  81,  32,  96,  77},
    { 20,  60, 180, 118, 143,   7,  21,  63},
    {189, 145,  13,  39, 117, 140, 209, 205},
    {193, 157,  49, 147,  19,  57, 171,  91},
    { 62, 186, 136, 197, 169,  85,  44, 132},
    {185, 133, 188, 142,   4,  12,  36, 108},
    {113, 128, 173,  97,  80,  29,  87,  50},
    {150,  28,  84,  41, 123, 158,  52, 156},
    { 46, 138, 203, 187, 139, 206, 196, 166},
    { 76,  17,  51, 153,  37, 111, 122, 155},
    { 43, 129, 176, 106, 107, 110, 119, 146},
    { 16,  48, 144,  10,  30,  90,  59, 177},
    {109, 116, 137, 200, 178, 112, 125, 164},
    { 70, 210, 208, 202, 184, 130, 179, 115},
    {134, 191, 151,  31,  93,  68, 204, 190},
    {148,  22,  66, 198, 172,  94,  71,   2},
    {  6,  18,  54, 162,  64, 192, 154,  40},
    {120, 149,  25,  75,  14,  42, 126, 167},
    { 79,  26,  78,  23,  69, 207, 199, 175},
    {103,  98,  83,  38, 114, 131, 182, 124},
    {161,  61, 183, 127, 170,  88,  53, 159},
    { 55, 165,  73,   8,  24,  72,   5,  15},
    { 45, 135, 194, 160,  58, 174, 100,  89},
};

#define RSS_MAX_PAIRS 11
#define RSS_PAIRS_CAP 64
#define RSS_ROWS_CAP  64

/* AbstractRSSReader variance thresholds */
#define RSS_MAX_AVG_VARIANCE        0.2f
#define RSS_MAX_INDIVIDUAL_VARIANCE 0.45f
#define RSS_MIN_FINDER_RATIO        (9.5f / 12.0f)
#define RSS_MAX_FINDER_RATIO        (12.5f / 14.0f)

/* ───────────────────────── Data structures ─────────────────────────────── */

typedef struct { int value; int checksum_portion; bool present; } DataChar;
typedef struct { int value; int se[2]; } Finder;            /* se = {start, end} */
typedef struct { DataChar left; DataChar right; Finder finder; } ExpPair;
typedef struct { ExpPair pairs[RSS_PAIRS_CAP]; int num_pairs; int row_number; } ExpRow;

/* ───────────────────────── Reader state (per image) ────────────────────── */

static ExpPair s_pairs[RSS_PAIRS_CAP];
static int     s_num_pairs;
static ExpRow  s_rows[RSS_ROWS_CAP];
static int     s_num_rows;
static bool    s_start_from_even;

static int   s_decode_finder_counters[4];
static int   s_data_char_counters[8];
static int   s_odd_counts[4];
static int   s_even_counts[4];
static float s_odd_rerr[4];
static float s_even_rerr[4];
static int   s_startEnd[2];

static void rss14_reset(void);   /* RSS-14 pair accumulators (defined below) */

void decode_rss_reset(void) {
    s_num_pairs = 0;
    s_num_rows  = 0;
    rss14_reset();
}

/* ───────────────────────── small helpers ───────────────────────────────── */

static int int_sum(const int *a, int n) {
    int s = 0;
    for (int i = 0; i < n; i++) s += a[i];
    return s;
}

/* AbstractRSSReader.parseFinderValue */
static int parse_finder_value(const int *counters) {
    for (int v = 0; v < 6; v++) {
        if (pattern_match_variance(counters, FINDER_PATTERNS[v], 4,
                                   RSS_MAX_INDIVIDUAL_VARIANCE) < RSS_MAX_AVG_VARIANCE) {
            return v;
        }
    }
    return -1; /* NotFound */
}

/* AbstractRSSReader.isFinderPattern */
static bool is_finder_pattern(const int *counters) {
    int firstTwoSum = counters[0] + counters[1];
    int sum = firstTwoSum + counters[2] + counters[3];
    float ratio = firstTwoSum / (float)sum;
    if (ratio >= RSS_MIN_FINDER_RATIO && ratio <= RSS_MAX_FINDER_RATIO) {
        int minC = counters[0], maxC = counters[0];
        for (int i = 1; i < 4; i++) {
            if (counters[i] > maxC) maxC = counters[i];
            if (counters[i] < minC) minC = counters[i];
        }
        return maxC < 10 * minC;
    }
    return false;
}

/* AbstractRSSReader.increment / decrement */
static void rss_increment(int *array, const float *errors, int n) {
    int index = 0;
    float biggest = errors[0];
    for (int i = 1; i < n; i++) {
        if (errors[i] > biggest) { biggest = errors[i]; index = i; }
    }
    array[index]++;
}
static void rss_decrement(int *array, const float *errors, int n) {
    int index = 0;
    float biggest = errors[0];
    for (int i = 1; i < n; i++) {
        if (errors[i] < biggest) { biggest = errors[i]; index = i; }
    }
    array[index]--;
}

/* RSSUtils.combins */
static int rss_combins(int n, int r) {
    int maxDenom, minDenom;
    if (n - r > r) { minDenom = r; maxDenom = n - r; }
    else           { minDenom = n - r; maxDenom = r; }
    int val = 1, j = 1;
    for (int i = n; i > maxDenom; i--) {
        val *= i;
        if (j <= minDenom) { val /= j; j++; }
    }
    while (j <= minDenom) { val /= j; j++; }
    return val;
}

/* RSSUtils.getRSSvalue */
static int rss_get_value(const int *widths, int n_widths, int maxWidth, bool noNarrow) {
    int n = 0;
    for (int i = 0; i < n_widths; i++) n += widths[i];
    int val = 0;
    int narrowMask = 0;
    int elements = n_widths;
    for (int bar = 0; bar < elements - 1; bar++) {
        int elmWidth;
        for (elmWidth = 1, narrowMask |= 1 << bar;
             elmWidth < widths[bar];
             elmWidth++, narrowMask &= ~(1 << bar)) {
            int subVal = rss_combins(n - elmWidth - 1, elements - bar - 2);
            if (noNarrow && (narrowMask == 0) &&
                (n - elmWidth - (elements - bar - 1) >= elements - bar - 1)) {
                subVal -= rss_combins(n - elmWidth - (elements - bar), elements - bar - 2);
            }
            if (elements - bar - 1 > 1) {
                int lessVal = 0;
                for (int mxwElement = n - elmWidth - (elements - bar - 2);
                     mxwElement > maxWidth; mxwElement--) {
                    lessVal += rss_combins(n - elmWidth - mxwElement - 1, elements - bar - 3);
                }
                subVal -= lessVal * (elements - 1 - bar);
            } else if (n - elmWidth > maxWidth) {
                subVal--;
            }
            val += subVal;
        }
        n -= elmWidth;
    }
    return val;
}

/* OneDReader.recordPatternInReverse (faithful) */
static bool record_pattern_in_reverse(const BitArray *row, int start, int *counters, int len) {
    int numTransitionsLeft = len;
    bool last = ba_get(row, start);
    while (start > 0 && numTransitionsLeft >= 0) {
        if (ba_get(row, --start) != last) {
            numTransitionsLeft--;
            last = !last;
        }
    }
    if (numTransitionsLeft >= 0) return false; /* NotFound */
    return record_pattern(row, start + 1, counters, len);
}

static void reverse_counters(int *counters, int n) {
    for (int i = 0; i < n / 2; i++) {
        int tmp = counters[i];
        counters[i] = counters[n - i - 1];
        counters[n - i - 1] = tmp;
    }
}

/* ════════════════════════ GS1 high-level decoder ════════════════════════ */
/*
 * Mirrors the com.google.zxing.oned.rss.expanded.decoders package. Java uses
 * exceptions; we use a sticky failure flag (rss_hl_failed) for the
 * NotFound/Format/IllegalState paths that abort the whole high-level decode.
 */

static bool rss_hl_failed;   /* any high-level failure (NotFound or Format) */
static bool rss_hl_format;   /* the failure was Format/IllegalState (no even-pass retry) */

/* ── tiny StringBuilder ── */
typedef struct { char *s; int len, cap; } SB;
static void sb_init(SB *b) { b->cap = 64; b->s = (char *)malloc(b->cap); b->s[0] = 0; b->len = 0; }
static void sb_free(SB *b) { free(b->s); b->s = NULL; b->len = b->cap = 0; }
static void sb_ensure(SB *b, int extra) {
    if (b->len + extra + 1 > b->cap) {
        while (b->len + extra + 1 > b->cap) b->cap *= 2;
        b->s = (char *)realloc(b->s, b->cap);
    }
}
static void sb_putc(SB *b, char c) { sb_ensure(b, 1); b->s[b->len++] = c; b->s[b->len] = 0; }
static void sb_puts(SB *b, const char *p) {
    int n = (int)strlen(p);
    sb_ensure(b, n); memcpy(b->s + b->len, p, n); b->len += n; b->s[b->len] = 0;
}
static void sb_putn(SB *b, const char *p, int n) {
    sb_ensure(b, n); memcpy(b->s + b->len, p, n); b->len += n; b->s[b->len] = 0;
}
static void sb_puti(SB *b, int v) {
    char t[16]; int n = snprintf(t, sizeof t, "%d", v);
    sb_ensure(b, n); memcpy(b->s + b->len, t, n); b->len += n; b->s[b->len] = 0;
}
static void sb_setlen(SB *b, int n) { b->len = n; b->s[n] = 0; }

/* extractNumericValueFromBitArray; out-of-range bits clamp to 0 (Java would
 * throw on malformed input, which the oracle gates would reject anyway). */
static int extract_num(const BitArray *info, int pos, int bits) {
    int value = 0;
    for (int i = 0; i < bits; i++) {
        if (pos + i < info->size && ba_get(info, pos + i))
            value |= 1 << (bits - i - 1);
    }
    return value;
}

/* ── GeneralAppIdDecoder ── */

enum { ENC_NUMERIC, ENC_ALPHA, ENC_ISO646 };

typedef struct {
    const BitArray *info;
    int pos;      /* CurrentParsingState.position */
    int enc;      /* CurrentParsingState.encoding  */
    SB  buffer;   /* GeneralAppIdDecoder.buffer    */
} GenDec;

/* result of a parse*Block call */
typedef struct {
    bool finished;
    bool has_info;     /* a DecodedInformation was produced */
    bool remaining;
    int  remaining_value;
} BlockRes;

static int gd_size(const GenDec *g) { return g->info->size; }

static bool gd_is_still_numeric(const GenDec *g, int pos) {
    if (pos + 7 > gd_size(g)) return pos + 4 <= gd_size(g);
    for (int i = pos; i < pos + 3; i++)
        if (ba_get(g->info, i)) return true;
    return ba_get(g->info, pos + 3);
}

/* DecodedNumeric: firstDigit/secondDigit, FNC1==10. Sets rss_hl_failed on
 * FormatException (digit out of [0,10]). */
static void gd_decode_numeric(GenDec *g, int pos, int *new_pos, int *d1, int *d2) {
    if (pos + 7 > gd_size(g)) {
        int numeric = extract_num(g->info, pos, 4);
        *new_pos = gd_size(g);
        if (numeric == 0) { *d1 = 10; *d2 = 10; }     /* FNC1, FNC1 */
        else              { *d1 = numeric - 1; *d2 = 10; }
        return;
    }
    int numeric = extract_num(g->info, pos, 7);
    *new_pos = pos + 7;
    *d1 = (numeric - 8) / 11;
    *d2 = (numeric - 8) % 11;
    if (*d1 < 0 || *d1 > 10 || *d2 < 0 || *d2 > 10) { rss_hl_failed = true; rss_hl_format = true; }
}

static bool gd_is_still_iso646(const GenDec *g, int pos) {
    if (pos + 5 > gd_size(g)) return false;
    int five = extract_num(g->info, pos, 5);
    if (five >= 5 && five < 16) return true;
    if (pos + 7 > gd_size(g)) return false;
    int seven = extract_num(g->info, pos, 7);
    if (seven >= 64 && seven < 116) return true;
    if (pos + 8 > gd_size(g)) return false;
    int eight = extract_num(g->info, pos, 8);
    return eight >= 232 && eight < 253;
}

/* DecodedChar: value, FNC1=='$'. Sets rss_hl_failed on Format. */
static void gd_decode_iso646(GenDec *g, int pos, int *new_pos, char *val) {
    int five = extract_num(g->info, pos, 5);
    if (five == 15)            { *new_pos = pos + 5; *val = '$'; return; }
    if (five >= 5 && five < 15) { *new_pos = pos + 5; *val = (char)('0' + five - 5); return; }

    int seven = extract_num(g->info, pos, 7);
    if (seven >= 64 && seven < 90)  { *new_pos = pos + 7; *val = (char)(seven + 1); return; }
    if (seven >= 90 && seven < 116) { *new_pos = pos + 7; *val = (char)(seven + 7); return; }

    int eight = extract_num(g->info, pos, 8);
    char c;
    switch (eight) {
        case 232: c = '!'; break;
        case 233: c = '"'; break;
        case 234: c = '%'; break;
        case 235: c = '&'; break;
        case 236: c = '\''; break;
        case 237: c = '('; break;
        case 238: c = ')'; break;
        case 239: c = '*'; break;
        case 240: c = '+'; break;
        case 241: c = ','; break;
        case 242: c = '-'; break;
        case 243: c = '.'; break;
        case 244: c = '/'; break;
        case 245: c = ':'; break;
        case 246: c = ';'; break;
        case 247: c = '<'; break;
        case 248: c = '='; break;
        case 249: c = '>'; break;
        case 250: c = '?'; break;
        case 251: c = '_'; break;
        case 252: c = ' '; break;
        default: rss_hl_failed = true; rss_hl_format = true; *new_pos = pos + 8; *val = '?'; return;
    }
    *new_pos = pos + 8; *val = c;
}

static bool gd_is_still_alpha(const GenDec *g, int pos) {
    if (pos + 5 > gd_size(g)) return false;
    int five = extract_num(g->info, pos, 5);
    if (five >= 5 && five < 16) return true;
    if (pos + 6 > gd_size(g)) return false;
    int six = extract_num(g->info, pos, 6);
    return six >= 16 && six < 63;
}

/* DecodedChar: value, FNC1=='$'. Sets rss_hl_failed on IllegalState. */
static void gd_decode_alpha(GenDec *g, int pos, int *new_pos, char *val) {
    int five = extract_num(g->info, pos, 5);
    if (five == 15)             { *new_pos = pos + 5; *val = '$'; return; }
    if (five >= 5 && five < 15) { *new_pos = pos + 5; *val = (char)('0' + five - 5); return; }

    int six = extract_num(g->info, pos, 6);
    if (six >= 32 && six < 58)  { *new_pos = pos + 6; *val = (char)(six + 33); return; }

    char c;
    switch (six) {
        case 58: c = '*'; break;
        case 59: c = ','; break;
        case 60: c = '-'; break;
        case 61: c = '.'; break;
        case 62: c = '/'; break;
        default: rss_hl_failed = true; rss_hl_format = true; *new_pos = pos + 6; *val = '?'; return;
    }
    *new_pos = pos + 6; *val = c;
}

static bool gd_is_alpha_to_646_to_alpha_latch(const GenDec *g, int pos) {
    if (pos + 1 > gd_size(g)) return false;
    for (int i = 0; i < 5 && i + pos < gd_size(g); i++) {
        if (i == 2) {
            if (!ba_get(g->info, pos + 2)) return false;
        } else if (ba_get(g->info, pos + i)) {
            return false;
        }
    }
    return true;
}

static bool gd_is_alpha_or_646_to_numeric_latch(const GenDec *g, int pos) {
    if (pos + 3 > gd_size(g)) return false;
    for (int i = pos; i < pos + 3; i++)
        if (ba_get(g->info, i)) return false;
    return true;
}

static bool gd_is_numeric_to_alphanumeric_latch(const GenDec *g, int pos) {
    if (pos + 1 > gd_size(g)) return false;
    for (int i = 0; i < 4 && i + pos < gd_size(g); i++)
        if (ba_get(g->info, pos + i)) return false;
    return true;
}

static BlockRes gd_parse_numeric_block(GenDec *g) {
    BlockRes r = {false, false, false, 0};
    while (gd_is_still_numeric(g, g->pos)) {
        int np, d1, d2;
        gd_decode_numeric(g, g->pos, &np, &d1, &d2);
        if (rss_hl_failed) return r;
        g->pos = np;

        if (d1 == 10) { /* first digit FNC1 */
            r.finished = true; r.has_info = true;
            if (d2 != 10) { r.remaining = true; r.remaining_value = d2; }
            return r;
        }
        sb_puti(&g->buffer, d1);
        if (d2 == 10) { /* second digit FNC1 */
            r.finished = true; r.has_info = true;
            return r;
        }
        sb_puti(&g->buffer, d2);
    }
    if (gd_is_numeric_to_alphanumeric_latch(g, g->pos)) {
        g->enc = ENC_ALPHA;
        g->pos += 4;
    }
    return r;
}

static BlockRes gd_parse_iso646_block(GenDec *g) {
    BlockRes r = {false, false, false, 0};
    while (gd_is_still_iso646(g, g->pos)) {
        int np; char v;
        gd_decode_iso646(g, g->pos, &np, &v);
        if (rss_hl_failed) return r;
        g->pos = np;
        if (v == '$') { r.finished = true; r.has_info = true; return r; }
        sb_putc(&g->buffer, v);
    }
    if (gd_is_alpha_or_646_to_numeric_latch(g, g->pos)) {
        g->pos += 3;
        g->enc = ENC_NUMERIC;
    } else if (gd_is_alpha_to_646_to_alpha_latch(g, g->pos)) {
        if (g->pos + 5 < gd_size(g)) g->pos += 5;
        else g->pos = gd_size(g);
        g->enc = ENC_ALPHA;
    }
    return r;
}

static BlockRes gd_parse_alpha_block(GenDec *g) {
    BlockRes r = {false, false, false, 0};
    while (gd_is_still_alpha(g, g->pos)) {
        int np; char v;
        gd_decode_alpha(g, g->pos, &np, &v);
        if (rss_hl_failed) return r;
        g->pos = np;
        if (v == '$') { r.finished = true; r.has_info = true; return r; }
        sb_putc(&g->buffer, v);
    }
    if (gd_is_alpha_or_646_to_numeric_latch(g, g->pos)) {
        g->pos += 3;
        g->enc = ENC_NUMERIC;
    } else if (gd_is_alpha_to_646_to_alpha_latch(g, g->pos)) {
        if (g->pos + 5 < gd_size(g)) g->pos += 5;
        else g->pos = gd_size(g);
        g->enc = ENC_ISO646;
    }
    return r;
}

static BlockRes gd_parse_blocks(GenDec *g) {
    BlockRes r = {false, false, false, 0};
    bool isFinished;
    do {
        int initialPosition = g->pos;
        if (g->enc == ENC_ALPHA)        r = gd_parse_alpha_block(g);
        else if (g->enc == ENC_ISO646)  r = gd_parse_iso646_block(g);
        else                            r = gd_parse_numeric_block(g);
        if (rss_hl_failed) return r;
        isFinished = r.finished;
        bool positionChanged = initialPosition != g->pos;
        if (!positionChanged && !isFinished) break;
    } while (!isFinished);
    return r;
}

/* decodeGeneralPurposeField: fills out_pos / out_str (malloc'd) / out_remaining.
 * Returns false (and sets rss_hl_failed) on error. */
static char *gd_decode_general_purpose_field(GenDec *g, int pos, const char *remaining,
                                             int *out_pos, bool *out_rem, int *out_rem_val) {
    sb_setlen(&g->buffer, 0);
    if (remaining) sb_puts(&g->buffer, remaining);
    g->pos = pos;

    BlockRes last = gd_parse_blocks(g);
    if (rss_hl_failed) return NULL;

    *out_pos = g->pos;
    if (last.has_info && last.remaining) { *out_rem = true; *out_rem_val = last.remaining_value; }
    else { *out_rem = false; *out_rem_val = 0; }

    char *s = (char *)malloc(g->buffer.len + 1);
    memcpy(s, g->buffer.s, g->buffer.len + 1);
    return s;
}

/* ── FieldParser ── */

/* returns true and fills variable/length out-params if key matches a table. */
static bool fp_two(const char *k, bool *variable, int *length) {
    struct { const char *k; bool v; int l; } t[] = {
        {"00",false,18},{"01",false,14},{"02",false,14},{"10",true,20},
        {"11",false,6},{"12",false,6},{"13",false,6},{"15",false,6},{"17",false,6},
        {"20",false,2},{"21",true,20},{"22",true,29},{"30",true,8},{"37",true,8},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (k[0]==t[i].k[0] && k[1]==t[i].k[1]) { *variable=t[i].v; *length=t[i].l; return true; }
    /* internal company codes 90..99 -> variable(30) */
    if (k[0]=='9' && k[1]>='0' && k[1]<='9') { *variable=true; *length=30; return true; }
    return false;
}

static bool fp_three(const char *k, bool *variable, int *length) {
    struct { const char *k; bool v; int l; } t[] = {
        {"240",true,30},{"241",true,30},{"242",true,6},{"250",true,30},{"251",true,30},
        {"253",true,17},{"254",true,20},{"400",true,30},{"401",true,30},{"402",false,17},
        {"403",true,30},{"410",false,13},{"411",false,13},{"412",false,13},{"413",false,13},
        {"414",false,13},{"420",true,20},{"421",true,15},{"422",false,3},{"423",true,15},
        {"424",false,3},{"425",false,3},{"426",false,3},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strncmp(k, t[i].k, 3)) { *variable=t[i].v; *length=t[i].l; return true; }
    return false;
}

/* keyed by first 3 digits; AI is 4 digits wide */
static bool fp_three_plus(const char *k3, bool *variable, int *length) {
    int n = (k3[0]-'0')*100 + (k3[1]-'0')*10 + (k3[2]-'0');
    if (k3[0]<'0'||k3[0]>'9'||k3[1]<'0'||k3[1]>'9'||k3[2]<'0'||k3[2]>'9') return false;
    if ((n>=310 && n<=316) || (n>=320 && n<=336) ||
        (n>=340 && n<=357) || (n>=360 && n<=369)) { *variable=false; *length=6; return true; }
    switch (n) {
        case 390: *variable=true; *length=15; return true;
        case 391: *variable=true; *length=18; return true;
        case 392: *variable=true; *length=15; return true;
        case 393: *variable=true; *length=18; return true;
        case 703: *variable=true; *length=30; return true;
        default: return false;
    }
}

static bool fp_four(const char *k, bool *variable, int *length) {
    struct { const char *k; bool v; int l; } t[] = {
        {"7001",false,13},{"7002",true,30},{"7003",false,10},
        {"8001",false,14},{"8002",true,20},{"8003",true,30},{"8004",true,30},
        {"8005",false,6},{"8006",false,18},{"8007",true,30},{"8008",true,12},
        {"8018",false,18},{"8020",true,25},{"8100",false,6},{"8101",false,10},
        {"8102",false,2},{"8110",true,70},{"8200",true,70},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strncmp(k, t[i].k, 4)) { *variable=t[i].v; *length=t[i].l; return true; }
    return false;
}

/* forward */
static char *fp_parse(const char *raw);

static char *fp_process_fixed(int aiSize, int fieldSize, const char *raw) {
    int rawlen = (int)strlen(raw);
    if (rawlen < aiSize) { rss_hl_failed = true; return NULL; }
    if (rawlen < aiSize + fieldSize) { rss_hl_failed = true; return NULL; }
    SB out; sb_init(&out);
    sb_putc(&out, '(');
    sb_putn(&out, raw, aiSize);
    sb_putc(&out, ')');
    sb_putn(&out, raw + aiSize, fieldSize);
    char *parsed = fp_parse(raw + aiSize + fieldSize);
    if (rss_hl_failed) { sb_free(&out); free(parsed); return NULL; }
    if (parsed) { sb_puts(&out, parsed); free(parsed); }
    return out.s; /* caller frees */
}

static char *fp_process_variable(int aiSize, int varFieldSize, const char *raw) {
    int rawlen = (int)strlen(raw);
    int maxSize = rawlen < aiSize + varFieldSize ? rawlen : aiSize + varFieldSize;
    SB out; sb_init(&out);
    sb_putc(&out, '(');
    sb_putn(&out, raw, aiSize);
    sb_putc(&out, ')');
    sb_putn(&out, raw + aiSize, maxSize - aiSize);
    char *parsed = fp_parse(raw + maxSize);
    if (rss_hl_failed) { sb_free(&out); free(parsed); return NULL; }
    if (parsed) { sb_puts(&out, parsed); free(parsed); }
    return out.s;
}

/* parseFieldsInGeneralPurpose. Returns malloc'd string, or NULL. NULL with
 * rss_hl_failed==false means "null" (empty input); NULL with the flag set
 * means NotFound. */
static char *fp_parse(const char *raw) {
    int len = (int)strlen(raw);
    if (len == 0) return NULL;
    if (len < 2) { rss_hl_failed = true; return NULL; }

    bool var; int flen;
    if (fp_two(raw, &var, &flen))
        return var ? fp_process_variable(2, flen, raw) : fp_process_fixed(2, flen, raw);

    if (len < 3) { rss_hl_failed = true; return NULL; }
    if (fp_three(raw, &var, &flen))
        return var ? fp_process_variable(3, flen, raw) : fp_process_fixed(3, flen, raw);

    if (len < 4) { rss_hl_failed = true; return NULL; }
    if (fp_three_plus(raw, &var, &flen))
        return var ? fp_process_variable(4, flen, raw) : fp_process_fixed(4, flen, raw);

    if (fp_four(raw, &var, &flen))
        return var ? fp_process_variable(4, flen, raw) : fp_process_fixed(4, flen, raw);

    rss_hl_failed = true;
    return NULL;
}

/* GeneralAppIdDecoder.decodeAllCodes — appends to buff. */
static void gd_decode_all_codes(GenDec *g, SB *buff, int initialPosition) {
    int currentPosition = initialPosition;
    char *remaining = NULL;
    for (;;) {
        int newPos; bool rem; int remVal;
        char *newString = gd_decode_general_purpose_field(g, currentPosition, remaining,
                                                          &newPos, &rem, &remVal);
        free(remaining); remaining = NULL;
        if (rss_hl_failed) { free(newString); return; }

        char *parsedFields = fp_parse(newString);
        if (rss_hl_failed) { free(newString); free(parsedFields); return; }
        if (parsedFields) { sb_puts(buff, parsedFields); free(parsedFields); }
        free(newString);

        if (rem) {
            char tmp[16]; snprintf(tmp, sizeof tmp, "%d", remVal);
            remaining = strdup(tmp);
        }

        if (currentPosition == newPos) break; /* no step forward */
        currentPosition = newPos;
    }
    free(remaining);
}

/* ── AI01 helper encoders ── */

static void ai_append_check_digit(SB *buf, int currentPos) {
    int checkDigit = 0;
    for (int i = 0; i < 13; i++) {
        int digit = buf->s[i + currentPos] - '0';
        checkDigit += (i & 1) == 0 ? 3 * digit : digit;
    }
    checkDigit = 10 - (checkDigit % 10);
    if (checkDigit == 10) checkDigit = 0;
    sb_puti(buf, checkDigit);
}

static void ai_encode_gtin_without_ai(GenDec *g, SB *buf, int currentPos, int initialBufferPosition) {
    for (int i = 0; i < 4; i++) {
        int block = extract_num(g->info, currentPos + 10 * i, 10);
        if (block / 100 == 0) sb_putc(buf, '0');
        if (block / 10 == 0)  sb_putc(buf, '0');
        sb_puti(buf, block);
    }
    ai_append_check_digit(buf, initialBufferPosition);
}

static void ai_encode_gtin(GenDec *g, SB *buf, int currentPos) {
    sb_puts(buf, "(01)");
    int initialPosition = buf->len;
    sb_putc(buf, '9');
    ai_encode_gtin_without_ai(g, buf, currentPos, initialPosition);
}

/* ── parseInformation dispatch (createDecoder) ──
 * Returns malloc'd decoded text, or NULL (with rss_hl_failed possibly set). */
static char *rss_high_level_decode(const BitArray *info) {
    rss_hl_failed = false;
    rss_hl_format = false;

    GenDec g;
    g.info = info;
    g.pos = 0;
    g.enc = ENC_NUMERIC;
    sb_init(&g.buffer);

    char *result = NULL;
    SB buf; sb_init(&buf);

    if (ba_get(info, 1)) {
        /* AI01AndOtherAIs: HEADER_SIZE = 1+1+2 = 4 */
        const int HEADER = 4;
        sb_puts(&buf, "(01)");
        int initialGtinPosition = buf.len;
        int firstGtinDigit = extract_num(info, HEADER, 4);
        sb_puti(&buf, firstGtinDigit);
        ai_encode_gtin_without_ai(&g, &buf, HEADER + 4, initialGtinPosition);
        gd_decode_all_codes(&g, &buf, HEADER + 44);
    } else if (!ba_get(info, 2)) {
        /* AnyAIDecoder: HEADER_SIZE = 2+1+2 = 5 */
        gd_decode_all_codes(&g, &buf, 5);
    } else {
        int four = extract_num(info, 1, 4);
        if (four == 4 || four == 5) {
            /* AI013x0xDecoder: HEADER=5, GTIN=40, WEIGHT=15, size==60 */
            if (info->size != 5 + 40 + 15) { rss_hl_failed = true; }
            else {
                ai_encode_gtin(&g, &buf, 5);
                int orig = extract_num(info, 5 + 40, 15);
                /* addWeightCode + checkWeight (per subclass) */
                int w;
                if (four == 4) {            /* AI013103: (3103), identity */
                    sb_puts(&buf, "(3103)");
                    w = orig;
                } else {                    /* AI01320x: (3202)/(3203), -10000 */
                    if (orig < 10000) { sb_puts(&buf, "(3202)"); w = orig; }
                    else              { sb_puts(&buf, "(3203)"); w = orig - 10000; }
                }
                int divisor = 100000;
                for (int i = 0; i < 5; i++) { if (w / divisor == 0) sb_putc(&buf, '0'); divisor /= 10; }
                sb_puti(&buf, w);
            }
        } else {
            int five = extract_num(info, 1, 5);
            if (five == 12 || five == 13) {
                /* AI01392x / AI01393x: HEADER=8, need size >= 8+40 */
                const int HEADER = 8;
                if (info->size < HEADER + 40) { rss_hl_failed = true; }
                else {
                    ai_encode_gtin(&g, &buf, HEADER);
                    int lastAIdigit = extract_num(info, HEADER + 40, 2);
                    if (five == 12) {
                        sb_puts(&buf, "(392"); sb_puti(&buf, lastAIdigit); sb_putc(&buf, ')');
                        int np; bool rem; int rv;
                        char *s = gd_decode_general_purpose_field(&g, HEADER + 40 + 2, NULL, &np, &rem, &rv);
                        if (!rss_hl_failed && s) sb_puts(&buf, s);
                        free(s);
                    } else {
                        sb_puts(&buf, "(393"); sb_puti(&buf, lastAIdigit); sb_putc(&buf, ')');
                        int firstThree = extract_num(info, HEADER + 40 + 2, 10);
                        if (firstThree / 100 == 0) sb_putc(&buf, '0');
                        if (firstThree / 10 == 0)  sb_putc(&buf, '0');
                        sb_puti(&buf, firstThree);
                        int np; bool rem; int rv;
                        char *s = gd_decode_general_purpose_field(&g, HEADER + 40 + 2 + 10, NULL, &np, &rem, &rv);
                        if (!rss_hl_failed && s) sb_puts(&buf, s);
                        free(s);
                    }
                }
            } else {
                int seven = extract_num(info, 1, 7);
                if (seven >= 56 && seven <= 63) {
                    /* AI013x0x1xDecoder: HEADER=8, WEIGHT=20, DATE=16, size==84 */
                    const int HEADER = 8, GTIN = 40, WEIGHT = 20, DATE = 16;
                    static const char *firstAI[8] = {"310","320","310","320","310","320","310","320"};
                    static const char *dateCode[8] = {"11","11","13","13","15","15","17","17"};
                    const char *fAI = firstAI[seven - 56];
                    const char *dCode = dateCode[seven - 56];
                    if (info->size != HEADER + GTIN + WEIGHT + DATE) { rss_hl_failed = true; }
                    else {
                        ai_encode_gtin(&g, &buf, HEADER);
                        /* encodeCompressedWeight(HEADER+GTIN, WEIGHT=20) */
                        int orig = extract_num(info, HEADER + GTIN, WEIGHT);
                        /* addWeightCode: "("+firstAI+(weight/100000)+")" */
                        sb_putc(&buf, '('); sb_puts(&buf, fAI);
                        sb_puti(&buf, orig / 100000); sb_putc(&buf, ')');
                        int w = orig % 100000;
                        int divisor = 100000;
                        for (int i = 0; i < 5; i++) { if (w / divisor == 0) sb_putc(&buf, '0'); divisor /= 10; }
                        sb_puti(&buf, w);
                        /* encodeCompressedDate(HEADER+GTIN+WEIGHT) */
                        int numericDate = extract_num(info, HEADER + GTIN + WEIGHT, DATE);
                        if (numericDate != 38400) {
                            sb_putc(&buf, '('); sb_puts(&buf, dCode); sb_putc(&buf, ')');
                            int day = numericDate % 32; numericDate /= 32;
                            int month = numericDate % 12 + 1; numericDate /= 12;
                            int year = numericDate;
                            if (year / 10 == 0) sb_putc(&buf, '0');  sb_puti(&buf, year);
                            if (month / 10 == 0) sb_putc(&buf, '0'); sb_puti(&buf, month);
                            if (day / 10 == 0) sb_putc(&buf, '0');   sb_puti(&buf, day);
                        }
                    }
                } else {
                    rss_hl_failed = true; rss_hl_format = true; /* unknown decoder (IllegalState) */
                }
            }
        }
    }

    if (!rss_hl_failed) {
        result = (char *)malloc(buf.len + 1);
        memcpy(result, buf.s, buf.len + 1);
    }
    sb_free(&buf);
    sb_free(&g.buffer);
    return rss_hl_failed ? NULL : result;
}

/* ════════════════════════ pair finding (decodeRow2pairs) ════════════════ */

/* BitArrayBuilder.buildBitArray over s_pairs[0..n). Returns a new BitArray. */
static BitArray *build_bit_array(const ExpPair *pairs, int n) {
    int charNumber = (n * 2) - 1;
    if (!pairs[n - 1].right.present) charNumber -= 1;
    int size = 12 * charNumber;
    BitArray *binary = ba_create(size);
    if (!binary) return NULL;
    int accPos = 0;

    int firstValue = pairs[0].right.value;
    for (int i = 11; i >= 0; i--) {
        if (firstValue & (1 << i)) ba_set(binary, accPos);
        accPos++;
    }
    for (int i = 1; i < n; i++) {
        int leftValue = pairs[i].left.value;
        for (int j = 11; j >= 0; j--) {
            if (leftValue & (1 << j)) ba_set(binary, accPos);
            accPos++;
        }
        if (pairs[i].right.present) {
            int rightValue = pairs[i].right.value;
            for (int j = 11; j >= 0; j--) {
                if (rightValue & (1 << j)) ba_set(binary, accPos);
                accPos++;
            }
        }
    }
    return binary;
}

/* RSSExpandedReader.checkChecksum over s_pairs[0..s_num_pairs) */
static bool check_checksum(void) {
    const ExpPair *firstPair = &s_pairs[0];
    const DataChar *checkCharacter = &firstPair->left;
    const DataChar *firstCharacter = &firstPair->right;
    if (!firstCharacter->present) return false;

    int checksum = firstCharacter->checksum_portion;
    int s = 2;
    for (int i = 1; i < s_num_pairs; i++) {
        checksum += s_pairs[i].left.checksum_portion;
        s++;
        if (s_pairs[i].right.present) {
            checksum += s_pairs[i].right.checksum_portion;
            s++;
        }
    }
    checksum %= 211;
    int checkCharacterValue = 211 * (s - 4) + checksum;
    return checkCharacterValue == checkCharacter->value;
}

static int get_next_second_bar(const BitArray *row, int initialPos) {
    int currentPos;
    if (ba_get(row, initialPos)) {
        currentPos = ba_next_unset(row, initialPos);
        currentPos = ba_next_set(row, currentPos);
    } else {
        currentPos = ba_next_set(row, initialPos);
        currentPos = ba_next_unset(row, currentPos);
    }
    return currentPos;
}

/* RSSExpandedReader.findNextPair — sets s_startEnd, returns false on NotFound */
static bool find_next_pair(const BitArray *row, int prev_count, int forcedOffset) {
    int *counters = s_decode_finder_counters;
    counters[0] = counters[1] = counters[2] = counters[3] = 0;
    int width = row->size;

    int rowOffset;
    if (forcedOffset >= 0) {
        rowOffset = forcedOffset;
    } else if (prev_count == 0) {
        rowOffset = 0;
    } else {
        rowOffset = s_pairs[prev_count - 1].finder.se[1];
    }
    bool searchingEvenPair = (prev_count % 2) != 0;
    if (s_start_from_even) searchingEvenPair = !searchingEvenPair;

    bool isWhite = false;
    while (rowOffset < width) {
        isWhite = !ba_get(row, rowOffset);
        if (!isWhite) break;
        rowOffset++;
    }

    int counterPosition = 0;
    int patternStart = rowOffset;
    for (int x = rowOffset; x < width; x++) {
        if (ba_get(row, x) != isWhite) {
            counters[counterPosition]++;
        } else {
            if (counterPosition == 3) {
                if (searchingEvenPair) reverse_counters(counters, 4);
                if (is_finder_pattern(counters)) {
                    s_startEnd[0] = patternStart;
                    s_startEnd[1] = x;
                    return true;
                }
                if (searchingEvenPair) reverse_counters(counters, 4);
                patternStart += counters[0] + counters[1];
                counters[0] = counters[2];
                counters[1] = counters[3];
                counters[2] = 0;
                counters[3] = 0;
                counterPosition--;
            } else {
                counterPosition++;
            }
            counters[counterPosition] = 1;
            isWhite = !isWhite;
        }
    }
    return false;
}

/* RSSExpandedReader.parseFoundFinderPattern — returns value or -1 (null) */
static int parse_found_finder_pattern(const BitArray *row, bool oddPattern, Finder *out) {
    int firstCounter, start, end;
    if (oddPattern) {
        int firstElementStart = s_startEnd[0] - 1;
        while (firstElementStart >= 0 && !ba_get(row, firstElementStart)) firstElementStart--;
        firstElementStart++;
        firstCounter = s_startEnd[0] - firstElementStart;
        start = firstElementStart;
        end = s_startEnd[1];
    } else {
        start = s_startEnd[0];
        end = ba_next_unset(row, s_startEnd[1] + 1);
        firstCounter = end - s_startEnd[1];
    }

    /* Make 'counters' hold 1-4: shift decode finder counters right by 1. */
    int counters[4];
    counters[1] = s_decode_finder_counters[0];
    counters[2] = s_decode_finder_counters[1];
    counters[3] = s_decode_finder_counters[2];
    counters[0] = firstCounter;

    int value = parse_finder_value(counters);
    if (value < 0) return -1;
    out->value = value;
    out->se[0] = start;
    out->se[1] = end;
    return value;
}

/* RSSExpandedReader.adjustOddEvenCounts — returns false on NotFound */
static bool adjust_odd_even_counts(int numModules) {
    int oddSum  = int_sum(s_odd_counts, 4);
    int evenSum = int_sum(s_even_counts, 4);

    bool incrementOdd = false, decrementOdd = false;
    bool incrementEven = false, decrementEven = false;

    if (oddSum > 13) decrementOdd = true;
    else if (oddSum < 4) incrementOdd = true;
    if (evenSum > 13) decrementEven = true;
    else if (evenSum < 4) incrementEven = true;

    int mismatch = oddSum + evenSum - numModules;
    bool oddParityBad = (oddSum & 1) == 1;
    bool evenParityBad = (evenSum & 1) == 0;
    switch (mismatch) {
        case 1:
            if (oddParityBad) { if (evenParityBad) return false; decrementOdd = true; }
            else { if (!evenParityBad) return false; decrementEven = true; }
            break;
        case -1:
            if (oddParityBad) { if (evenParityBad) return false; incrementOdd = true; }
            else { if (!evenParityBad) return false; incrementEven = true; }
            break;
        case 0:
            if (oddParityBad) {
                if (!evenParityBad) return false;
                if (oddSum < evenSum) { incrementOdd = true; decrementEven = true; }
                else { decrementOdd = true; incrementEven = true; }
            } else {
                if (evenParityBad) return false;
            }
            break;
        default:
            return false;
    }

    if (incrementOdd) { if (decrementOdd) return false; rss_increment(s_odd_counts, s_odd_rerr, 4); }
    if (decrementOdd) rss_decrement(s_odd_counts, s_odd_rerr, 4);
    /* NOTE: faithful to Java 3.5.2 — incrementEven uses the ODD rounding errors. */
    if (incrementEven) { if (decrementEven) return false; rss_increment(s_even_counts, s_odd_rerr, 4); }
    if (decrementEven) rss_decrement(s_even_counts, s_even_rerr, 4);
    return true;
}

static bool is_not_a1_left(const Finder *pattern, bool isOddPattern, bool leftChar) {
    return !(pattern->value == 0 && isOddPattern && leftChar);
}

/* RSSExpandedReader.decodeDataCharacter — returns false on NotFound */
static bool decode_data_character(const BitArray *row, const Finder *pattern,
                                  bool isOddPattern, bool leftChar, DataChar *out) {
    int *counters = s_data_char_counters;
    for (int i = 0; i < 8; i++) counters[i] = 0;

    if (leftChar) {
        if (!record_pattern_in_reverse(row, pattern->se[0], counters, 8)) return false;
    } else {
        if (!record_pattern(row, pattern->se[1], counters, 8)) return false;
        for (int i = 0, j = 7; i < j; i++, j--) {
            int t = counters[i]; counters[i] = counters[j]; counters[j] = t;
        }
    }

    int numModules = 17;
    float elementWidth = int_sum(counters, 8) / (float)numModules;
    float expectedElementWidth = (pattern->se[1] - pattern->se[0]) / 15.0f;
    if (fabsf(elementWidth - expectedElementWidth) / expectedElementWidth > 0.3f) return false;

    for (int i = 0; i < 8; i++) {
        float value = 1.0f * counters[i] / elementWidth;
        int count = (int)(value + 0.5f);
        if (count < 1) {
            if (value < 0.3f) return false;
            count = 1;
        } else if (count > 8) {
            if (value > 8.7f) return false;
            count = 8;
        }
        int offset = i / 2;
        if ((i & 1) == 0) { s_odd_counts[offset] = count; s_odd_rerr[offset] = value - count; }
        else              { s_even_counts[offset] = count; s_even_rerr[offset] = value - count; }
    }

    if (!adjust_odd_even_counts(numModules)) return false;

    int weightRowNumber = 4 * pattern->value + (isOddPattern ? 0 : 2) + (leftChar ? 0 : 1) - 1;

    int oddSum = 0, oddChecksum = 0;
    for (int i = 3; i >= 0; i--) {
        if (is_not_a1_left(pattern, isOddPattern, leftChar)) {
            oddChecksum += s_odd_counts[i] * WEIGHTS[weightRowNumber][2 * i];
        }
        oddSum += s_odd_counts[i];
    }
    int evenChecksum = 0;
    for (int i = 3; i >= 0; i--) {
        if (is_not_a1_left(pattern, isOddPattern, leftChar)) {
            evenChecksum += s_even_counts[i] * WEIGHTS[weightRowNumber][2 * i + 1];
        }
    }
    int checksumPortion = oddChecksum + evenChecksum;

    if ((oddSum & 1) != 0 || oddSum > 13 || oddSum < 4) return false;

    int group = (13 - oddSum) / 2;
    int oddWidest = SYMBOL_WIDEST[group];
    int evenWidest = 9 - oddWidest;
    int vOdd = rss_get_value(s_odd_counts, 4, oddWidest, true);
    int vEven = rss_get_value(s_even_counts, 4, evenWidest, false);
    int tEven = EVEN_TOTAL_SUBSET[group];
    int gSum = GSUM[group];
    int value = vOdd * tEven + vEven + gSum;

    out->value = value;
    out->checksum_portion = checksumPortion;
    out->present = true;
    return true;
}

/* RSSExpandedReader.retrieveNextPair — appends to s_pairs; returns false (NotFound) */
static bool retrieve_next_pair(const BitArray *row, int prev_count, ExpPair *out) {
    bool isOddPattern = (prev_count % 2) == 0;
    if (s_start_from_even) isOddPattern = !isOddPattern;

    Finder pattern;
    bool keepFinding = true;
    int forcedOffset = -1;
    do {
        if (!find_next_pair(row, prev_count, forcedOffset)) return false;
        if (parse_found_finder_pattern(row, isOddPattern, &pattern) < 0) {
            forcedOffset = get_next_second_bar(row, s_startEnd[0]);
        } else {
            keepFinding = false;
        }
    } while (keepFinding);

    DataChar leftChar;
    if (!decode_data_character(row, &pattern, isOddPattern, true, &leftChar)) return false;

    if (prev_count > 0 && !s_pairs[prev_count - 1].right.present) {
        /* previous pair mustBeLast() */
        return false;
    }

    DataChar rightChar;
    if (!decode_data_character(row, &pattern, isOddPattern, false, &rightChar)) {
        rightChar.present = false;
        rightChar.value = 0;
        rightChar.checksum_portion = 0;
    }

    out->left = leftChar;
    out->right = rightChar;
    out->finder = pattern;
    return true;
}

/* ════════════════════════ stacked row combining ════════════════════════ */
/* (added in Phase 4 Task 4) */

static const int FINDER_PATTERN_SEQUENCES[10][11] = {
    {0,0},
    {0,1,1},
    {0,2,1,3},
    {0,4,1,3,2},
    {0,4,1,3,3,5},
    {0,4,1,3,4,5,5},
    {0,0,1,1,2,2,3,3},
    {0,0,1,1,2,2,3,4,4},
    {0,0,1,1,2,2,3,4,5,5},
    {0,0,1,1,2,3,3,4,4,5,5},
};
static const int FINDER_PATTERN_SEQUENCE_LEN[10] = {2,3,4,5,6,7,8,9,10,11};

static bool pair_equals(const ExpPair *a, const ExpPair *b) {
    /* DataCharacter.equals: value && checksumPortion; null-aware. */
    if (a->left.present != b->left.present) return false;
    if (a->left.present && (a->left.value != b->left.value ||
                            a->left.checksum_portion != b->left.checksum_portion)) return false;
    if (a->right.present != b->right.present) return false;
    if (a->right.present && (a->right.value != b->right.value ||
                             a->right.checksum_portion != b->right.checksum_portion)) return false;
    /* FinderPattern.equals: value only */
    return a->finder.value == b->finder.value;
}

/* ExpandedRow.equals / isEquivalent: same pairs, same order */
static bool pairs_equal_list(const ExpPair *a, int na, const ExpPair *b, int nb) {
    if (na != nb) return false;
    for (int i = 0; i < na; i++)
        if (!pair_equals(&a[i], &b[i])) return false;
    return true;
}

/* isPartialRow: returns true when one of the rows already contains all `pairs` */
static bool is_partial_row(const ExpPair *pairs, int npairs) {
    for (int r = 0; r < s_num_rows; r++) {
        bool allFound = true;
        for (int i = 0; i < npairs; i++) {
            bool found = false;
            for (int j = 0; j < s_rows[r].num_pairs; j++) {
                if (pair_equals(&pairs[i], &s_rows[r].pairs[j])) { found = true; break; }
            }
            if (!found) { allFound = false; break; }
        }
        if (allFound) return true;
    }
    return false;
}

/* removePartialRows: remove rows whose pairs are all contained in `pairs` */
static void remove_partial_rows(const ExpPair *pairs, int npairs) {
    int w = 0;
    for (int r = 0; r < s_num_rows; r++) {
        bool remove = false;
        if (s_rows[r].num_pairs != npairs) {
            bool allFound = true;
            for (int j = 0; j < s_rows[r].num_pairs; j++) {
                bool found = false;
                for (int i = 0; i < npairs; i++) {
                    if (pair_equals(&s_rows[r].pairs[j], &pairs[i])) { found = true; break; }
                }
                if (!found) { allFound = false; break; }
            }
            remove = allFound;
        }
        if (!remove) {
            if (w != r) s_rows[w] = s_rows[r];
            w++;
        }
    }
    s_num_rows = w;
}

/* RSSExpandedReader.storeRow — uses current s_pairs[0..s_num_pairs) */
static void store_row(int rowNumber) {
    int insertPos = 0;
    bool prevIsSame = false, nextIsSame = false;
    while (insertPos < s_num_rows) {
        if (s_rows[insertPos].row_number > rowNumber) {
            nextIsSame = pairs_equal_list(s_rows[insertPos].pairs, s_rows[insertPos].num_pairs,
                                          s_pairs, s_num_pairs);
            break;
        }
        prevIsSame = pairs_equal_list(s_rows[insertPos].pairs, s_rows[insertPos].num_pairs,
                                      s_pairs, s_num_pairs);
        insertPos++;
    }
    if (nextIsSame || prevIsSame) return;

    if (is_partial_row(s_pairs, s_num_pairs)) return;

    if (s_num_rows >= RSS_ROWS_CAP) return; /* safety; Java list is unbounded */

    /* insert new ExpandedRow at insertPos */
    for (int i = s_num_rows; i > insertPos; i--) s_rows[i] = s_rows[i - 1];
    ExpRow *nr = &s_rows[insertPos];
    nr->num_pairs = s_num_pairs;
    for (int i = 0; i < s_num_pairs; i++) nr->pairs[i] = s_pairs[i];
    nr->row_number = rowNumber;
    s_num_rows++;

    remove_partial_rows(nr->pairs, nr->num_pairs);
}

/* isValidSequence over s_pairs[0..s_num_pairs) */
static bool is_valid_sequence(void) {
    for (int sIdx = 0; sIdx < 10; sIdx++) {
        int slen = FINDER_PATTERN_SEQUENCE_LEN[sIdx];
        if (s_num_pairs <= slen) {
            bool stop = true;
            for (int j = 0; j < s_num_pairs; j++) {
                if (s_pairs[j].finder.value != FINDER_PATTERN_SEQUENCES[sIdx][j]) { stop = false; break; }
            }
            if (stop) return true;
        }
    }
    return false;
}

/* recursive checkRows(collectedRows, currentRow). collected[] holds row indices.
 * Returns true if a valid combination passing the checksum was found; on
 * success s_pairs holds the winning pair sequence. */
static bool check_rows_rec(int *collected, int ncollected, int currentRow) {
    for (int i = currentRow; i < s_num_rows; i++) {
        /* this.pairs.clear(); add collected rows' pairs then row i's pairs */
        s_num_pairs = 0;
        for (int c = 0; c < ncollected; c++) {
            ExpRow *cr = &s_rows[collected[c]];
            for (int p = 0; p < cr->num_pairs && s_num_pairs < RSS_PAIRS_CAP; p++)
                s_pairs[s_num_pairs++] = cr->pairs[p];
        }
        ExpRow *row = &s_rows[i];
        for (int p = 0; p < row->num_pairs && s_num_pairs < RSS_PAIRS_CAP; p++)
            s_pairs[s_num_pairs++] = row->pairs[p];

        if (is_valid_sequence()) {
            if (check_checksum()) return true;
            collected[ncollected] = i;
            if (check_rows_rec(collected, ncollected + 1, i + 1)) return true;
        }
    }
    return false;
}

static void reverse_rows(void) {
    for (int i = 0; i < s_num_rows / 2; i++) {
        ExpRow tmp = s_rows[i];
        s_rows[i] = s_rows[s_num_rows - 1 - i];
        s_rows[s_num_rows - 1 - i] = tmp;
    }
}

/* RSSExpandedReader.checkRows(boolean reverse). Returns true on success
 * (s_pairs holds the winning sequence). */
static bool check_rows(bool reverse) {
    if (s_num_rows > 25) { s_num_rows = 0; return false; }
    s_num_pairs = 0;
    if (reverse) reverse_rows();

    int collected[RSS_ROWS_CAP];
    bool ok = check_rows_rec(collected, 0, 0);

    if (reverse) reverse_rows();
    return ok;
}

/* RSSExpandedReader.decodeRow2pairs — fills s_pairs and returns true on
 * success (either linear checksum or a stacked combination). */
static bool decode_row_to_pairs(const BitArray *row, int rowNumber) {
    s_num_pairs = 0;
    bool done = false;
    while (!done) {
        if (s_num_pairs >= RSS_PAIRS_CAP) { done = true; break; }
        ExpPair pair;
        if (retrieve_next_pair(row, s_num_pairs, &pair)) {
            s_pairs[s_num_pairs++] = pair;
        } else {
            if (s_num_pairs == 0) return false; /* NotFound */
            done = true;
        }
    }

    if (check_checksum()) return true;

    bool tryStackedDecode = s_num_rows > 0;
    store_row(rowNumber);
    if (tryStackedDecode) {
        if (check_rows(false)) return true;
        if (check_rows(true)) return true;
    }
    return false;
}

/* constructResult: build bit array over s_pairs[0..s_num_pairs), run the GS1
 * high-level decode. *status: 0=ok, 1=NotFound (retry allowed), 2=Format. */
static DecodeResult *construct_result(int *status) {
    BitArray *binary = build_bit_array(s_pairs, s_num_pairs);
    if (!binary) { *status = 1; return NULL; }
    char *text = rss_high_level_decode(binary);
    bool isFormat = rss_hl_format;
    ba_free(binary);
    if (!text) {
        /* parseInformation threw. Java retries the even pass only on
         * NotFoundException; FormatException/IllegalState aborts the row. */
        *status = isFormat ? 2 : 1;
        return NULL;
    }
    *status = 0;
    DecodeResult *r = result_create(FORMAT_RSS_EXPANDED, text);
    free(text);
    return r;
}

/* ════════════════════════ public row decoders ═══════════════════════════ */

/* ══════════════════════════ RSS-14 (RSS14Reader) ════════════════════════ */
/*
 * Faithful port of com.google.zxing.oned.rss.RSS14Reader (ZXing 3.5.2). Reuses
 * the AbstractRSSReader primitives already in this file (is_finder_pattern,
 * rss_get_value, rss_increment/decrement, record_pattern_in_reverse). RSS-14 is
 * distinct from RSS Expanded: a 9-entry finder table, outside/inside data
 * characters of 16/15 modules (vs Expanded's 17), and its own subset/GSUM
 * tables. Each row yields a left pair and a right pair (the latter from the
 * reversed row); a pair is only trusted once seen on >1 row (getCount() > 1),
 * so the accumulators persist across the per-image row scan and are cleared by
 * decode_rss_reset() / rss14_reset().
 */

static const int FINDER_PATTERNS_14[9][4] = {
    {3, 8, 2, 1}, {3, 5, 5, 1}, {3, 3, 7, 1},
    {3, 1, 9, 1}, {2, 7, 4, 1}, {2, 5, 6, 1},
    {2, 3, 8, 1}, {1, 5, 7, 1}, {1, 3, 9, 1},
};

static const int OUTSIDE_EVEN_TOTAL_SUBSET[5] = {1, 10, 34, 70, 126};
static const int INSIDE_ODD_TOTAL_SUBSET[4]   = {4, 20, 48, 81};
static const int OUTSIDE_GSUM[5]              = {0, 161, 961, 2015, 2715};
static const int INSIDE_GSUM[4]               = {0, 336, 1036, 1516};
static const int OUTSIDE_ODD_WIDEST[5]        = {8, 6, 4, 3, 1};
static const int INSIDE_ODD_WIDEST[4]         = {2, 4, 6, 8};

typedef struct {
    int  value;
    int  checksum_portion;
    int  finder_value;
    int  count;
    bool present;
} Pair14;

#define RSS14_PAIRS_CAP 16
static Pair14 s_left_pairs[RSS14_PAIRS_CAP];
static Pair14 s_right_pairs[RSS14_PAIRS_CAP];
static int    s_num_left_pairs;
static int    s_num_right_pairs;

static void rss14_reset(void) {
    s_num_left_pairs = 0;
    s_num_right_pairs = 0;
}

/* AbstractRSSReader.parseFinderValue with the RSS-14 (9-entry) finder table. */
static int parse_finder_value_14(const int *counters) {
    for (int v = 0; v < 9; v++) {
        if (pattern_match_variance(counters, FINDER_PATTERNS_14[v], 4,
                                   RSS_MAX_INDIVIDUAL_VARIANCE) < RSS_MAX_AVG_VARIANCE) {
            return v;
        }
    }
    return -1;
}

/* RSS14Reader.findFinderPattern — sets s_startEnd, returns false on NotFound. */
static bool find_finder_pattern_14(const BitArray *row, bool right) {
    int *counters = s_decode_finder_counters;
    counters[0] = counters[1] = counters[2] = counters[3] = 0;

    int width = row->size;
    bool isWhite = false;
    int rowOffset = 0;
    while (rowOffset < width) {
        isWhite = !ba_get(row, rowOffset);
        if (right == isWhite) break;
        rowOffset++;
    }

    int counterPosition = 0;
    int patternStart = rowOffset;
    for (int x = rowOffset; x < width; x++) {
        if (ba_get(row, x) != isWhite) {
            counters[counterPosition]++;
        } else {
            if (counterPosition == 3) {
                if (is_finder_pattern(counters)) {
                    s_startEnd[0] = patternStart;
                    s_startEnd[1] = x;
                    return true;
                }
                patternStart += counters[0] + counters[1];
                counters[0] = counters[2];
                counters[1] = counters[3];
                counters[2] = 0;
                counters[3] = 0;
                counterPosition--;
            } else {
                counterPosition++;
            }
            counters[counterPosition] = 1;
            isWhite = !isWhite;
        }
    }
    return false;
}

/* RSS14Reader.parseFoundFinderPattern — fills *out (value, se), false on fail.
 * getStartEnd() is {firstElementStart, startEnd[1]} in current-row coordinates;
 * the right-side coordinate flip only affects result points, so it is omitted. */
static bool parse_found_finder_pattern_14(const BitArray *row, Finder *out) {
    bool firstIsBlack = ba_get(row, s_startEnd[0]);
    int firstElementStart = s_startEnd[0] - 1;
    while (firstElementStart >= 0 &&
           firstIsBlack != ba_get(row, firstElementStart)) {
        firstElementStart--;
    }
    firstElementStart++;
    int firstCounter = s_startEnd[0] - firstElementStart;

    /* Shift decode finder counters right by one; counters[0] = firstCounter. */
    int counters[4];
    counters[1] = s_decode_finder_counters[0];
    counters[2] = s_decode_finder_counters[1];
    counters[3] = s_decode_finder_counters[2];
    counters[0] = firstCounter;

    int value = parse_finder_value_14(counters);
    if (value < 0) return false;
    out->value = value;
    out->se[0] = firstElementStart;
    out->se[1] = s_startEnd[1];
    return true;
}

/* RSS14Reader.adjustOddEvenCounts — returns false on NotFound. */
static bool adjust_odd_even_counts_14(bool outsideChar, int numModules) {
    int oddSum  = int_sum(s_odd_counts, 4);
    int evenSum = int_sum(s_even_counts, 4);

    bool incrementOdd = false, decrementOdd = false;
    bool incrementEven = false, decrementEven = false;

    if (outsideChar) {
        if (oddSum > 12) decrementOdd = true;
        else if (oddSum < 4) incrementOdd = true;
        if (evenSum > 12) decrementEven = true;
        else if (evenSum < 4) incrementEven = true;
    } else {
        if (oddSum > 11) decrementOdd = true;
        else if (oddSum < 5) incrementOdd = true;
        if (evenSum > 10) decrementEven = true;
        else if (evenSum < 4) incrementEven = true;
    }

    int mismatch = oddSum + evenSum - numModules;
    bool oddParityBad  = (oddSum & 1) == (outsideChar ? 1 : 0);
    bool evenParityBad = (evenSum & 1) == 1;
    switch (mismatch) {
        case 1:
            if (oddParityBad) { if (evenParityBad) return false; decrementOdd = true; }
            else { if (!evenParityBad) return false; decrementEven = true; }
            break;
        case -1:
            if (oddParityBad) { if (evenParityBad) return false; incrementOdd = true; }
            else { if (!evenParityBad) return false; incrementEven = true; }
            break;
        case 0:
            if (oddParityBad) {
                if (!evenParityBad) return false;
                if (oddSum < evenSum) { incrementOdd = true; decrementEven = true; }
                else { decrementOdd = true; incrementEven = true; }
            } else {
                if (evenParityBad) return false;
            }
            break;
        default:
            return false;
    }

    if (incrementOdd) { if (decrementOdd) return false; rss_increment(s_odd_counts, s_odd_rerr, 4); }
    if (decrementOdd) rss_decrement(s_odd_counts, s_odd_rerr, 4);
    if (incrementEven) { if (decrementEven) return false; rss_increment(s_even_counts, s_even_rerr, 4); }
    if (decrementEven) rss_decrement(s_even_counts, s_even_rerr, 4);
    return true;
}

/* RSS14Reader.decodeDataCharacter — fills value and checksum, false on NotFound. */
static bool decode_data_character_14(const BitArray *row, const Finder *pattern,
                                     bool outsideChar, int *out_value, int *out_checksum) {
    int *counters = s_data_char_counters;
    for (int i = 0; i < 8; i++) counters[i] = 0;

    if (outsideChar) {
        if (!record_pattern_in_reverse(row, pattern->se[0], counters, 8)) return false;
    } else {
        if (!record_pattern(row, pattern->se[1], counters, 8)) return false;
        for (int i = 0, j = 7; i < j; i++, j--) {
            int t = counters[i]; counters[i] = counters[j]; counters[j] = t;
        }
    }

    int numModules = outsideChar ? 16 : 15;
    float elementWidth = int_sum(counters, 8) / (float)numModules;

    for (int i = 0; i < 8; i++) {
        float value = (float)counters[i] / elementWidth;
        int count = (int)(value + 0.5f);
        if (count < 1) count = 1;
        else if (count > 8) count = 8;
        int offset = i >> 1;
        if ((i & 1) == 0) { s_odd_counts[offset] = count; s_odd_rerr[offset] = value - count; }
        else              { s_even_counts[offset] = count; s_even_rerr[offset] = value - count; }
    }

    if (!adjust_odd_even_counts_14(outsideChar, numModules)) return false;

    int oddSum = 0, oddChecksum = 0;
    for (int i = 3; i >= 0; i--) { oddChecksum *= 9; oddChecksum += s_odd_counts[i]; oddSum += s_odd_counts[i]; }
    int evenSum = 0, evenChecksum = 0;
    for (int i = 3; i >= 0; i--) { evenChecksum *= 9; evenChecksum += s_even_counts[i]; evenSum += s_even_counts[i]; }
    int checksumPortion = oddChecksum + 3 * evenChecksum;

    if (outsideChar) {
        if ((oddSum & 1) != 0 || oddSum > 12 || oddSum < 4) return false;
        int group = (12 - oddSum) / 2;
        int oddWidest = OUTSIDE_ODD_WIDEST[group];
        int evenWidest = 9 - oddWidest;
        int vOdd  = rss_get_value(s_odd_counts, 4, oddWidest, false);
        int vEven = rss_get_value(s_even_counts, 4, evenWidest, true);
        int tEven = OUTSIDE_EVEN_TOTAL_SUBSET[group];
        int gSum  = OUTSIDE_GSUM[group];
        *out_value = vOdd * tEven + vEven + gSum;
    } else {
        if ((evenSum & 1) != 0 || evenSum > 10 || evenSum < 4) return false;
        int group = (10 - evenSum) / 2;
        int oddWidest = INSIDE_ODD_WIDEST[group];
        int evenWidest = 9 - oddWidest;
        int vOdd  = rss_get_value(s_odd_counts, 4, oddWidest, true);
        int vEven = rss_get_value(s_even_counts, 4, evenWidest, false);
        int tOdd  = INSIDE_ODD_TOTAL_SUBSET[group];
        int gSum  = INSIDE_GSUM[group];
        *out_value = vEven * tOdd + vOdd + gSum;
    }
    *out_checksum = checksumPortion;
    return true;
}

/* RSS14Reader.decodePair — fills *out, false on NotFound. */
static bool decode_pair_14(const BitArray *row, bool right, Pair14 *out) {
    if (!find_finder_pattern_14(row, right)) return false;
    Finder pattern;
    if (!parse_found_finder_pattern_14(row, &pattern)) return false;

    int ov, oc, iv, ic;
    if (!decode_data_character_14(row, &pattern, true, &ov, &oc)) return false;
    if (!decode_data_character_14(row, &pattern, false, &iv, &ic)) return false;

    out->value = 1597 * ov + iv;
    out->checksum_portion = oc + 4 * ic;
    out->finder_value = pattern.value;
    return true;
}

/* RSS14Reader.addOrTally: tally by value, or append a new candidate pair. */
static void add_or_tally_14(Pair14 *arr, int *n, const Pair14 *pair) {
    if (!pair->present) return;
    for (int i = 0; i < *n; i++) {
        if (arr[i].value == pair->value) { arr[i].count++; return; }
    }
    if (*n < RSS14_PAIRS_CAP) {
        arr[*n] = *pair;
        arr[*n].count = 1;
        (*n)++;
    }
}

/* RSS14Reader.checkChecksum */
static bool check_checksum_14(const Pair14 *left, const Pair14 *right) {
    int checkValue = (left->checksum_portion + 16 * right->checksum_portion) % 79;
    int target = 9 * left->finder_value + right->finder_value;
    if (target > 72) target--;
    if (target > 8) target--;
    return checkValue == target;
}

/* RSS14Reader.constructResult: 13-digit GTIN from the paired values + check digit. */
static DecodeResult *construct_result_14(const Pair14 *left, const Pair14 *right) {
    long long symbolValue = 4537077LL * left->value + right->value;
    char text[24];
    int tlen = snprintf(text, sizeof text, "%lld", symbolValue);
    if (tlen > 13) return NULL;

    char buffer[16];
    int bi = 0;
    for (int i = 13 - tlen; i > 0; i--) buffer[bi++] = '0';
    memcpy(buffer + bi, text, (size_t)tlen); bi += tlen;   /* bi == 13 */

    int checkDigit = 0;
    for (int i = 0; i < 13; i++) {
        int d = buffer[i] - '0';
        checkDigit += ((i & 1) == 0) ? 3 * d : d;
    }
    checkDigit = 10 - (checkDigit % 10);
    if (checkDigit == 10) checkDigit = 0;
    buffer[13] = (char)('0' + checkDigit);
    buffer[14] = '\0';
    return result_create(FORMAT_RSS_14, buffer);
}

DecodeResult *decode_rss14_row(int row_number, const BitArray *row) {
    (void)row_number;

    Pair14 left;
    left.present = decode_pair_14(row, false, &left);
    add_or_tally_14(s_left_pairs, &s_num_left_pairs, &left);

    /* Right pair is decoded on the reversed row. Java's RSS14Reader.decodeRow
     * does row.reverse() in place and reverses back afterwards — no per-row
     * allocation. Mirror that (the const row is restored before return, and the
     * caller reuses it unchanged) rather than allocating a reversed copy each
     * call, which would add ~1.9M spurious mallocs across the corpus scan. */
    BitArray *mut = (BitArray *)row;
    ba_reverse(mut);
    Pair14 right;
    right.present = decode_pair_14(mut, true, &right);
    ba_reverse(mut);
    add_or_tally_14(s_right_pairs, &s_num_right_pairs, &right);

    for (int li = 0; li < s_num_left_pairs; li++) {
        if (s_left_pairs[li].count <= 1) continue;
        for (int ri = 0; ri < s_num_right_pairs; ri++) {
            if (s_right_pairs[ri].count <= 1) continue;
            if (check_checksum_14(&s_left_pairs[li], &s_right_pairs[ri]))
                return construct_result_14(&s_left_pairs[li], &s_right_pairs[ri]);
        }
    }
    return NULL;
}

/* RSSExpandedReader.decodeRow */
DecodeResult *decode_rss_expanded_row(int row_number, const BitArray *row) {
    /* attempt 1: startFromEven = false */
    s_num_pairs = 0;
    s_start_from_even = false;
    if (decode_row_to_pairs(row, row_number)) {
        int status;
        DecodeResult *r = construct_result(&status);
        if (status == 0) return r;
        if (status == 2) return NULL; /* Format: do not retry even pass */
        /* status == 1 (NotFound): fall through to even attempt */
    }

    /* attempt 2: startFromEven = true */
    s_num_pairs = 0;
    s_start_from_even = true;
    if (decode_row_to_pairs(row, row_number)) {
        int status;
        DecodeResult *r = construct_result(&status);
        if (status == 0) return r;
        return NULL;
    }
    return NULL;
}
