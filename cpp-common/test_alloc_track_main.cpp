#include "alloc_track.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // When tracking is off, allocations are not counted.
    CHECK(track_allocs == 0);
    {
        auto* p = new int[100];
        delete[] p;
    }
    CHECK(alloc_count.load() == 0);

    // When tracking is on, make_shared triggers operator new and bumps counters.
    track_allocs = 1;
    long before_c = alloc_count.load();
    long before_b = alloc_bytes.load();
    {
        auto sp = std::make_shared<int>(42);
        (void)sp;
    }
    CHECK(alloc_count.load() > before_c);
    CHECK(alloc_bytes.load() > before_b);
    CHECK(free_count.load() > 0);

    // Bucket boundaries match the documented layout.
    CHECK(size_to_bucket(1)    == 0);
    CHECK(size_to_bucket(16)   == 0);
    CHECK(size_to_bucket(17)   == 1);
    CHECK(size_to_bucket(1024) == 6);
    CHECK(size_to_bucket(1025) == 7);

    track_allocs = 0;
    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
