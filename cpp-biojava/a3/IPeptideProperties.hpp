#ifndef CPP_BIOJAVA_A3_IPEPTIDE_PROPERTIES_HPP
#define CPP_BIOJAVA_A3_IPEPTIDE_PROPERTIES_HPP

#include "ProteinSequence.hpp"
#include <map>
#include <memory>

class IPeptideProperties {
public:
    virtual ~IPeptideProperties() = default;

    virtual double getMolecularWeight(const ProteinSequencePtr&) const = 0;
    virtual double getExtinctionCoefficient(const ProteinSequencePtr&, bool assumeCysReduced) const = 0;
    virtual double getAbsorbance(const ProteinSequencePtr&, bool assumeCysReduced) const = 0;
    virtual double getInstabilityIndex(const ProteinSequencePtr&) const = 0;
    virtual double getApliphaticIndex(const ProteinSequencePtr&) const = 0;  // BioJava's spelling
    virtual double getAvgHydropathyValue(const ProteinSequencePtr&) const = 0;
    virtual double getIsoelectricPoint(const ProteinSequencePtr&) const = 0;
    virtual double getNetCharge(const ProteinSequencePtr&, double pH) const = 0;
    virtual std::map<AminoAcidCompoundPtr, double> getAAComposition(const ProteinSequencePtr&) const = 0;
};

#endif
