#include "IntsRef.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Default ctor
    {
        lucene::IntsRef r;
        CHECK(r.length == 0);
    }
    // Constructor from vector
    {
        std::vector<int32_t> v = {1, 2, 3, 4};
        lucene::IntsRef r(v);
        CHECK(r.length == 4);
        CHECK(r.ints[0] == 1);
        CHECK(r.ints[3] == 4);
    }
    // intsEquals
    {
        lucene::IntsRef a({1, 2, 3}), b({1, 2, 3}), c({1, 2, 4});
        CHECK(a.intsEquals(b));
        CHECK(!a.intsEquals(c));
    }
    // compareTo (lexicographic)
    {
        lucene::IntsRef a({1, 2, 3}), b({1, 2, 4}), c({1, 2});
        CHECK(a.compareTo(b) < 0);
        CHECK(a.compareTo(c) > 0);  // longer > shorter if prefix matches
    }
    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
