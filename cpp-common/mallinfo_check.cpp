#include "mallinfo_check.hpp"
#include "alloc_track.hpp"
#include <cstdlib>

#if defined(__linux__) && defined(__GLIBC__)
#  include <malloc.h>
#endif

long get_mallinfo_total_bytes() {
#if defined(__linux__) && defined(__GLIBC__)
    struct mallinfo2 mi = mallinfo2();
    return static_cast<long>(mi.uordblks) + static_cast<long>(mi.hblkhd);
#else
    return 0;
#endif
}

void print_mallinfo_summary(std::FILE* out) {
    long total = get_mallinfo_total_bytes();
    if (total > 0)
        std::fprintf(out, "mallinfo2.uordblks+hblkhd=%ld\n", total);
    else
        std::fprintf(out, "mallinfo2 unavailable on this platform\n");
}

void print_t1_t3_agreement(std::FILE* out) {
    long t1 = alloc_bytes.load();
    long t3 = get_mallinfo_total_bytes();
    if (t3 == 0) { std::fprintf(out, "T3 unavailable; skipping agreement check\n"); return; }
    if (t1 == 0) { std::fprintf(out, "T1=0; skipping agreement check\n"); return; }
    double drift = static_cast<double>(std::labs(t1 - t3)) / static_cast<double>(t1);
    std::fprintf(out, "T1=%ld T3=%ld drift=%.2f%%%s\n",
                 t1, t3, drift * 100.0,
                 drift > 0.20 ? " *** DRIFT > 20%: one of T1/T3 is undercounting ***" : "");
}
