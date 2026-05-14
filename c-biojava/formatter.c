#include "biojava.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* BigDecimal(v).setScale(decimals, HALF_UP).doubleValue()
 *
 * Approach: snprintf with "%.*f" uses round-half-to-even (banker's), which
 * matches HALF_UP for all values where the rounded position isn't exactly
 * halfway -- and for FP-derived values, exact halfway is essentially never
 * the actual underlying double bits (e.g. literal -4.19375 is stored as
 * -4.19374999...). For genuine halves we fall through to floor/ceil; this
 * gives correct HALF_UP-away-from-zero semantics in those rare cases.
 *
 * Normalize -0.0 → +0.0 to match BigDecimal's canonical zero.
 */
/* Mirrors BioJava Utils.roundToDecimals(double, int) exactly:
 *   long rounded = Math.round(v * 10^decimals);
 *   return (double) rounded / 10^decimals;
 *
 * Math.round(double) is `floor(x + 0.5)` returning long; ties round toward
 * positive infinity (NOT away from zero, NOT half-even). This is NOT
 * BigDecimal HALF_UP -- BioJava chose a simpler implementation.
 */
double round_half_up(double v, int decimals) {
    double scale = pow(10.0, decimals);
    double rounded = floor(v * scale + 0.5);
    double r = rounded / scale;
    return r == 0.0 ? 0.0 : r;
}

/* Mimics Java's Double.toString:
 *   - NaN, Infinity, -Infinity literal.
 *   - Zero: "0.0" or "-0.0".
 *   - |v| in [1e-3, 1e7): decimal form, trailing zeros trimmed, minimum one fractional digit.
 *   - otherwise: scientific "d.dddENN" (no '+' on positive exponent, no leading-zero exp).
 *
 * Buf must be ≥48 bytes.
 */
void format_java_double(double v, char *buf) {
    if (v != v) { strcpy(buf, "NaN"); return; }
    if (v == 1.0/0.0)  { strcpy(buf, "Infinity"); return; }
    if (v == -1.0/0.0) { strcpy(buf, "-Infinity"); return; }

    if (v == 0.0) {
        strcpy(buf, signbit(v) ? "-0.0" : "0.0");
        return;
    }

    double av = fabs(v);
    int use_sci = (av < 1e-3) || (av >= 1e7);

    if (!use_sci) {
        /* Decimal. Java prints the shortest representation that uniquely identifies
         * the double, with trailing zeros trimmed and a mandatory ".0" for integers.
         * snprintf with %.17g matches modern JVMs for all observed cases where
         * Java's format is also round-trip-unique. */
        char tmp[64];
        /* Find the minimum precision that round-trips.  Java's toString uses the
         * shortest representation per the Steele & White algorithm; we approximate
         * by trying increasing precision. */
        for (int p = 1; p <= 17; p++) {
            snprintf(tmp, sizeof(tmp), "%.*g", p, v);
            double rt = strtod(tmp, NULL);
            if (rt == v) break;
        }
        /* tmp may be in scientific form if the value is small — re-format decimally */
        if (strchr(tmp, 'e') || strchr(tmp, 'E')) {
            snprintf(tmp, sizeof(tmp), "%.17f", v);
            /* Trim trailing zeros after the decimal point */
            char *dot = strchr(tmp, '.');
            if (dot) {
                char *end = tmp + strlen(tmp) - 1;
                while (end > dot + 1 && *end == '0') *end-- = 0;
            }
        }
        /* Ensure a decimal point and at least one fractional digit */
        if (!strchr(tmp, '.')) {
            size_t L = strlen(tmp);
            tmp[L] = '.';
            tmp[L+1] = '0';
            tmp[L+2] = 0;
        }
        strcpy(buf, tmp);
    } else {
        /* Scientific. Java format: {optional-minus}d.dddENN, no '+', no leading zero
         * in the exponent. */
        char tmp[64];
        /* Find shortest round-trip precision */
        for (int p = 1; p <= 17; p++) {
            snprintf(tmp, sizeof(tmp), "%.*e", p, v);
            double rt = strtod(tmp, NULL);
            if (rt == v) break;
        }
        /* tmp: "d.dddde±NN" — split mantissa and exponent */
        char *e = strchr(tmp, 'e');
        if (!e) e = strchr(tmp, 'E');
        if (!e) { strcpy(buf, tmp); return; }
        *e = 0;
        int exp = atoi(e + 1);
        /* Trim trailing zeros from mantissa, keep at least "d.0" */
        char *dot = strchr(tmp, '.');
        if (dot) {
            char *end = tmp + strlen(tmp) - 1;
            while (end > dot + 1 && *end == '0') *end-- = 0;
        } else {
            /* Ensure "d.0" form even for integer mantissas */
            size_t L = strlen(tmp);
            tmp[L] = '.';
            tmp[L+1] = '0';
            tmp[L+2] = 0;
        }
        /* Java doesn't print a sign on the exponent and drops leading zeros. */
        snprintf(buf, 48, "%sE%d", tmp, exp);
    }
}

void format_csv_header(FILE *out) {
    fputs("SequenceName,MolecularWeight,Absorbance_True,Absorbance_False,"
          "ExtinctionCoefficient_True,ExtinctionCoefficient_False,"
          "InstabilityIndex,ApliphaticIndex,AverageHydropathyValue,"
          "IsoelectricPoint,NetCharge_pH_7,"
          "A,R,N,D,C,E,Q,G,H,I,L,K,M,F,P,S,T,W,Y,V\n", out);
}

static void emit_v(FILE *out, double v) {
    double rv = round_half_up(v, 4);
    char buf[48];
    format_java_double(rv, buf);
    fputc(',', out);
    fputs(buf, out);
}

void format_csv_row(const PropertyRow *row, FILE *out) {
    fputs(row->name, out);
    emit_v(out, row->mol_weight);
    emit_v(out, row->absorbance_true);
    emit_v(out, row->absorbance_false);
    emit_v(out, row->extinction_true);
    emit_v(out, row->extinction_false);
    emit_v(out, row->instability);
    emit_v(out, row->aliphatic);
    emit_v(out, row->hydropathy);
    emit_v(out, row->pi);
    emit_v(out, row->net_charge_7);
    for (int i = 0; i < 20; i++) emit_v(out, row->composition[i]);
    fputc('\n', out);
}

void format_progress(int n, FILE *out) {
    fprintf(out, "Processing sequences: %d", n);
}
