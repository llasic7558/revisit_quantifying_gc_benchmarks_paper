#include "properties.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

static int failures = 0;

static void near(double got, double expected, double tol, const char* label) {
    if (std::fabs(got - expected) > tol) {
        std::fprintf(stderr, "FAIL [%s]: got %.10g, expected %.10g (tol %g)\n",
                     label, got, expected, tol);
        failures++;
    }
}

static ProteinSequencePtr make_seq(const char* residues, const char* name) {
    auto s = std::make_shared<ProteinSequence>();
    s->residues = residues;
    s->name = name ? name : "test";
    return s;
}

int main() {
    // Reference values from running AAProperties jar on the same inputs.
    // Tolerance = 1e-4 for most, 1e-3 for bisection-derived.

    // ── SEQ "MKFLVLL" ──────────────────────────────────────────────
    {
        auto s = make_seq("MKFLVLL", "test");
        auto row = std::make_unique<PropertyRow>(); row->name = s->name;
        compute_all(s, *row);

        near(row->mol_weight->value,       863.1693,  1e-3,  "MW MKFLVLL");
        near(row->extinction->reduced,     0.0,       1e-6,  "ExtT MKFLVLL");
        near(row->extinction->oxidized,    0.0,       1e-6,  "ExtF MKFLVLL");
        near(row->absorbance->reduced,     0.0,       1e-6,  "AbsT MKFLVLL");
        near(row->absorbance->oxidized,    0.0,       1e-6,  "AbsF MKFLVLL");
        near(row->instability->value,      8.5714,    1e-3,  "Instab MKFLVLL");
        near(row->aliphatic->value,        208.5714,  1e-3,  "Aliph MKFLVLL");
        near(row->hydropathy->value,       2.3429,    1e-3,  "GRAVY MKFLVLL");
        near(row->pi->value,               8.5001,    1e-2,  "pI MKFLVLL");
        near(row->net_charge_7->value,     0.4994,    1e-3,  "NC7 MKFLVLL");
        near(row->composition->fractions[10], 3.0 / 7.0, 1e-4, "comp L MKFLVLL");
        near(row->composition->fractions[11], 1.0 / 7.0, 1e-4, "comp K MKFLVLL");
    }

    // ── SEQ "ACGT" (16S-style all nucleotides) ─────────────────────
    {
        auto s = make_seq("ACGT", "acgt");
        auto row = std::make_unique<PropertyRow>(); row->name = s->name;
        compute_all(s, *row);

        near(row->mol_weight->value,       350.3898,  1e-3,  "MW ACGT");
        near(row->extinction->reduced,     0.0,       1e-6,  "ExtT ACGT");
        near(row->extinction->oxidized,    0.0,       1e-6,  "ExtF ACGT");
        near(row->instability->value,      96.125,    1e-3,  "Instab ACGT");
        near(row->aliphatic->value,        25.0,      1e-3,  "Aliph ACGT");
        near(row->hydropathy->value,       0.8,       1e-3,  "GRAVY ACGT");
        near(row->pi->value,               5.5615,    1e-2,  "pI ACGT");
        near(row->net_charge_7->value,     -0.214,    1e-3,  "NC7 ACGT");
        near(row->composition->fractions[0],  0.25, 1e-6, "comp A ACGT");
        near(row->composition->fractions[4],  0.25, 1e-6, "comp C ACGT");
        near(row->composition->fractions[7],  0.25, 1e-6, "comp G ACGT");
        near(row->composition->fractions[16], 0.25, 1e-6, "comp T ACGT");
    }

    // ── SEQ "WYCC" (exercises extinction W+Y+cystine) ──────────────
    {
        auto s = make_seq("WYCC", "hasW");
        auto row = std::make_unique<PropertyRow>(); row->name = s->name;
        compute_all(s, *row);

        near(row->mol_weight->value,       573.682,   1e-3, "MW WYCC");
        near(row->extinction->reduced,     6990.0,    1e-6, "ExtT WYCC");
        near(row->extinction->oxidized,    7115.0,    1e-6, "ExtF WYCC");
        near(row->absorbance->reduced,     12.1845,   1e-3, "AbsT WYCC");
        near(row->absorbance->oxidized,    12.4023,   1e-3, "AbsF WYCC");
        near(row->instability->value,      7.5,       1e-3, "Instab WYCC");
        near(row->aliphatic->value,        0.0,       1e-6, "Aliph WYCC");
        near(row->hydropathy->value,       0.7,       1e-3, "GRAVY WYCC");
        near(row->pi->value,               5.5108,    1e-2, "pI WYCC");
        near(row->net_charge_7->value,     -0.2607,   1e-3, "NC7 WYCC");
        near(row->composition->fractions[4],   0.5,       1e-6, "comp C WYCC");
        near(row->composition->fractions[17],  0.25,      1e-6, "comp W WYCC");
        near(row->composition->fractions[18],  0.25,      1e-6, "comp Y WYCC");
    }

    // Length-1 edge case
    {
        auto s = make_seq("M", "single");
        auto row = std::make_unique<PropertyRow>(); row->name = s->name;
        compute_all(s, *row);
        near(row->instability->value, 0.0, 1e-12, "Instab len=1");
    }

    if (failures) { std::fprintf(stderr, "%d property failures\n", failures); return 1; }
    std::fprintf(stderr, "All property tests passed\n");
    return 0;
}
