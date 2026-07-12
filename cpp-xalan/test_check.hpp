// test_check.hpp — assertion helper for cpp-xalan unit-test mains.
//
// ctest builds these under CMAKE_BUILD_TYPE=Release, which defines NDEBUG and
// compiles out <cassert> assert(). Use CHECK() instead: it is never stripped,
// prints a FAIL line with the failing expression + line, and returns 1 from
// main() so the test genuinely fails. Mirrors the house pattern used by
// cpp-sunflow's test mains.
#ifndef CPP_XALAN_TEST_CHECK_HPP
#define CPP_XALAN_TEST_CHECK_HPP

#include <cstdio>

// Usage: inside int main(), `CHECK(cond);` — returns 1 on failure.
#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            std::fprintf(stderr, "FAIL: %s  (%s:%d)\n", #cond,             \
                         __FILE__, __LINE__);                              \
            return 1;                                                      \
        }                                                                  \
    } while (0)

#endif  // CPP_XALAN_TEST_CHECK_HPP
