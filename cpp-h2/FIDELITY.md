# cpp-h2 Fidelity Notes

## Source Checked

This port was audited against DaCapo 23.11-MR2 Chopin's original H2 benchmark path
(same source set as `c-h2/FIDELITY.md`, which this port's SQL/RNG/state-stats logic is
translated from):

- `META-INF/cnf/h2.cnf`
- `org.dacapo.harness.H2`
- `org.dacapo.h2.TPCC`
- `org.dacapo.h2.TPCCSubmitter`
- `org.dacapo.h2.Operation`
- `org.apache.derbyTesting.system.oe.client.Submitter`
- `org.apache.derbyTesting.system.oe.util.OERandom`

The relevant local artifacts are:

- `../dacapo-23.11-MR2-chopin.jar`
- `../dacapo-23.11-MR2-chopin/jar/h2/dacapo-h2.jar`
- `../dacapo-23.11-MR2-chopin/jar/lib/derby/derbyTesting.jar`
- `../dacapo-23.11-MR2-chopin/jar/lib/h2/h2-2.2.220.jar`

## Implemented

`cpp-h2` is an idiomatic-C++, SQLite-backed re-expression of `c-h2`'s workload — not a
mechanical transliteration of the C port:

- RAII `Db`/`Stmt` wrappers (`Sqlite.hpp`/`Sqlite.cpp`) around the SQLite C API, replacing
  `c-h2`'s manual open/prepare/finalize/close bookkeeping.
- A `Rng` (`Tpcc.hpp`/`Tpcc.cpp`) that reproduces `OERandom`/`java.util.Random`'s LCG
  bit-for-bit, with the same base seed (`897523978813691`) and seed stride (`100000`) used
  for both data population and per-transaction parameter generation.
- Schema DDL and bulk data population (`Schema.hpp`/`Schema.cpp`) translated from
  `c-h2`'s SQLite engine: warehouse/district/customer/item/stock/orders/order-line/
  new-order/history tables, primary keys, and secondary indexes.
- All 8 DaCapo/Derby transaction bodies (`Transactions.hpp`/`Transactions.cpp`): stock
  level, order status by name, order status by ID, payment by name, payment by ID,
  delivery schedule, new order, and new order with forced rollback (DaCapo's invalid-item
  sentinel), each run as a SQLite transaction via the RAII wrappers.
- Deterministic final-state summary writer (`StateStats.hpp`/`StateStats.cpp`): table row
  counts, key aggregates, and ordered FNV-1a hashes per table, matching `c-h2`'s
  `--state-stats` output format.
- CLI (`main.cpp`/`H2.cpp`): `-s small|default|large -t 1 -n N -o <dir> --state-stats
  <path> --alloc-stats`, matching the repo's native CLI convention. `-t 1` is the only
  supported/tested mode (DaCapo's Java harness runs multiple terminals/threads by
  default; both `c-h2` and `cpp-h2` are single-threaded to keep the SQL execution path
  directly comparable and remove thread-scheduling nondeterminism from the equivalence
  surface).

## Validation Gates + Results (PASSING)

All gates below were run against the actual `cpp-h2` and `c-h2` binaries built from this
branch (`cpp-h2-port`), not asserted from memory:

- **Byte-identical `h2.out0` vs `c-h2`** at `small` (scale 2 / 400 txns) and `default`
  (scale 16 / 100000 txns) — PASS.
- **Byte-identical state-stats JSON** vs `c-h2` at `small` and `default` — PASS.
- **DaCapo oracle transaction-mix counts** (`Submitter.TX_CUM_PROB` / `OERandom`-derived
  bucket counts) match at `small` and `default` — PASS.
- **Determinism**: repeated runs at the same size produce identical output — PASS.
- **Unit tests**: TPC-C RNG parity (`cpp_h2_test_tpcc_rng`), RAII SQLite wrapper
  (`cpp_h2_test_sqlite`), schema/row-count sanity (`cpp_h2_test_schema`), end-to-end smoke
  (`cpp_h2_test_smoke`) — all PASS.

### Actual run (this validation pass)

```
ctest --test-dir build --output-on-failure -R cpp_h2
  100% tests passed, 0 tests failed out of 4
  cpp_h2_tpcc_rng   Passed  0.56 sec
  cpp_h2_sqlite     Passed  0.50 sec
  cpp_h2_schema     Passed  2.29 sec
  cpp_h2_smoke      Passed  4.73 sec

python3 -m pytest cpp-h2/test_cpp_h2_equivalence.py -v
  8 passed in 127.50s
  test_output_byte_identical_to_c[small-2-400]        PASSED
  test_output_byte_identical_to_c[default-16-100000]  PASSED
  test_state_stats_byte_identical_to_c[small-2-400]       PASSED
  test_state_stats_byte_identical_to_c[default-16-100000] PASSED
  test_row_count_and_ids[small-2-400]      PASSED
  test_row_count_and_ids[default-16-100000] PASSED
  test_dacapo_oracle_counts                PASSED
  test_determinism                         PASSED
```

## Caveats

- **Allocation profile ≈ c-h2, NOT Java.** This port's allocation behavior tracks its C
  sibling (`c-h2`), which is SQLite-backed — it does **not** isolate GC cost and must not
  be read as a proxy for H2/JDBC's Java allocation churn. `h2` is already classified as
  output-equivalent-but-allocation-divergent in `docs/allocation-fidelity.md`; this port
  does not change that classification.
- **`--alloc-stats` under-counts.** SQLite allocates internally via its own `malloc`
  calls, which are invisible to `cpp-common`'s T1 `operator new`/`operator delete`
  interposer. The reported allocation counts/bytes reflect only the small sliver of
  C++-level heap traffic in this port's own code (RAII wrapper bookkeeping, `std::string`/
  STL containers), not SQLite's internal buffer/page allocations — treat `--alloc-stats`
  output here as a floor, not a total.
- **Not a byte-for-byte H2/JDBC port.** There is no H2 SQL parser/planner, no H2 MVCC
  storage engine, and no JDBC result-set/row object graph. The equivalence contract is
  checked against `c-h2` (byte-identical output and state-stats), with DaCapo oracle
  transaction-mix counts as an independent secondary cross-check — not against literal H2
  internals.
- **Equivalence surface is `h2.out0` + state-stats only.** `cpp-h2` intentionally does not
  emit the separate workload-stats JSON that `c-h2` can write; the `WorkloadStats` counters
  are still tracked internally (to drive the transaction bodies) but are not part of the
  equivalence contract, which is the per-transaction `h2.out0` rows plus the `--state-stats`
  summary. stdout progress banners also differ from `c-h2` by design and are not compared.
- **Label to use**: idiomatic-C++ (SQLite-backed) port of DaCapo H2's TPC-C-like workload.

## Reproduction Commands

```sh
cd benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j --target cpp_h2 cpp_h2_test_tpcc_rng cpp_h2_test_sqlite cpp_h2_test_schema cpp_h2_test_smoke
ctest --test-dir build --output-on-failure -R cpp_h2
make -C c-h2
python3 -m pytest cpp-h2/test_cpp_h2_equivalence.py -v
```
