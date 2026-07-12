# c-h2 Fidelity Notes

## Source Checked

This port was audited against DaCapo 23.11-MR2 Chopin's original H2 benchmark path:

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

- SQLite-backed C database engine is now the default `./h2` path. It uses in-memory SQLite tables, primary keys, secondary indexes, prepared statements, and SQL transactions for the TPC-C-like workload. The earlier direct B-tree kernel remains available as `--engine btree` for comparison and unit coverage.
- DaCapo size presets:
  - `small`: scale 2, 400 transactions
  - `default`: scale 16, 100000 transactions
  - `large`: scale 128, 2500000 transactions
- DaCapo transaction seed schedule:
  - base seed `897523978813691`
  - seed stride `100000`
  - one deterministic seed per transaction
- DaCapo/Derby `OERandom.randomInt` behavior for transaction selection and transaction parameters used by the C driver.
- DaCapo's 8 detailed transaction buckets:
  - stock level
  - order status by name
  - order status by ID
  - payment by name
  - payment by ID
  - delivery schedule
  - new order
  - new order rollback
- Forced rollback new-order behavior uses DaCapo's invalid item sentinel and rolls back SQL-side stock/order-line/district mutations through SQLite transaction rollback.
- `delivery_schedule` is modeled as the DaCapo submitter path: it is counted as a transaction bucket and does not run the older C delivery mutation.
- `--state-stats <file>` writes deterministic table counts, key aggregates, and ordered FNV-1a hashes for final-state validation.
- `DaCapoH2TxnOracle.java` validates detailed transaction counts directly against Derby `Submitter.TX_CUM_PROB` and `OERandom`.

## Current Limits

This is still not a byte-for-byte H2/JDBC port. The default C implementation uses SQLite as the C SQL execution layer, so it intentionally avoids Java object, JDBC, H2 parser/planner, and H2 MVCC overhead. It is closer to the original database execution model than the old B-tree kernel, but it does not claim exact H2 internal behavior.

Use the label: **SQLite-backed C port of DaCapo H2's TPC-C-like workload**.

## Validation

Run:

```sh
make -C benchmarks/c-h2 test
make -C benchmarks/c-h2 test-equivalence
make -C benchmarks/c-h2 test-validation
```

The equivalence tests run both `small` and `default`. For `default`, the C run completes scale 16 / 100000 transactions, emits 100000 transaction result rows, writes workload stats, and its detailed transaction counts match the DaCapo oracle exactly.
The tests also verify SQLite final-state summary shape and deterministic hashes. Full row-by-row equivalence against original H2 tables is still out of scope.
