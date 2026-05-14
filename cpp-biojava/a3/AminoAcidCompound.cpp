#include "AminoAcidCompound.hpp"

AminoAcidCompound::AminoAcidCompound(char oneLetter, std::string shortName, std::string longName, double mw)
    : oneLetter_(oneLetter),
      shortName_(std::move(shortName)),
      longName_(std::move(longName)),
      mw_(mw) {}
