#include "PeptidePropertiesImpl.hpp"
#include "AminoAcidCompoundSet.hpp"
#include "Constraints.hpp"
#include <cmath>
#include <cstring>
#include <algorithm>

using namespace constraints;

namespace {

inline int ord(char c) { return (c >= 'A' && c <= 'Z') ? c - 'A' : -1; }

int canonical_index(char c) {
    const char* p = std::strchr(CANONICAL_AA, c);
    return p ? static_cast<int>(p - CANONICAL_AA) : -1;
}

long canonical_count(const std::string& seq) {
    long n = 0;
    for (char c : seq) if (canonical_index(c) >= 0) n++;
    return n;
}

void count_az(const std::string& seq, int out[26]) {
    std::memset(out, 0, 26 * sizeof(int));
    for (char c : seq) { int o = ord(c); if (o >= 0) out[o]++; }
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

}  // namespace

double PeptidePropertiesImpl::getMolecularWeight(const ProteinSequencePtr& s) const {
    double sum = 0.0;
    for (char c : s->cleanedSequence()) { int o = ord(c); if (o >= 0) sum += aa_mass[o]; }
    return sum == 0.0 ? 0.0 : sum + WATER_MASS;
}

double PeptidePropertiesImpl::getExtinctionCoefficient(const ProteinSequencePtr& s, bool assumeCysReduced) const {
    int nW = 0, nY = 0, nC = 0;
    for (char c : s->cleanedSequence()) {
        if (c == 'W') nW++; else if (c == 'Y') nY++; else if (c == 'C') nC++;
    }
    double ext_reduced = nY * EXT_Y + nW * EXT_W;
    // c-biojava semantics: ext_false = ext_true + (nC / 2) * EXT_C (cystine bridges).
    // Match that mapping: `assumeCysReduced == true` returns the reduced form (no bridges).
    if (assumeCysReduced) return ext_reduced;
    return ext_reduced + (nC / 2) * EXT_C;
}

double PeptidePropertiesImpl::getAbsorbance(const ProteinSequencePtr& s, bool assumeCysReduced) const {
    double mw = getMolecularWeight(s);
    if (mw == 0.0) return 0.0;
    return getExtinctionCoefficient(s, assumeCysReduced) / mw;
}

double PeptidePropertiesImpl::getInstabilityIndex(const ProteinSequencePtr& s) const {
    const auto& seq = s->cleanedSequence();
    if (seq.size() < 2) return 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i + 1 < seq.size(); i++) {
        int a = canonical_index(seq[i]), b = canonical_index(seq[i + 1]);
        if (a < 0 || b < 0) continue;
        sum += diwv[a][b];
    }
    long L = canonical_count(seq);
    return L == 0 ? 0.0 : sum * 10.0 / static_cast<double>(L);
}

double PeptidePropertiesImpl::getApliphaticIndex(const ProteinSequencePtr& s) const {
    long L = canonical_count(s->cleanedSequence());
    if (L == 0) return 0.0;
    long A = 0, V = 0, I = 0, Lc = 0;
    for (char c : s->cleanedSequence()) {
        switch (c) { case 'A': A++; break; case 'V': V++; break;
                     case 'I': I++; break; case 'L': Lc++; break; }
    }
    double Ld = static_cast<double>(L);
    return 100.0 * A / Ld + 2.9 * 100.0 * V / Ld + 3.9 * (100.0 * I / Ld + 100.0 * Lc / Ld);
}

double PeptidePropertiesImpl::getAvgHydropathyValue(const ProteinSequencePtr& s) const {
    double sum = 0.0;
    long count = 0;
    for (char c : s->cleanedSequence()) {
        if (canonical_index(c) >= 0) { sum += aa_hydropathy[c - 'A']; count++; }
    }
    return count == 0 ? 0.0 : sum / static_cast<double>(count);
}

double PeptidePropertiesImpl::getIsoelectricPoint(const ProteinSequencePtr& s) const {
    const auto& seq = s->cleanedSequence();
    if (seq.empty()) return 0.0;
    int count[26]; count_az(seq, count);

    auto scan_first = [&]() -> int {
        std::size_t n = std::min<std::size_t>(seq.size(), 25);
        for (std::size_t i = 0; i < n; i++) {
            int o = ord(seq[i]); if (o >= 0 && o < 26) return o;
        }
        return -1;
    };
    auto scan_last = [&]() -> int {
        std::size_t cap = std::min<std::size_t>(seq.size(), 24);
        for (std::size_t i = 1; i <= cap; i++) {
            int o = ord(seq[seq.size() - i]); if (o >= 0 && o < 26) return o;
        }
        return -1;
    };

    int firstIdx = scan_first(), lastIdx = scan_last();
    double lo = PH_MIN, hi = PH_MAX, mid = 0.0;
    for (int iter = 0; iter < MAXLOOP && (hi - lo) > EPSI; iter++) {
        mid = lo + (hi - lo) / 2.0;
        double q = net_charge_with_endpoints(count, firstIdx, lastIdx, mid);
        if (q > 0.0) lo = mid; else hi = mid;
    }
    return mid;
}

double PeptidePropertiesImpl::getNetCharge(const ProteinSequencePtr& s, double pH) const {
    const auto& seq = s->cleanedSequence();
    if (seq.empty()) return 0.0;
    int count[26]; count_az(seq, count);
    int firstIdx = ord(seq.front());
    int lastIdx  = ord(seq.back());
    return net_charge_with_endpoints(count, firstIdx, lastIdx, pH);
}

std::map<AminoAcidCompoundPtr, double>
PeptidePropertiesImpl::getAAComposition(const ProteinSequencePtr& s) const {
    const auto& set = AminoAcidCompoundSet::instance();
    std::map<AminoAcidCompoundPtr, double> out;
    long counts[20] = {0};
    long L = 0;
    for (char c : s->cleanedSequence()) {
        int idx = canonical_index(c);
        if (idx >= 0) { counts[idx]++; L++; }
    }
    for (int i = 0; i < 20; i++) {
        std::string sname(1, CANONICAL_AA[i]);
        auto aa = set.getCompoundForString(sname);
        out[aa] = L > 0 ? static_cast<double>(counts[i]) / static_cast<double>(L) : 0.0;
    }
    return out;
}
