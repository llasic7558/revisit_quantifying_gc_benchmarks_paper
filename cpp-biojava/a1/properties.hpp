#ifndef CPP_BIOJAVA_A1_PROPERTIES_HPP
#define CPP_BIOJAVA_A1_PROPERTIES_HPP

#include "protein_sequence.hpp"
#include <memory>
#include <string>
#include <vector>

struct MolecularWeight        { double value; };
struct ExtinctionCoefficient  { double reduced; double oxidized; };
struct Absorbance             { double reduced; double oxidized; };
struct InstabilityIndex       { double value; };
struct AliphaticIndex         { double value; };
struct AverageHydropathyValue { double value; };
struct IsoelectricPoint       { double value; };
struct NetCharge              { double value; double pH; };
struct AminoAcidComposition   { std::vector<double> fractions; };

struct PropertyRow {
    std::string name;
    std::unique_ptr<MolecularWeight>        mol_weight;
    std::unique_ptr<ExtinctionCoefficient>  extinction;
    std::unique_ptr<Absorbance>             absorbance;
    std::unique_ptr<InstabilityIndex>       instability;
    std::unique_ptr<AliphaticIndex>         aliphatic;
    std::unique_ptr<AverageHydropathyValue> hydropathy;
    std::unique_ptr<IsoelectricPoint>       pi;
    std::unique_ptr<NetCharge>              net_charge_7;
    std::unique_ptr<AminoAcidComposition>   composition;
};

void compute_all(const ProteinSequencePtr& seq, PropertyRow& row);

#endif
