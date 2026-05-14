#include "properties.hpp"
#include "constraints.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <memory>

namespace {
inline int ord(char c) { return (c >= 'A' && c <= 'Z') ? c - 'A' : -1; }

int canonical_index(char c) {
    const char* p = std::strchr(CANONICAL_AA, c);
    return p ? static_cast<int>(p - CANONICAL_AA) : -1;
}

long canonical_count(const ProteinSequence& s) {
    long n = 0;
    for (char c : s.residues) if (canonical_index(c) >= 0) n++;
    return n;
}

void count_az(const ProteinSequence& s, int out[26]) {
    std::memset(out, 0, 26 * sizeof(int));
    for (char c : s.residues) { int o = ord(c); if (o >= 0) out[o]++; }
}

double compute_mol_weight(const ProteinSequence& s) {
    double sum = 0.0;
    for (char c : s.residues) { int o = ord(c); if (o >= 0) sum += aa_mass[o]; }
    return sum == 0.0 ? 0.0 : sum + WATER_MASS;
}

void compute_extinction(const ProteinSequence& s, double* ext_true, double* ext_false) {
    int nW = 0, nY = 0, nC = 0;
    for (char c : s.residues) {
        if (c == 'W') nW++; else if (c == 'Y') nY++; else if (c == 'C') nC++;
    }
    *ext_true  = nY * EXT_Y + nW * EXT_W;
    *ext_false = *ext_true + (nC / 2) * EXT_C;
}

double compute_aliphatic(const ProteinSequence& s) {
    long L = canonical_count(s);
    if (L == 0) return 0.0;
    long A = 0, V = 0, I = 0, Lc = 0;
    for (char c : s.residues) {
        switch (c) { case 'A': A++; break; case 'V': V++; break;
                     case 'I': I++; break; case 'L': Lc++; break; }
    }
    double Ld = static_cast<double>(L);
    return 100.0 * A / Ld + 2.9 * 100.0 * V / Ld + 3.9 * (100.0 * I / Ld + 100.0 * Lc / Ld);
}

double compute_hydropathy(const ProteinSequence& s) {
    double sum = 0.0;
    long count = 0;
    for (char c : s.residues) {
        if (canonical_index(c) >= 0) { sum += aa_hydropathy[c - 'A']; count++; }
    }
    return count == 0 ? 0.0 : sum / static_cast<double>(count);
}

void compute_composition(const ProteinSequence& s, std::array<double, 20>& out) {
    long counts[20] = {0};
    long L = 0;
    for (char c : s.residues) {
        int idx = canonical_index(c);
        if (idx >= 0) { counts[idx]++; L++; }
    }
    for (int i = 0; i < 20; i++)
        out[i] = L > 0 ? static_cast<double>(counts[i]) / static_cast<double>(L) : 0.0;
}

double compute_instability(const ProteinSequence& s) {
    if (s.residues.size() < 2) return 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i + 1 < s.residues.size(); i++) {
        int a = canonical_index(s.residues[i]);
        int b = canonical_index(s.residues[i + 1]);
        if (a < 0 || b < 0) continue;
        sum += diwv[a][b];
    }
    long L = canonical_count(s);
    return L == 0 ? 0.0 : sum * 10.0 / static_cast<double>(L);
}

double pos_contrib(double pKa, double pH) {
    double a = std::pow(10.0, -pH), b = std::pow(10.0, -pKa);
    return a / (a + b);
}
double neg_contrib(double pKa, double pH) {
    double a = std::pow(10.0, -pH), b = std::pow(10.0, -pKa);
    return b / (a + b);
}

double net_charge_with_endpoints(const int count[26], int firstIdx, int lastIdx, double pH) {
    double cterm = 0.0, nterm = 0.0;
    if (lastIdx  >= 0 && lastIdx  < 26) cterm = neg_contrib(cPk[lastIdx][0],  pH);
    if (firstIdx >= 0 && firstIdx < 26) nterm = pos_contrib(cPk[firstIdx][1], pH);

    double posR = count[17] * pos_contrib(cPk[17][2], pH);
    double posH = count[7]  * pos_contrib(cPk[7][2],  pH);
    double posK = count[10] * pos_contrib(cPk[10][2], pH);
    double negD = count[3]  * neg_contrib(cPk[3][2],  pH);
    double negE = count[4]  * neg_contrib(cPk[4][2],  pH);
    double negC = count[2]  * neg_contrib(cPk[2][2],  pH);
    double negY = count[24] * neg_contrib(cPk[24][2], pH);
    return (posR + posK + posH + nterm) - (negD + negE + negY + negC + cterm);
}

double compute_net_charge_at(const ProteinSequence& s, double pH) {
    if (s.residues.empty()) return 0.0;
    int count[26]; count_az(s, count);
    int firstIdx = ord(s.residues.front());
    int lastIdx  = ord(s.residues.back());
    return net_charge_with_endpoints(count, firstIdx, lastIdx, pH);
}

int scan_first(const ProteinSequence& s) {
    std::size_t n = s.residues.size() < 25 ? s.residues.size() : 25;
    for (std::size_t i = 0; i < n; i++) {
        int o = ord(s.residues[i]); if (o >= 0 && o < 26) return o;
    }
    return -1;
}
int scan_last(const ProteinSequence& s) {
    // Java loop scans 24 positions (i=1..24) before bailing on `i < 25`.
    std::size_t cap = s.residues.size() < 24 ? s.residues.size() : 24;
    for (std::size_t i = 1; i <= cap; i++) {
        int o = ord(s.residues[s.residues.size() - i]); if (o >= 0 && o < 26) return o;
    }
    return -1;
}

double compute_pi(const ProteinSequence& s) {
    if (s.residues.empty()) return 0.0;
    int count[26]; count_az(s, count);
    int firstIdx = scan_first(s), lastIdx = scan_last(s);
    double lo = PH_MIN, hi = PH_MAX, mid = 0.0;
    for (int iter = 0; iter < MAXLOOP && (hi - lo) > EPSI; iter++) {
        mid = lo + (hi - lo) / 2.0;
        double q = net_charge_with_endpoints(count, firstIdx, lastIdx, mid);
        if (q > 0.0) lo = mid; else hi = mid;
    }
    return mid;
}
}  // namespace

void compute_all(const ProteinSequencePtr& s, PropertyRow& row) {
    row.mol_weight = std::make_unique<MolecularWeight>();
    row.mol_weight->value = compute_mol_weight(*s);

    double e_true, e_false;
    compute_extinction(*s, &e_true, &e_false);
    row.extinction = std::make_unique<ExtinctionCoefficient>();
    row.extinction->reduced  = e_true;
    row.extinction->oxidized = e_false;

    row.absorbance = std::make_unique<Absorbance>();
    if (row.mol_weight->value != 0.0) {
        row.absorbance->reduced  = e_true  / row.mol_weight->value;
        row.absorbance->oxidized = e_false / row.mol_weight->value;
    } else {
        row.absorbance->reduced = row.absorbance->oxidized = 0.0;
    }

    row.instability = std::make_unique<InstabilityIndex>();
    row.instability->value = compute_instability(*s);

    row.aliphatic = std::make_unique<AliphaticIndex>();
    row.aliphatic->value = compute_aliphatic(*s);

    row.hydropathy = std::make_unique<AverageHydropathyValue>();
    row.hydropathy->value = compute_hydropathy(*s);

    row.pi = std::make_unique<IsoelectricPoint>();
    row.pi->value = compute_pi(*s);

    row.net_charge_7 = std::make_unique<NetCharge>();
    row.net_charge_7->value = compute_net_charge_at(*s, 7.0);
    row.net_charge_7->pH = 7.0;

    row.composition = std::make_unique<AminoAcidComposition>();
    row.composition->fractions.resize(20);
    std::array<double, 20> tmp{};
    compute_composition(*s, tmp);
    for (int i = 0; i < 20; i++) row.composition->fractions[i] = tmp[i];
}
