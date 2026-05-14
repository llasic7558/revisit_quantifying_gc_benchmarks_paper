#include "alloc_track.hpp"
#include "bench_driver.hpp"
#include "mallinfo_check.hpp"
#include "fasta.hpp"
#include "formatter.hpp"
#include "properties.hpp"
#include <cstdio>
#include <cstring>
#include <memory>

static const char* preset_to_path(const char* size) {
    if (!std::strcmp(size, "small"))   return "data/PF00104_small.fasta";
    if (!std::strcmp(size, "default")) return "data/human_assoc_gold_strains_gg16S_aligned.fasta";
    if (!std::strcmp(size, "large"))   return "data/slice_28f_519R_gg_norm_tax.fasta";
    return nullptr;
}

int main(int argc, char** argv) {
    bench::Args args;
    int rc = bench::parse_args(argc, argv, args, preset_to_path, "scratch/biojava.out");
    if (rc != 0) return rc;  // 1 = --help, 2 = parse error

    track_allocs = args.alloc_stats ? 1 : 0;

    for (int iter = 0; iter < args.iterations; iter++) {
        std::FILE* out = std::fopen(args.output, "w");
        if (!out) { std::perror(args.output); return 1; }
        format_csv_header(out);

        auto reader = FastaReader::open(args.input);
        if (!reader) { std::perror(args.input); return 1; }

        int n = 0;
        while (auto seq = reader->next_sequence()) {
            n++;
            auto row = std::make_unique<PropertyRow>();
            row->name = seq->name;
            compute_all(seq, *row);
            format_csv_row(*row, out);
            format_progress(n, stdout);
        }
        std::fputc('\n', stdout);
        std::fclose(out);
    }

    if (args.alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
