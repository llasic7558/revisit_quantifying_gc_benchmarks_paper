#include "Formatter.hpp"
#include "AminoAcidCompoundSet.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

double round_half_up(double v, int decimals) {
    double scale = std::pow(10.0, decimals);
    double rounded = std::floor(v * scale + 0.5);
    double r = rounded / scale;
    return r == 0.0 ? 0.0 : r;
}

void format_java_double(double v, char* buf) {
    if (v != v) { std::strcpy(buf, "NaN"); return; }
    if (v ==  1.0 / 0.0) { std::strcpy(buf, "Infinity");  return; }
    if (v == -1.0 / 0.0) { std::strcpy(buf, "-Infinity"); return; }

    if (v == 0.0) {
        std::strcpy(buf, std::signbit(v) ? "-0.0" : "0.0");
        return;
    }

    double av = std::fabs(v);
    bool use_sci = (av < 1e-3) || (av >= 1e7);

    if (!use_sci) {
        char tmp[64];
        for (int p = 1; p <= 17; p++) {
            std::snprintf(tmp, sizeof(tmp), "%.*g", p, v);
            double rt = std::strtod(tmp, nullptr);
            if (rt == v) break;
        }
        if (std::strchr(tmp, 'e') || std::strchr(tmp, 'E')) {
            std::snprintf(tmp, sizeof(tmp), "%.17f", v);
            char* dot = std::strchr(tmp, '.');
            if (dot) {
                char* end = tmp + std::strlen(tmp) - 1;
                while (end > dot + 1 && *end == '0') *end-- = 0;
            }
        }
        if (!std::strchr(tmp, '.')) {
            std::size_t L = std::strlen(tmp);
            tmp[L] = '.'; tmp[L+1] = '0'; tmp[L+2] = 0;
        }
        std::strcpy(buf, tmp);
    } else {
        char tmp[64];
        for (int p = 1; p <= 17; p++) {
            std::snprintf(tmp, sizeof(tmp), "%.*e", p, v);
            double rt = std::strtod(tmp, nullptr);
            if (rt == v) break;
        }
        char* e = std::strchr(tmp, 'e');
        if (!e) e = std::strchr(tmp, 'E');
        if (!e) { std::strcpy(buf, tmp); return; }
        *e = 0;
        int exp = std::atoi(e + 1);
        char* dot = std::strchr(tmp, '.');
        if (dot) {
            char* end = tmp + std::strlen(tmp) - 1;
            while (end > dot + 1 && *end == '0') *end-- = 0;
        } else {
            std::size_t L = std::strlen(tmp);
            tmp[L] = '.'; tmp[L+1] = '0'; tmp[L+2] = 0;
        }
        std::snprintf(buf, 48, "%sE%d", tmp, exp);
    }
}

void format_csv_header(std::FILE* out) {
    std::fputs("SequenceName,MolecularWeight,Absorbance_True,Absorbance_False,"
               "ExtinctionCoefficient_True,ExtinctionCoefficient_False,"
               "InstabilityIndex,ApliphaticIndex,AverageHydropathyValue,"
               "IsoelectricPoint,NetCharge_pH_7,"
               "A,R,N,D,C,E,Q,G,H,I,L,K,M,F,P,S,T,W,Y,V\n", out);
}

static void emit_v(std::FILE* out, double v) {
    double rv = round_half_up(v, 4);
    char buf[48];
    format_java_double(rv, buf);
    std::fputc(',', out);
    std::fputs(buf, out);
}

void format_csv_row(const std::string& name,
                    const IPeptideProperties& props,
                    const ProteinSequencePtr& seq,
                    std::FILE* out) {
    std::fputs(name.c_str(), out);

    double mw    = props.getMolecularWeight(seq);
    double ext_t = props.getExtinctionCoefficient(seq, true);
    double ext_f = props.getExtinctionCoefficient(seq, false);
    double abs_t = mw == 0.0 ? 0.0 : ext_t / mw;
    double abs_f = mw == 0.0 ? 0.0 : ext_f / mw;

    emit_v(out, mw);
    emit_v(out, abs_t);
    emit_v(out, abs_f);
    emit_v(out, ext_t);
    emit_v(out, ext_f);
    emit_v(out, props.getInstabilityIndex(seq));
    emit_v(out, props.getApliphaticIndex(seq));
    emit_v(out, props.getAvgHydropathyValue(seq));
    emit_v(out, props.getIsoelectricPoint(seq));
    emit_v(out, props.getNetCharge(seq, 7.0));

    auto comp = props.getAAComposition(seq);
    static const char ORDER[] = "ARNDCEQGHILKMFPSTWYV";
    const auto& set = AminoAcidCompoundSet::instance();
    for (const char* p = ORDER; *p; ++p) {
        std::string s(1, *p);
        auto aa = set.getCompoundForString(s);
        auto it = comp.find(aa);
        emit_v(out, it == comp.end() ? 0.0 : it->second);
    }
    std::fputc('\n', out);
}

void format_progress(int n, std::FILE* out) {
    std::fprintf(out, "Processing sequences: %d", n);
}
