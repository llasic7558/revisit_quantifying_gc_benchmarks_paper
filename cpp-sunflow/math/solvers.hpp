#ifndef CPP_SUNFLOW_MATH_SOLVERS_HPP
#define CPP_SUNFLOW_MATH_SOLVERS_HPP

#include <vector>

namespace org { namespace sunflow { namespace math { namespace Solvers {

std::vector<double> solveQuadric(double a, double b, double c);
std::vector<double> solveQuartic(double a, double b, double c, double d, double e);

}}}}  // namespace org::sunflow::math::Solvers

#endif
