#include "hilbert_bucket_order.hpp"

#include <cstdint>

namespace org { namespace sunflow { namespace core { namespace bucket {

std::vector<int> HilbertBucketOrder::getBucketSequence(int nbw, int nbh) const {
    int hi = 0;
    int hn = 0;
    while (((1 << hn) < nbw || (1 << hn) < nbh) && hn < 16) {
        ++hn;
    }
    int hN = 1 << (2 * hn);
    int n = nbw * nbh;
    std::vector<int> coords(static_cast<std::size_t>(2 * n), 0);
    for (int i = 0; i < n; ++i) {
        int hx;
        int hy;
        do {
            std::uint32_t s = static_cast<std::uint32_t>(hi);
            int comp;
            int swap;
            std::uint32_t cs;
            std::uint32_t t;
            std::uint32_t sr;
            s = s | (0x55555555u << (2 * hn));
            sr = (s >> 1) & 0x55555555u;
            cs = ((s & 0x55555555u) + sr) ^ 0x55555555u;
            cs = cs ^ (cs >> 2);
            cs = cs ^ (cs >> 4);
            cs = cs ^ (cs >> 8);
            cs = cs ^ (cs >> 16);
            swap = static_cast<int>(cs & 0x55555555u);
            comp = static_cast<int>((cs >> 1) & 0x55555555u);
            t = (s & static_cast<std::uint32_t>(swap)) ^ static_cast<std::uint32_t>(comp);
            s = s ^ sr ^ t ^ (t << 1);
            s = s & ((1u << (2 * hn)) - 1u);
            t = (s ^ (s >> 1)) & 0x22222222u;
            s = s ^ t ^ (t << 1);
            t = (s ^ (s >> 2)) & 0x0C0C0C0Cu;
            s = s ^ t ^ (t << 2);
            t = (s ^ (s >> 4)) & 0x00F000F0u;
            s = s ^ t ^ (t << 4);
            t = (s ^ (s >> 8)) & 0x0000FF00u;
            s = s ^ t ^ (t << 8);
            hx = static_cast<int>(s >> 16);
            hy = static_cast<int>(s & 0xFFFFu);
            ++hi;
        } while ((hx >= nbw || hy >= nbh || hx < 0 || hy < 0) && hi < hN);
        coords[static_cast<std::size_t>(2 * i)] = hx;
        coords[static_cast<std::size_t>(2 * i + 1)] = hy;
    }
    return coords;
}

}}}}  // namespace org::sunflow::core::bucket
