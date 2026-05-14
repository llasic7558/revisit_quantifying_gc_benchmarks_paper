#ifndef CPP_BIOJAVA_A3_PEPTIDE_PROPERTIES_IMPL_HPP
#define CPP_BIOJAVA_A3_PEPTIDE_PROPERTIES_IMPL_HPP

#include "IPeptideProperties.hpp"

class PeptidePropertiesImpl : public IPeptideProperties {
public:
    double getMolecularWeight(const ProteinSequencePtr&) const override;
    double getExtinctionCoefficient(const ProteinSequencePtr&, bool) const override;
    double getAbsorbance(const ProteinSequencePtr&, bool) const override;
    double getInstabilityIndex(const ProteinSequencePtr&) const override;
    double getApliphaticIndex(const ProteinSequencePtr&) const override;
    double getAvgHydropathyValue(const ProteinSequencePtr&) const override;
    double getIsoelectricPoint(const ProteinSequencePtr&) const override;
    double getNetCharge(const ProteinSequencePtr&, double pH) const override;
    std::map<AminoAcidCompoundPtr, double> getAAComposition(const ProteinSequencePtr&) const override;
};

#endif
