#include "bench_driver.hpp"
#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

static const char* preset(const char* size) {
    if (!std::strcmp(size, "small"))   return "/tmp/small.in";
    if (!std::strcmp(size, "default")) return "/tmp/default.in";
    if (!std::strcmp(size, "large"))   return "/tmp/large.in";
    return nullptr;
}

int main() {
    // Case 1: -s small sets input via preset.
    {
        const char* argv[] = {"prog", "-s", "small"};
        bench::Args a;
        int rc = bench::parse_args(3, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 0);
        CHECK(a.input != nullptr);
        CHECK(!std::strcmp(a.input, "/tmp/small.in"));
        CHECK(!std::strcmp(a.output, "default.out"));
        CHECK(a.iterations == 1);
        CHECK(a.threads == 1);
        CHECK(a.alloc_stats == false);
    }

    // Case 2: -i overrides, -o overrides, -n sets iterations, -t sets threads, --alloc-stats toggles.
    {
        const char* argv[] = {"prog", "-i", "custom.in", "-o", "custom.out",
                              "-n", "3", "-t", "4", "--alloc-stats"};
        bench::Args a;
        int rc = bench::parse_args(10, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 0);
        CHECK(!std::strcmp(a.input, "custom.in"));
        CHECK(!std::strcmp(a.output, "custom.out"));
        CHECK(a.iterations == 3);
        CHECK(a.threads == 4);
        CHECK(a.alloc_stats == true);
    }

    // Case 3: missing -s/-i returns 2.
    {
        const char* argv[] = {"prog"};
        bench::Args a;
        int rc = bench::parse_args(1, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 2);
    }

    // Case 4: bad size returns 2.
    {
        const char* argv[] = {"prog", "-s", "tiny"};
        bench::Args a;
        int rc = bench::parse_args(3, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 2);
    }

    // Case 5: --help returns 1.
    {
        const char* argv[] = {"prog", "--help"};
        bench::Args a;
        int rc = bench::parse_args(2, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 1);
    }

    // Case 6: unknown arg returns 2.
    {
        const char* argv[] = {"prog", "-s", "small", "--weird"};
        bench::Args a;
        int rc = bench::parse_args(4, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 2);
    }

    // Case 7: iterations and threads clamped to >=1.
    {
        const char* argv[] = {"prog", "-s", "small", "-n", "0", "-t", "-5"};
        bench::Args a;
        int rc = bench::parse_args(7, const_cast<char**>(argv), a, preset, "default.out");
        CHECK(rc == 0);
        CHECK(a.iterations == 1);
        CHECK(a.threads == 1);
    }

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
