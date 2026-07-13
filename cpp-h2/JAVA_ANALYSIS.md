# cpp-h2: Java Workload Analysis

## Source Checked

This port (and its C sibling, `c-h2`) was audited against DaCapo 23.11-MR2 Chopin's
original H2 benchmark path:

- `META-INF/cnf/h2.cnf`
- `org.dacapo.harness.H2`
- `org.dacapo.h2.TPCC`
- `org.dacapo.h2.TPCCSubmitter`
- `org.dacapo.h2.Operation`
- `org.apache.derbyTesting.system.oe.client.Submitter`
- `org.apache.derbyTesting.system.oe.util.OERandom`

The relevant upstream artifacts are:

- `../dacapo-23.11-MR2-chopin.jar`
- `../dacapo-23.11-MR2-chopin/jar/h2/dacapo-h2.jar`
- `../dacapo-23.11-MR2-chopin/jar/lib/derby/derbyTesting.jar`
- `../dacapo-23.11-MR2-chopin/jar/lib/h2/h2-2.2.220.jar`

Entry point chain: `org.dacapo.harness.H2` sets up the harness and drives
`org.dacapo.h2.TPCC`, which wires an in-process H2 database and runs the workload via
Derby's TPC-C-style `oe` package — `Submitter` (transaction selection and dispatch) and
`OERandom` (the deterministic RNG used for both data population and transaction
parameter generation).

## Workload Shape

- **Sizes**: `small` = scale 2 / 400 transactions; `default` = scale 16 / 100000
  transactions (matches `dacapo-23.11-MR2-chopin`'s `h2.cnf` presets).
- **RNG seeding**: base seed `897523978813691`, seed stride `100000`, one deterministic
  seed drawn per transaction — reproduced bit-for-bit from `OERandom`'s LCG so that
  transaction type selection and parameter generation match Derby's reference exactly.
- **Transaction mix**: 8 detailed buckets with cumulative probabilities taken from
  `Submitter.TX_CUM_PROB`: stock level, order status by name, order status by ID,
  payment by name, payment by ID, delivery schedule, new order, and new order rollback
  (the forced-rollback branch of new order using DaCapo's invalid-item sentinel).
- **Threading**: DaCapo's Java harness runs `per_cpu` terminals/threads by default; both
  `c-h2` and `cpp-h2` are single-threaded here (`-t 1` is the only supported/tested mode)
  — this keeps the SQL execution path directly comparable and removes thread-scheduling
  nondeterminism from the equivalence surface.
- **Outputs**: per-transaction result rows (`txn_id`, `txn_type`, `result`) plus a final
  database-state summary (table counts, key aggregates, and ordered FNV-1a hashes per
  table) used to validate that the populate + transaction-execution path left the
  database in the same state as the C reference.

## What This Tests

This benchmark exercises an OLTP TPC-C order-entry transaction mix against a SQL
database: new-order insertion with multi-table joins, indexed customer/order lookups by
name and by ID, stock-level range scans, payment postings with balance updates, and
delivery-schedule bookkeeping — a mix that stresses index lookups, range scans, small
multi-statement transactions (with occasional rollback), and, in the original Java
benchmark, substantial allocation churn from JDBC result-set/row objects and H2's
internal MVCC/object-graph machinery. **This C++ port is SQLite-backed** (as is its C
sibling `c-h2`): it reproduces the DaCapo/Derby transaction-selection and data-generation
RNG exactly, and its transaction outcomes and final database state are byte-identical to
the C reference, but it does not and cannot reproduce H2's own JDBC/Java object-allocation
behavior — the GC-relevant allocation churn from that layer is out of scope for this port,
by design (see `../docs/allocation-fidelity.md`, which lists `xalan`-class benchmarks,
including `h2`, as output-equivalent but allocation-divergent).

## Relationship to c-h2

`cpp-h2` is a from-scratch idiomatic C++ re-expression of `c-h2`'s workload (RAII SQLite
wrappers, typed schema/transaction modules, `std::string`/STL containers in place of raw
buffers) — not a mechanical transliteration. The equivalence contract is therefore
checked against `c-h2`, not directly against the DaCapo oracle for every assertion:
`test_cpp_h2_equivalence.py`'s primary gate is byte-identical `h2.out0` and state-stats
JSON against `c-h2` at both `small` and `default`, with DaCapo oracle transaction-mix
counts checked as a secondary, independent cross-check.
