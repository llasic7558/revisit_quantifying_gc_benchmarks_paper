#include "biojava.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int failures = 0;

static void near(double got, double expected, double tol, const char *label) {
    if (fabs(got - expected) > tol) {
        fprintf(stderr, "FAIL [%s]: got %.10g, expected %.10g (tol %g)\n",
                label, got, expected, tol);
        failures++;
    }
}

static ProteinSeq make_seq(const char *residues, const char *name) {
    ProteinSeq s; memset(&s, 0, sizeof(s));
    size_t n = strlen(residues);
    s.residues = malloc(n + 1);
    memcpy(s.residues, residues, n);
    s.length = n;
    s.name = strdup(name ? name : "test");
    return s;
}

static void cleanup(ProteinSeq *s) { free(s->name); free(s->residues); }

int main(void) {
    /* Reference values produced by running AAProperties jar on the exact same
     * inputs (see investigation transcript for raw output).  Tolerance = 1e-4
     * for most; 1e-3 for numerics that pass through bisection. */

    /* ── SEQ "MKFLVLL" (canonical protein fragment) ────────────────── */
    {
        ProteinSeq s = make_seq("MKFLVLL", "test");
        PropertyRow row = {0}; row.name = s.name;
        compute_all(&s, &row);

        near(row.mol_weight,       863.1693,  1e-3,  "MW MKFLVLL");
        near(row.extinction_true,  0.0,       1e-6,  "ExtT MKFLVLL");
        near(row.extinction_false, 0.0,       1e-6,  "ExtF MKFLVLL");
        near(row.absorbance_true,  0.0,       1e-6,  "AbsT MKFLVLL");
        near(row.absorbance_false, 0.0,       1e-6,  "AbsF MKFLVLL");
        near(row.instability,      8.5714,    1e-3,  "Instab MKFLVLL");
        near(row.aliphatic,        208.5714,  1e-3,  "Aliph MKFLVLL");
        near(row.hydropathy,       2.3429,    1e-3,  "GRAVY MKFLVLL");
        near(row.pi,               8.5001,    1e-2,  "pI MKFLVLL");
        near(row.net_charge_7,     0.4994,    1e-3,  "NC7 MKFLVLL");
        /* composition L=3/7=0.4286, K=M=F=V=1/7=0.1429; others=0 */
        near(row.composition[10], 3.0 / 7.0, 1e-4, "comp L MKFLVLL");
        near(row.composition[11], 1.0 / 7.0, 1e-4, "comp K MKFLVLL");
        cleanup(&s);
    }

    /* ── SEQ "ACGT" (16S-style all nucleotides) ────────────────────── */
    {
        ProteinSeq s = make_seq("ACGT", "acgt");
        PropertyRow row = {0}; row.name = s.name;
        compute_all(&s, &row);

        near(row.mol_weight,       350.3898,  1e-3,  "MW ACGT");
        near(row.extinction_true,  0.0,       1e-6,  "ExtT ACGT");
        near(row.extinction_false, 0.0,       1e-6,  "ExtF ACGT (1 cys, 0 pairs)");
        near(row.instability,      96.125,    1e-3,  "Instab ACGT");
        near(row.aliphatic,        25.0,      1e-3,  "Aliph ACGT");
        near(row.hydropathy,       0.8,       1e-3,  "GRAVY ACGT");
        near(row.pi,               5.5615,    1e-2,  "pI ACGT");
        near(row.net_charge_7,     -0.214,    1e-3,  "NC7 ACGT");
        near(row.composition[0],  0.25,       1e-6, "comp A ACGT");
        near(row.composition[4],  0.25,       1e-6, "comp C ACGT");  /* CANONICAL_AA[4]=C */
        near(row.composition[7],  0.25,       1e-6, "comp G ACGT");
        near(row.composition[16], 0.25,       1e-6, "comp T ACGT");
        cleanup(&s);
    }

    /* ── SEQ "WYCC" (exercises extinction W+Y+cystine) ─────────────── */
    {
        ProteinSeq s = make_seq("WYCC", "hasW");
        PropertyRow row = {0}; row.name = s.name;
        compute_all(&s, &row);

        near(row.mol_weight,       573.682,   1e-3, "MW WYCC");
        near(row.extinction_true,  6990.0,    1e-6, "ExtT WYCC = Y*1490 + W*5500");
        near(row.extinction_false, 7115.0,    1e-6, "ExtF WYCC = 6990 + 1 pair * 125");
        near(row.absorbance_true,  12.1845,   1e-3, "AbsT WYCC");
        near(row.absorbance_false, 12.4023,   1e-3, "AbsF WYCC");
        near(row.instability,      7.5,       1e-3, "Instab WYCC");
        near(row.aliphatic,        0.0,       1e-6, "Aliph WYCC");
        near(row.hydropathy,       0.7,       1e-3, "GRAVY WYCC");
        near(row.pi,               5.5108,    1e-2, "pI WYCC");
        near(row.net_charge_7,     -0.2607,   1e-3, "NC7 WYCC");
        near(row.composition[4],   0.5,       1e-6, "comp C WYCC = 2/4");
        near(row.composition[17],  0.25,      1e-6, "comp W WYCC");
        near(row.composition[18],  0.25,      1e-6, "comp Y WYCC");
        cleanup(&s);
    }

    /* ── Length-1 edge case: instability MUST be 0 ─────────────────── */
    {
        ProteinSeq s = make_seq("M", "single");
        PropertyRow row = {0}; row.name = s.name;
        compute_all(&s, &row);
        near(row.instability, 0.0, 1e-12, "Instab len=1");
        cleanup(&s);
    }

    if (failures) { fprintf(stderr, "%d property failures\n", failures); return 1; }
    fprintf(stderr, "All property tests passed\n");
    return 0;
}
