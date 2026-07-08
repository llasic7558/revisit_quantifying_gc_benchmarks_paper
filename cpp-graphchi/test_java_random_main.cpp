#include "java_random.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

int main() {
    const char* path = "../c-graphchi/golden/java_random_seed42.txt";
    std::FILE* f = std::fopen(path, "r");
    if (!f) { std::fprintf(stderr, "cannot open %s\n", path); return 2; }
    std::vector<double> golden;
    char line[64];
    while (std::fgets(line, sizeof(line), f)) {
        if (line[0] == '\n' || line[0] == '\0') continue;
        golden.push_back(std::strtod(line, nullptr));  // parses 0x1.xxxp-1 hex floats
    }
    std::fclose(f);
    if (golden.size() < 100) { std::fprintf(stderr, "golden too short: %zu\n", golden.size()); return 2; }

    cpp_graphchi::JavaRandom rng(42);
    for (size_t i = 0; i < golden.size(); i++) {
        double got = rng.next_double();
        if (got != golden[i]) {
            std::fprintf(stderr, "mismatch at %zu: got %a want %a\n", i, got, golden[i]);
            return 1;
        }
    }
    std::printf("java_random: %zu nextDouble() values bit-identical to Java\n", golden.size());
    return 0;
}
