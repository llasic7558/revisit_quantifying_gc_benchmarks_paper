#include "alloc_track.hpp"
#include "mallinfo_check.hpp"
#include <cstdio>
#include <memory>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // On Linux/glibc, after a live allocation, mallinfo must report > 0.
    // On other platforms, the reader returns 0 and that is also OK — the
    // agreement check handles it gracefully.
    auto live = std::make_shared<std::vector<int>>(1000, 42);
    long t3 = get_mallinfo_total_bytes();
#if defined(__linux__) && defined(__GLIBC__)
    CHECK(t3 > 0);
#else
    CHECK(t3 == 0);
#endif

    // print_mallinfo_summary prints something either way (does not crash).
    print_mallinfo_summary(stderr);

    // Agreement check with T1 on: should not crash.
    track_allocs = 1;
    auto also_live = std::make_shared<int>(7);
    (void)also_live;
    print_t1_t3_agreement(stderr);
    track_allocs = 0;

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
