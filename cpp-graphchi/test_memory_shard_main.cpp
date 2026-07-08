#include "memory_shard.hpp"
#include <cstdio>

int main() {
    using namespace cpp_graphchi;
    MemoryShard s(0, 100);
    s.alloc_arrays(8);
    const int32_t src[8] = {2, 2, 3, 5, 5, 5, 7, 9};
    const int32_t dst[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    const float   w  [8] = {1, 2, 3, 4, 5, 6, 7, 8};
    for (int i = 0; i < 8; i++) { s.src[i] = src[i]; s.dst[i] = dst[i]; s.weight[i] = w[i]; }
    s.build_src_offsets();

    int64_t f, l;
    struct Case { int32_t lo, hi; int64_t ef, el; };
    const Case cases[] = {
        {2, 3, 0, 2}, {5, 6, 3, 6}, {4, 6, 3, 6},
        {0, 2, 0, 0}, {10, 20, 0, 0}, {0, 100, 0, 8},
    };
    for (const auto& c : cases) {
        s.src_range(c.lo, c.hi, f, l);
        if (f != c.ef || l != c.el) {
            std::fprintf(stderr, "range[%d,%d) = [%lld,%lld) want [%lld,%lld)\n",
                         c.lo, c.hi, static_cast<long long>(f), static_cast<long long>(l), static_cast<long long>(c.ef), static_cast<long long>(c.el));
            return 1;
        }
    }
    std::printf("memory_shard: src_range correct on 8-edge fixture\n");
    return 0;
}
