#ifndef CPP_GRAPHCHI_JAVA_RANDOM_HPP
#define CPP_GRAPHCHI_JAVA_RANDOM_HPP

#include <cstdint>

namespace cpp_graphchi {

// Bit-identical re-implementation of java.util.Random (48-bit LCG).
// For a given seed, next_double() matches Java's new Random(seed).nextDouble().
class JavaRandom {
public:
    explicit JavaRandom(int64_t seed) { set_seed(seed); }

    void set_seed(int64_t seed) {
        state_ = (static_cast<uint64_t>(seed) ^ kMult) & kMask;
    }

    uint32_t next_bits(int bits) {  // bits in [1, 32]
        state_ = (state_ * kMult + kAdd) & kMask;
        return static_cast<uint32_t>(state_ >> (48 - bits));
    }

    int32_t next_int() { return static_cast<int32_t>(next_bits(32)); }

    double next_double() {
        const uint64_t hi = static_cast<uint64_t>(next_bits(26)) << 27;
        const uint64_t lo = static_cast<uint64_t>(next_bits(27));
        return static_cast<double>(hi | lo) / static_cast<double>(1ULL << 53);
    }

private:
    static constexpr uint64_t kMult = 0x5DEECE66DULL;
    static constexpr uint64_t kAdd  = 0xBULL;
    static constexpr uint64_t kMask = (1ULL << 48) - 1;
    uint64_t state_ = 0;
};

}  // namespace cpp_graphchi
#endif
