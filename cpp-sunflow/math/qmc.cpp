#include "qmc.hpp"

#include <array>

namespace org { namespace sunflow { namespace math { namespace QMC {

namespace {

constexpr int kNum = 128;
constexpr double kUIntScale = 4294967296.0;

int nextPrime(int p) {
    p = p + (p & 1) + 1;
    while (true) {
        int div = 3;
        bool isPrime = true;
        while (isPrime && ((div * div) <= p)) {
            isPrime = ((p % div) != 0);
            div += 2;
        }
        if (isPrime) {
            return p;
        }
        p += 2;
    }
}

struct Tables {
    std::array<std::vector<int>, kNum> sigma;
    std::array<int, kNum> primes;

    Tables() : sigma(), primes() {
        primes[0] = 2;
        for (int i = 1; i < kNum; ++i) {
            primes[i] = nextPrime(primes[i - 1]);
        }
        std::vector<std::vector<int>> table(static_cast<std::size_t>(primes[kNum - 1] + 1));
        table[2] = std::vector<int>{0, 1};
        for (int i = 3; i <= primes[kNum - 1]; ++i) {
            table[i].assign(static_cast<std::size_t>(i), 0);
            if ((i & 1) == 0) {
                const auto& prev = table[i >> 1];
                for (std::size_t j = 0; j < prev.size(); ++j) {
                    table[i][j] = 2 * prev[j];
                }
                for (std::size_t j = 0; j < prev.size(); ++j) {
                    table[i][prev.size() + j] = 2 * prev[j] + 1;
                }
            } else {
                const auto& prev = table[i - 1];
                int med = (i - 1) >> 1;
                for (int j = 0; j < med; ++j) {
                    table[i][j] = prev[j] + ((prev[j] >= med) ? 1 : 0);
                }
                table[i][med] = med;
                for (int j = 0; j < med; ++j) {
                    table[i][med + j + 1] = prev[j + med] + ((prev[j + med] >= med) ? 1 : 0);
                }
            }
        }
        for (int i = 0; i < kNum; ++i) {
            sigma[i] = table[primes[i]];
        }
    }
};

const Tables& tables() {
    static const Tables t;
    return t;
}

int primeForDimension(int d) {
    const auto& t = tables();
    if (d < 0) {
        d = 0;
    }
    if (d < kNum) {
        return t.primes[static_cast<std::size_t>(d)];
    }
    int p = t.primes[kNum - 1];
    for (int i = kNum; i <= d; ++i) {
        p = nextPrime(p);
    }
    return p;
}

std::uint32_t reverseBits(std::uint32_t bits) {
    bits = (bits << 16) | (bits >> 16);
    bits = ((bits & 0x00ff00ffu) << 8) | ((bits & 0xff00ff00u) >> 8);
    bits = ((bits & 0x0f0f0f0fu) << 4) | ((bits & 0xf0f0f0f0u) >> 4);
    bits = ((bits & 0x33333333u) << 2) | ((bits & 0xccccccccu) >> 2);
    bits = ((bits & 0x55555555u) << 1) | ((bits & 0xaaaaaaaau) >> 1);
    return bits;
}

}  // namespace

double riVDC(std::int32_t bits, std::int32_t r) {
    std::uint32_t b = reverseBits(static_cast<std::uint32_t>(bits));
    b ^= static_cast<std::uint32_t>(r);
    return static_cast<double>(b) / kUIntScale;
}

double riS(std::int32_t i, std::int32_t r) {
    std::uint32_t iu = static_cast<std::uint32_t>(i);
    std::uint32_t ru = static_cast<std::uint32_t>(r);
    for (std::uint32_t v = 1u << 31; iu != 0; iu >>= 1, v ^= v >> 1) {
        if ((iu & 1u) != 0u) {
            ru ^= v;
        }
    }
    return static_cast<double>(static_cast<std::int32_t>(ru)) / kUIntScale;
}

double riLP(std::int32_t i, std::int32_t r) {
    std::uint32_t iu = static_cast<std::uint32_t>(i);
    std::uint32_t ru = static_cast<std::uint32_t>(r);
    for (std::uint32_t v = 1u << 31; iu != 0; iu >>= 1, v |= v >> 1) {
        if ((iu & 1u) != 0u) {
            ru ^= v;
        }
    }
    return static_cast<double>(static_cast<std::int32_t>(ru)) / kUIntScale;
}

double halton(int d, int i) {
    switch (d) {
        case 0:
            return static_cast<double>(reverseBits(static_cast<std::uint32_t>(i))) / kUIntScale;
        case 1: {
            double v = 0.0;
            double inv = 1.0 / 3.0;
            double p;
            int n;
            for (p = inv, n = i; n != 0; p *= inv, n /= 3) {
                v += (n % 3) * p;
            }
            return v;
        }
        default:
            break;
    }
    const auto& t = tables();
    int base = primeForDimension(d);
    const std::vector<int>* perm = d >= 0 && d < kNum ? &t.sigma[static_cast<std::size_t>(d)] : nullptr;
    double v = 0.0;
    double inv = 1.0 / base;
    double p;
    int n;
    for (p = inv, n = i; n != 0; p *= inv, n /= base) {
        int digit = n % base;
        v += (perm ? (*perm)[static_cast<std::size_t>(digit)] : digit) * p;
    }
    return v;
}

double mod1(double x) {
    return x - static_cast<int>(x);
}

std::vector<int> generateSigmaTable(int n) {
    std::vector<int> sigma(static_cast<std::size_t>(n), 0);
    for (int i = 0; i < n; ++i) {
        int digit = n;
        sigma[static_cast<std::size_t>(i)] = 0;
        for (int bits = i; bits != 0; bits >>= 1) {
            digit >>= 1;
            if ((bits & 1) != 0) {
                sigma[static_cast<std::size_t>(i)] += digit;
            }
        }
    }
    return sigma;
}

}}}}  // namespace org::sunflow::math::QMC
