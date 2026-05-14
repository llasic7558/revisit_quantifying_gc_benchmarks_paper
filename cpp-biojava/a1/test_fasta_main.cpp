#include "fasta.hpp"
#include "protein_sequence.hpp"
#include <cstdio>
#include <cstring>
#include <string>

static int failures = 0;

static void check_clean(const char* in, const char* expected, const char* label) {
    std::string s = in;
    clean_sequence(s);
    if (s != expected) {
        std::fprintf(stderr, "FAIL [%s]: \"%s\" -> \"%s\" (expected \"%s\")\n",
                     label, in, s.c_str(), expected);
        failures++;
    }
}

int main() {
    check_clean("ACDEFGHIK", "ACDEFGHIK", "basic canonical");
    check_clean("AC-DE.FG", "AC-DE-FG", "gap kept; '.' replaced with '-'");
    check_clean("A C\tD\nE\r F", "ACDEF", "whitespace stripped");
    check_clean("acdefg", "ACDEFG", "lowercase folded");
    check_clean("ACGT", "ACGT", "ACGT-as-AA (16S quirk)");
    check_clean("AC.GT-", "AC-GT-", "16S + '.' replaced with '-'");
    check_clean("MKFL\nVLLF\r\nNILCLFPVLA",
                "MKFLVLLFNILCLFPVLA", "multi-line whitespace stripped");

    {
        std::string ws = "   \t\n\r ";
        clean_sequence(ws);
        if (!ws.empty()) { std::fprintf(stderr, "FAIL [whitespace-only]: length %zu\n", ws.size()); failures++; }
    }

    if (failures) { std::fprintf(stderr, "%d fasta failures\n", failures); return 1; }
    std::fprintf(stderr, "All fasta tests passed\n");
    return 0;
}
