#include "Tpcc.hpp"
#include <cstdio>
#include <cstdlib>

using namespace cpp_h2;

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}

int main() {
    // java.util.Random(0).nextInt(1000) -> 360, 948, 29, 447, 515 ...
    // (verified against a live JDK 25 `java.util.Random(0)`; see task-1-report.md)
    Rng r; rng_init(r, 0);
    int expect[5] = {360, 948, 29, 447, 515};
    for (int i = 0; i < 5; i++)
        check(rng_next_int(r, 1000) == expect[i], "nextInt(1000) parity");

    // rng_uniform is inclusive [lo,hi]; bounds hold
    Rng r2; rng_init(r2, 12345);
    for (int i = 0; i < 1000; i++) {
        int v = rng_uniform(r2, 5, 9);
        check(v >= 5 && v <= 9, "uniform bounds");
    }

    // last-name syllables: 0 -> "BARBARBAR", 999 -> "EINGEINGEING"
    char nm[64];
    tpcc_last_name(0, nm);   check(std::string(nm) == "BARBARBAR", "last_name(0)");
    tpcc_last_name(999, nm); check(std::string(nm) == "EINGEINGEING", "last_name(999)");

    // zip is 9 chars ending in "11111"
    Rng r3; rng_init(r3, 1); char zip[16];
    rng_random_zip(r3, zip);
    check(std::string(zip).size() == 9 && std::string(zip).substr(4) == "11111", "zip format");

    std::printf(failures ? "RNG TEST FAILED (%d)\n" : "RNG TEST PASSED\n", failures);
    return failures ? 1 : 0;
}
