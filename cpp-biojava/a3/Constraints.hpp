#ifndef CPP_BIOJAVA_A3_CONSTRAINTS_HPP
#define CPP_BIOJAVA_A3_CONSTRAINTS_HPP

namespace constraints {

extern "C" {
    extern const bool   accept[26];
    extern const double aa_mass[26];
    extern const double aa_hydropathy[26];
    extern const double diwv[20][20];
    extern const double cPk[26][3];
    extern const char   CANONICAL_AA[21];  // order: A R N D C E Q G H I L K M F P S T W Y V
}

constexpr double EXT_W      = 5500.0;
constexpr double EXT_Y      = 1490.0;
constexpr double EXT_C      =  125.0;
constexpr double PH_MIN     =   0.0;
constexpr double PH_MAX     =  14.0;
constexpr double EPSI       =   1e-4;
constexpr int    MAXLOOP    = 2000;
constexpr double WATER_MASS = 18.0152;

}  // namespace constraints

#endif
