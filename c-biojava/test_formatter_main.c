#include "biojava.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check_round(double v, int d, double expected, const char *label) {
    double got = round_half_up(v, d);
    if (fabs(got - expected) > 1e-12) {
        fprintf(stderr, "FAIL [%s]: round_half_up(%.10g, %d) = %.10g (expected %.10g)\n",
                label, v, d, got, expected);
        failures++;
    }
}

#define CHECK_FMT(v, expected) do { \
    char buf[64]; format_java_double((v), buf); \
    if (strcmp(buf, (expected)) != 0) { \
        fprintf(stderr, "FAIL [fmt]: (%.17g) => \"%s\" (expected \"%s\")\n", \
                (double)(v), buf, (expected)); \
        failures++; \
    } \
} while (0)

int main(void) {
    /* ── round_half_up: BioJava Math.round(v*scale)/scale semantics
     * (ties round toward +infinity, NOT away from zero or HALF_EVEN) ── */
    check_round(0.12345,  4,  0.1235, "positive halfway -> +inf");
    check_round(-0.12345, 4, -0.1234, "negative halfway -> +inf");
    check_round(0.12344,  4,  0.1234, "positive below halfway");
    check_round(-0.12344, 4, -0.1234, "negative below halfway");
    check_round(17.5,     4,  17.5000,   "17.5");
    check_round(0.0,      4,  0.0,       "zero");
    check_round(123.0,    4,  123.0,     "integer");

    /* ── format_java_double: matches Java's Double.toString ───────── */
    CHECK_FMT(17.0,         "17.0");
    CHECK_FMT(17.5,         "17.5");
    CHECK_FMT(17.25,        "17.25");
    CHECK_FMT(17.1234,      "17.1234");
    CHECK_FMT(-17.0,        "-17.0");
    CHECK_FMT(0.5,          "0.5");
    CHECK_FMT(0.001,        "0.001");
    CHECK_FMT(9999999.0,    "9999999.0");
    CHECK_FMT(1.0,          "1.0");
    CHECK_FMT(-1.0,         "-1.0");

    /* Scientific domain */
    CHECK_FMT(0.0001,       "1.0E-4");
    CHECK_FMT(1e-5,         "1.0E-5");
    CHECK_FMT(1e7,          "1.0E7");
    CHECK_FMT(1.234e10,     "1.234E10");

    /* Signed zero, simple decimals */
    CHECK_FMT(0.0,          "0.0");
    CHECK_FMT(-0.0,         "-0.0");
    CHECK_FMT(1234.5679,    "1234.5679");
    CHECK_FMT(0.1235,       "0.1235");
    CHECK_FMT(-0.1235,      "-0.1235");
    CHECK_FMT(0.1234,       "0.1234");
    CHECK_FMT(-0.1234,      "-0.1234");

    /* ── CSV header ───────────────────────────────────────────────── */
    {
        char tmp[1024] = {0};
        FILE *mf = fmemopen(tmp, sizeof(tmp), "w");
        format_csv_header(mf);
        fclose(mf);
        const char *expected =
            "SequenceName,MolecularWeight,Absorbance_True,Absorbance_False,"
            "ExtinctionCoefficient_True,ExtinctionCoefficient_False,"
            "InstabilityIndex,ApliphaticIndex,AverageHydropathyValue,"
            "IsoelectricPoint,NetCharge_pH_7,"
            "A,R,N,D,C,E,Q,G,H,I,L,K,M,F,P,S,T,W,Y,V\n";
        if (strcmp(tmp, expected) != 0) {
            fprintf(stderr, "FAIL [csv header]:\n  got     : \"%s\"\n  expected: \"%s\"\n", tmp, expected);
            failures++;
        }
    }

    /* ── CSV row shape and rounding ───────────────────────────────── */
    {
        PropertyRow row = {0};
        row.name = "test";
        row.mol_weight    = 1234.56789;  /* -> 1234.5679 */
        row.composition[10] = 0.4286;
        char tmp[1024] = {0};
        FILE *mf = fmemopen(tmp, sizeof(tmp), "w");
        format_csv_row(&row, mf);
        fclose(mf);
        if (strncmp(tmp, "test,", 5) != 0 || tmp[strlen(tmp)-1] != '\n') {
            fprintf(stderr, "FAIL [csv row shape]: \"%s\"\n", tmp);
            failures++;
        }
        if (!strstr(tmp, "1234.5679")) {
            fprintf(stderr, "FAIL [csv row rounding]: no '1234.5679' in \"%s\"\n", tmp);
            failures++;
        }
    }

    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    fprintf(stderr, "All formatter tests passed\n");
    return 0;
}
