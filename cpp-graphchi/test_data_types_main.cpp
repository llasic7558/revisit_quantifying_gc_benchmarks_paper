#include "chi_vertex.hpp"
#include "huge_double_matrix.hpp"
#include "java_random.hpp"
#include <cstdio>

int main() {
    using namespace cpp_graphchi;

    // ChiVertex accumulates edges in insertion order.
    ChiVertex v(7);
    v.reserve(2);
    v.add_edge(3, 1.5f);
    v.add_edge(9, 2.5f);
    if (v.id() != 7 || v.num_edges() != 2) { std::fprintf(stderr, "vertex meta wrong\n"); return 1; }
    if (v.edge(0).neighbor != 3 || v.edge(1).neighbor != 9) { std::fprintf(stderr, "edge order wrong\n"); return 1; }

    // HugeDoubleMatrix.randomize == row-major JavaRandom sequence.
    HugeDoubleMatrix m(3, 4);   // 12 doubles
    JavaRandom rng(42);
    m.randomize(rng);
    JavaRandom check(42);
    for (int32_t r = 0; r < 3; r++) {
        const double* row = m.row(r);
        for (int32_t c = 0; c < 4; c++) {
            double want = check.next_double();
            if (row[c] != want) { std::fprintf(stderr, "randomize order wrong at (%d,%d)\n", r, c); return 1; }
        }
    }
    std::printf("data_types: ChiVertex + HugeDoubleMatrix randomize order correct\n");
    return 0;
}
