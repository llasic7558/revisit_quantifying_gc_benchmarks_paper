#ifndef CPP_SUNFLOW_MATH_MATH_UTILS_HPP
#define CPP_SUNFLOW_MATH_MATH_UTILS_HPP

namespace org { namespace sunflow { namespace math { namespace MathUtils {

int clamp(int x, int min, int max);
float clamp(float x, float min, float max);
double clamp(double x, double min, double max);

int min(int a, int b, int c);
float min(float a, float b, float c);
double min(double a, double b, double c);
float min(float a, float b, float c, float d);

int max(int a, int b, int c);
float max(float a, float b, float c);
double max(double a, double b, double c);
float max(float a, float b, float c, float d);

float smoothStep(float a, float b, float x);
float fastPow(float a, float b);

}}}}  // namespace org::sunflow::math::MathUtils

#endif
