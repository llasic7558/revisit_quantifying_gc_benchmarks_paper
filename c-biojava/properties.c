#include "biojava.h"
#include "constraints.h"
#include <math.h>
#include <string.h>

static inline int ord(char c) { return (c >= 'A' && c <= 'Z') ? c - 'A' : -1; }

/* Canonical 20 AA membership: returns 0..19 in CANONICAL_AA, or -1. */
static int canonical_index(char c) {
    const char *p = strchr(CANONICAL_AA, c);
    return p ? (int)(p - CANONICAL_AA) : -1;
}

/* Number of canonical AAs in the sequence -- denominator for composition,
 * hydropathy, instability, aliphatic. Mirrors
 *   string.length() - Utils.getNumberOfInvalidChar(string, null, true)
 */
static long canonical_count(const ProteinSeq *s) {
    long n = 0;
    for (size_t i = 0; i < s->length; i++) {
        if (canonical_index(s->residues[i]) >= 0) n++;
    }
    return n;
}

/* count[26] of all A-Z chars in seq (used by net charge / pI). */
static void count_az(const ProteinSeq *s, int out[26]) {
    memset(out, 0, 26 * sizeof(int));
    for (size_t i = 0; i < s->length; i++) {
        int o = ord(s->residues[i]);
        if (o >= 0) out[o]++;
    }
}

/* ── Molecular weight ────────────────────────────────────────────
 * Iterate full seq; sum aa_mass[c] for any A-Z (non-canonical entries are 0).
 * Add WATER_MASS only if sum > 0.
 */
static double compute_mol_weight(const ProteinSeq *s) {
    double sum = 0.0;
    for (size_t i = 0; i < s->length; i++) {
        int o = ord(s->residues[i]);
        if (o >= 0) sum += aa_mass[o];
    }
    if (sum == 0.0) return 0.0;
    return sum + WATER_MASS;
}

/* ── Extinction coefficient ─────────────────────────────────────── */
static void compute_extinction(const ProteinSeq *s, double *ext_true, double *ext_false) {
    int nW = 0, nY = 0, nC = 0;
    for (size_t i = 0; i < s->length; i++) {
        switch (s->residues[i]) {
            case 'W': nW++; break;
            case 'Y': nY++; break;
            case 'C': nC++; break;
        }
    }
    *ext_true  = (double) nY * EXT_Y + (double) nW * EXT_W;
    *ext_false = *ext_true + (double)(nC / 2) * EXT_C;
}

/* ── Aliphatic index ─────────────────────────────────────────────
 *   100*X_A + 2.9*100*X_V + 3.9*(100*X_I + 100*X_L)
 * with X_x = count_x / canonical_count.
 */
static double compute_aliphatic(const ProteinSeq *s) {
    long L = canonical_count(s);
    if (L == 0) return 0.0;
    long A = 0, V = 0, I = 0, Lc = 0;
    for (size_t i = 0; i < s->length; i++) {
        switch (s->residues[i]) {
            case 'A': A++; break;
            case 'V': V++; break;
            case 'I': I++; break;
            case 'L': Lc++; break;
        }
    }
    double Ld = (double) L;
    return 100.0 * A / Ld
         + 2.9 * 100.0 * V / Ld
         + 3.9 * (100.0 * I / Ld + 100.0 * Lc / Ld);
}

/* ── GRAVY ──────────────────────────────────────────────────────
 * Sum aa_hydropathy[c] for canonical AAs only, divided by canonical_count.
 */
static double compute_hydropathy(const ProteinSeq *s) {
    double sum = 0.0;
    long count = 0;
    for (size_t i = 0; i < s->length; i++) {
        if (canonical_index(s->residues[i]) >= 0) {
            sum += aa_hydropathy[s->residues[i] - 'A'];
            count++;
        }
    }
    if (count == 0) return 0.0;
    return sum / (double) count;
}

/* ── Composition ────────────────────────────────────────────────
 * Count canonical AAs by CANONICAL_AA index, divide by canonical_count.
 */
static void compute_composition(const ProteinSeq *s, double out[20]) {
    long counts[20] = {0};
    long L = 0;
    for (size_t i = 0; i < s->length; i++) {
        int idx = canonical_index(s->residues[i]);
        if (idx >= 0) { counts[idx]++; L++; }
    }
    for (int i = 0; i < 20; i++) out[i] = L > 0 ? (double) counts[i] / (double) L : 0.0;
}

/* ── Instability ────────────────────────────────────────────────
 * sum = Σ over consecutive pairs (i, i+1) of diwv[ci(s[i])][ci(s[i+1])]
 *       skipping pairs with non-canonical chars.
 * L = canonical_count.
 * return sum * 10 / L
 */
static double compute_instability(const ProteinSeq *s) {
    if (s->length < 2) return 0.0;
    double sum = 0.0;
    for (size_t i = 0; i + 1 < s->length; i++) {
        int a = canonical_index(s->residues[i]);
        int b = canonical_index(s->residues[i + 1]);
        if (a < 0 || b < 0) continue;
        sum += diwv[a][b];
    }
    long L = canonical_count(s);
    if (L == 0) return 0.0;
    return sum * 10.0 / (double) L;
}

/* ── Net-charge (Expasy) ───────────────────────────────────────
 * count[] over ALL A-Z, firstIdx = literal s[0] - 'A' (or -1 if not A-Z),
 * lastIdx = literal s[L-1] - 'A'. nterm/cterm gated by 0 <= idx < 26.
 */
static double pos_contrib(double pKa, double pH) {
    double a = pow(10.0, -pH), b = pow(10.0, -pKa);
    return a / (a + b);
}
static double neg_contrib(double pKa, double pH) {
    double a = pow(10.0, -pH), b = pow(10.0, -pKa);
    return b / (a + b);
}

static double net_charge_with_endpoints(const int count[26], int firstIdx, int lastIdx, double pH) {
    double cterm = 0.0, nterm = 0.0;
    /* Java only checks 0 <= idx < 26; cPk[idx] may be 0 but the contribution
     * is still computed (and is non-zero at low/high pH). */
    if (lastIdx  >= 0 && lastIdx  < 26) cterm = neg_contrib(cPk[lastIdx][0],  pH);
    if (firstIdx >= 0 && firstIdx < 26) nterm = pos_contrib(cPk[firstIdx][1], pH);

    double posR = (double) count[17] * pos_contrib(cPk[17][2], pH);
    double posH = (double) count[7]  * pos_contrib(cPk[7][2],  pH);
    double posK = (double) count[10] * pos_contrib(cPk[10][2], pH);
    double negD = (double) count[3]  * neg_contrib(cPk[3][2],  pH);
    double negE = (double) count[4]  * neg_contrib(cPk[4][2],  pH);
    double negC = (double) count[2]  * neg_contrib(cPk[2][2],  pH);
    double negY = (double) count[24] * neg_contrib(cPk[24][2], pH);

    return (posR + posK + posH + nterm) - (negD + negE + negY + negC + cterm);
}

static double compute_net_charge_at(const ProteinSeq *s, double pH) {
    if (s->length == 0) return 0.0;
    int count[26]; count_az(s, count);
    int firstIdx = ord(s->residues[0]);
    int lastIdx  = ord(s->residues[s->length - 1]);
    return net_charge_with_endpoints(count, firstIdx, lastIdx, pH);
}

/* ── pI ──────────────────────────────────────────────────────────
 * scan first 25 / last 25 chars for valid (A-Z) idx; bisect on [0,14],
 * tol 1e-4, max 2000 iters.
 */
static int scan_first(const ProteinSeq *s) {
    size_t n = s->length < 25 ? s->length : 25;
    for (size_t i = 0; i < n; i++) {
        int o = ord(s->residues[i]);
        if (o >= 0 && o < 26) return o;
    }
    return -1;
}
static int scan_last(const ProteinSeq *s) {
    /* Java loop scans 24 positions (i=1..24) before bailing on `i < 25`. */
    size_t cap = s->length < 24 ? s->length : 24;
    for (size_t i = 1; i <= cap; i++) {
        int o = ord(s->residues[s->length - i]);
        if (o >= 0 && o < 26) return o;
    }
    return -1;
}

static double compute_pi(const ProteinSeq *s) {
    if (s->length == 0) return 0.0;
    int count[26]; count_az(s, count);
    int firstIdx = scan_first(s);
    int lastIdx  = scan_last(s);
    double lo = PH_MIN, hi = PH_MAX, mid = 0.0;
    for (int iter = 0; iter < MAXLOOP && (hi - lo) > EPSI; iter++) {
        mid = lo + (hi - lo) / 2.0;
        double q = net_charge_with_endpoints(count, firstIdx, lastIdx, mid);
        if (q > 0.0) lo = mid;
        else         hi = mid;
    }
    return mid;
}

void compute_all(const ProteinSeq *s, PropertyRow *row) {
    row->mol_weight = compute_mol_weight(s);

    double e_true, e_false;
    compute_extinction(s, &e_true, &e_false);
    row->extinction_true  = e_true;
    row->extinction_false = e_false;

    if (row->mol_weight != 0.0) {
        row->absorbance_true  = e_true  / row->mol_weight;
        row->absorbance_false = e_false / row->mol_weight;
    } else {
        row->absorbance_true = row->absorbance_false = 0.0;
    }

    row->instability  = compute_instability(s);
    row->aliphatic    = compute_aliphatic(s);
    row->hydropathy   = compute_hydropathy(s);
    row->pi           = compute_pi(s);
    row->net_charge_7 = compute_net_charge_at(s, 7.0);
    compute_composition(s, row->composition);
}
