#include "math_utils.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace org { namespace sunflow { namespace math { namespace MathUtils {

int clamp(int x, int minValue, int maxValue) {
    if (x > maxValue) return maxValue;
    if (x > minValue) return x;
    return minValue;
}

float clamp(float x, float minValue, float maxValue) {
    if (x > maxValue) return maxValue;
    if (x > minValue) return x;
    return minValue;
}

double clamp(double x, double minValue, double maxValue) {
    if (x > maxValue) return maxValue;
    if (x > minValue) return x;
    return minValue;
}

int min(int a, int b, int c) {
    if (a > b) a = b;
    if (a > c) a = c;
    return a;
}

float min(float a, float b, float c) {
    if (a > b) a = b;
    if (a > c) a = c;
    return a;
}

double min(double a, double b, double c) {
    if (a > b) a = b;
    if (a > c) a = c;
    return a;
}

float min(float a, float b, float c, float d) {
    if (a > b) a = b;
    if (a > c) a = c;
    if (a > d) a = d;
    return a;
}

int max(int a, int b, int c) {
    if (a < b) a = b;
    if (a < c) a = c;
    return a;
}

float max(float a, float b, float c) {
    if (a < b) a = b;
    if (a < c) a = c;
    return a;
}

double max(double a, double b, double c) {
    if (a < b) a = b;
    if (a < c) a = c;
    return a;
}

float max(float a, float b, float c, float d) {
    if (a < b) a = b;
    if (a < c) a = c;
    if (a < d) a = d;
    return a;
}

float smoothStep(float a, float b, float x) {
    if (x <= a) return 0.0f;
    if (x >= b) return 1.0f;
    float t = clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float fastPow(float a, float b) {
    std::int32_t bits = 0;
    std::memcpy(&bits, &a, sizeof(bits));
    float x = static_cast<float>(bits);
    x *= 1.0f / static_cast<float>(1 << 23);
    x = x - 127.0f;
    float y = x - static_cast<int>(std::floor(x));
    b *= x + (y - y * y) * 0.346607f;
    y = b - static_cast<int>(std::floor(b));
    y = (y - y * y) * 0.33971f;
    std::int32_t outBits = static_cast<std::int32_t>((b + 127.0f - y) * static_cast<float>(1 << 23));
    float out = 0.0f;
    std::memcpy(&out, &outBits, sizeof(out));
    return out;
}

}}}}  // namespace org::sunflow::math::MathUtils
