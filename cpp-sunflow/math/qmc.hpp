#ifndef CPP_SUNFLOW_MATH_QMC_HPP
#define CPP_SUNFLOW_MATH_QMC_HPP

#include <cstdint>
#include <vector>

namespace org { namespace sunflow { namespace math { namespace QMC {

double riVDC(std::int32_t bits, std::int32_t r);
double riS(std::int32_t i, std::int32_t r);
double riLP(std::int32_t i, std::int32_t r);
double halton(int d, int i);
double mod1(double x);
std::vector<int> generateSigmaTable(int n);

}}}}  // namespace org::sunflow::math::QMC

#endif
