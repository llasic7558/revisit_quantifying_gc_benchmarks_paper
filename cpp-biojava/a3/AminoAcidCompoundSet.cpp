#include "AminoAcidCompoundSet.hpp"
#include "Constraints.hpp"

const AminoAcidCompoundSet& AminoAcidCompoundSet::instance() {
    static AminoAcidCompoundSet s;
    return s;
}

AminoAcidCompoundSet::AminoAcidCompoundSet() {
    // CANONICAL_AA order: A R N D C E Q G H I L K M F P S T W Y V
    struct { char c; const char* longn; } aas[] = {
        {'A',"Alanine"},     {'R',"Arginine"},       {'N',"Asparagine"},     {'D',"Aspartic acid"},
        {'C',"Cysteine"},    {'E',"Glutamic acid"},  {'Q',"Glutamine"},      {'G',"Glycine"},
        {'H',"Histidine"},   {'I',"Isoleucine"},     {'L',"Leucine"},        {'K',"Lysine"},
        {'M',"Methionine"},  {'F',"Phenylalanine"},  {'P',"Proline"},        {'S',"Serine"},
        {'T',"Threonine"},   {'W',"Tryptophan"},     {'Y',"Tyrosine"},       {'V',"Valine"}
    };
    for (const auto& a : aas) {
        std::string shortName(1, a.c);
        double mw = constraints::aa_mass[a.c - 'A'];
        by_short_[shortName] = std::make_shared<AminoAcidCompound>(
            a.c, shortName, a.longn, mw);
    }
}

AminoAcidCompoundPtr AminoAcidCompoundSet::getCompoundForString(const std::string& s) const {
    auto it = by_short_.find(s);
    return it == by_short_.end() ? nullptr : it->second;
}
