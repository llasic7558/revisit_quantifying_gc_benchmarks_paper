# Revisit Quantifying GC Benchmarks Paper

This repository contains the final honors thesis PDF and the benchmark result
artifacts used for the paper on revisiting garbage-collection performance
measurements with explicit-memory C/C++ baselines.

## Contents

- `final_Honors_Thesis.pdf` - final paper.
- `results/raw.jsonl` - per-trial benchmark measurements, including runtime,
  peak RSS, perf counters, configuration, and provenance metadata.
- `results/summary.csv` - aggregated statistics by benchmark, configuration,
  and metric.
- `results/plots/` - generated figures used for analysis and presentation.
- `results/phase1_opt_asan_only/` - focused AddressSanitizer/optimization
  experiment outputs.

## Notes

The source benchmark implementations and harness live in the companion
`revisit_quantifying_gc/benchmarks` workspace. This repository is intended as a
compact paper artifact: it preserves the final writeup and the processed data
needed to inspect or regenerate the reported figures.
