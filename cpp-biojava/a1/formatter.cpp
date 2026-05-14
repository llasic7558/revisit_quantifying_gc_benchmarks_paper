#include "formatter.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Mirrors BioJava Utils.roundToDecimals: long rounded = Math.round(v*10^d); return rounded/10^d.
// Math.round is floor(x+0.5) -> long, ties round toward +infinity.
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

void format_csv_row(const PropertyRow& row, std::FILE* out) {
    std::fputs(row.name.c_str(), out);
    emit_v(out, row.mol_weight->value);
    emit_v(out, row.absorbance->reduced);
    emit_v(out, row.absorbance->oxidized);
    emit_v(out, row.extinction->reduced);
    emit_v(out, row.extinction->oxidized);
    emit_v(out, row.instability->value);
    emit_v(out, row.aliphatic->value);
    emit_v(out, row.hydropathy->value);
    emit_v(out, row.pi->value);
    emit_v(out, row.net_charge_7->value);
    for (int i = 0; i < 20; i++) emit_v(out, row.composition->fractions[i]);
    std::fputc('\n', out);
}

void format_progress(int n, std::FILE* out) {
    std::fprintf(out, "Processing sequences: %d", n);
}
