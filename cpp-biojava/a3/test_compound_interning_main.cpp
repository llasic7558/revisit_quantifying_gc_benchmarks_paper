#include "AminoAcidCompoundSet.hpp"
#include <cstdio>

int main() {
    const auto& set = AminoAcidCompoundSet::instance();

    auto a1 = set.getCompoundForString("A");
    auto a2 = set.getCompoundForString("A");
    if (a1 != a2) {
        std::fprintf(stderr, "FAIL: 'A' returned distinct shared_ptrs\n");
        return 1;
    }
    if (a1.use_count() < 2) {
        std::fprintf(stderr, "FAIL: refcount not shared (got %ld)\n", a1.use_count());
        return 1;
    }

    auto w = set.getCompoundForString("W");
    if (!w || w->oneLetter() != 'W') {
        std::fprintf(stderr, "FAIL: W compound lookup wrong\n");
        return 1;
    }

    auto x = set.getCompoundForString("X");
    if (x != nullptr) {
        std::fprintf(stderr, "FAIL: non-canonical 'X' should return nullptr\n");
        return 1;
    }

    // Molecular weight should match constraints table
    if (w->molecularWeight() <= 0.0) {
        std::fprintf(stderr, "FAIL: W molecular weight not set\n");
        return 1;
    }

    std::fprintf(stderr, "OK\n");
    return 0;
}
