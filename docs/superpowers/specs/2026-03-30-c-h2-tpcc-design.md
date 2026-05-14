# Design: c-h2 — TPC-C Database Benchmark in C

**Date**: 2026-03-30
**Status**: Approved
**Benchmark**: DaCapo h2 (H2 2.2.220, TPC-C-like workload)

## Overview

C implementation of the DaCapo h2 benchmark's TPC-C workload. Implements an in-memory relational database with B-tree indexes, executing 5 transaction types against a 9-table TPC-C schema. Same algorithm as H2's in-memory engine, idiomatic C with `malloc`/`free`.

Follows established conventions from c-luindex, c-lusearch, c-sunflow, c-xalan.

## TPC-C Workload

The benchmark models a wholesale supplier with warehouses, districts, customers, orders, and stock. Five transaction types execute at TPC-C standard ratios:

| Transaction | Ratio | Behavior |
|------------|-------|----------|
| New Order | 44.8% | Insert order + order lines, update stock/district |
| Payment | 42.8% | Update customer balance, insert history |
| Order Status | 4.1% | Read customer's latest order + lines |
| Delivery | 4.5% | Process oldest pending order per district, delete from NewOrder |
| Stock Level | 3.0% | Count low-stock items from recent orders |

### Size Presets (matching DaCapo)

| Size | Warehouses | Transactions | Threads |
|------|-----------|-------------|---------|
| small | 2 | 400 | 1 |
| default | 16 | 100,000 | 1 |
| large | 128 | 2,500,000 | 1 |

## Schema (9 tables, standard TPC-C)

```c
// Warehouse: 1 row per warehouse
typedef struct {
    int32_t  w_id;
    char     w_name[11];
    char     w_street_1[21], w_street_2[21];
    char     w_city[21], w_state[3], w_zip[10];
    double   w_tax;
    double   w_ytd;
} Warehouse;

// District: 10 per warehouse
typedef struct {
    int32_t  d_id, d_w_id;
    char     d_name[11];
    char     d_street_1[21], d_street_2[21];
    char     d_city[21], d_state[3], d_zip[10];
    double   d_tax;
    double   d_ytd;
    int32_t  d_next_o_id;
} District;

// Customer: 3000 per district
typedef struct {
    int32_t  c_id, c_d_id, c_w_id;
    char     c_first[17], c_middle[3], c_last[17];
    char     c_street_1[21], c_street_2[21];
    char     c_city[21], c_state[3], c_zip[10];
    char     c_phone[17];
    char     c_since[20];       // timestamp string
    char     c_credit[3];       // "GC" or "BC"
    double   c_credit_lim;
    double   c_discount;
    double   c_balance;
    double   c_ytd_payment;
    int32_t  c_payment_cnt;
    int32_t  c_delivery_cnt;
    char     c_data[501];
} Customer;

// History: append-only
typedef struct {
    int32_t  h_c_id, h_c_d_id, h_c_w_id;
    int32_t  h_d_id, h_w_id;
    char     h_date[20];
    double   h_amount;
    char     h_data[25];
} History;

// Order
typedef struct {
    int32_t  o_id, o_d_id, o_w_id, o_c_id;
    char     o_entry_d[20];
    int32_t  o_carrier_id;
    int32_t  o_ol_cnt;
    int32_t  o_all_local;
} Order;

// NewOrder (pending orders)
typedef struct {
    int32_t  no_o_id, no_d_id, no_w_id;
} NewOrder;

// OrderLine
typedef struct {
    int32_t  ol_o_id, ol_d_id, ol_w_id, ol_number;
    int32_t  ol_i_id, ol_supply_w_id;
    char     ol_delivery_d[20];
    int32_t  ol_quantity;
    double   ol_amount;
    char     ol_dist_info[25];
} OrderLine;

// Item: 100,000 rows (fixed)
typedef struct {
    int32_t  i_id;
    int32_t  i_im_id;
    char     i_name[25];
    double   i_price;
    char     i_data[51];
} Item;

// Stock: 100,000 per warehouse
typedef struct {
    int32_t  s_i_id, s_w_id;
    int32_t  s_quantity;
    char     s_dist[10][25];    // s_dist_01 through s_dist_10
    int32_t  s_ytd;
    int32_t  s_order_cnt;
    int32_t  s_remote_cnt;
    char     s_data[51];
} Stock;
```

## B-tree Index Design

Order-16 B+ tree. Internal nodes hold keys + child pointers. Leaf nodes hold key-value pairs (key → row pointer).

### Key Types

Composite keys packed into `uint64_t` where possible:
- Single-column: `(w_id)` → 32-bit key
- Two-column: `(w_id, d_id)` → packed `(w_id << 32 | d_id)`
- Three-column: `(w_id, d_id, c_id)` → packed `((uint64_t)w_id << 32 | (d_id << 16) | c_id)` — preserves lexicographic order since each component fits in its allocated bits (w_id < 2^16, d_id < 16, c_id < 2^16)
- Four-column (OrderLine): `(w_id, d_id, o_id, ol_number)` → packed `((uint64_t)w_id << 48 | (uint64_t)d_id << 40 | (uint64_t)o_id << 8 | ol_number)`

### Indexes

| Table | Primary Key | Secondary Index |
|-------|------------|-----------------|
| Warehouse | `(w_id)` | — |
| District | `(d_w_id, d_id)` | — |
| Customer | `(c_w_id, c_d_id, c_id)` | Separate sorted array per (w_id, d_id) of `{c_last, c_id}` pairs for name lookup (TPC-C spec requires finding the median customer with a given last name) |
| History | none (append-only array) | — |
| Order | `(o_w_id, o_d_id, o_id)` | Per-customer latest order tracked via `c_last_order_id` field added to Customer struct (O(1) lookup, updated on New Order) |
| NewOrder | `(no_w_id, no_d_id, no_o_id)` | — |
| OrderLine | `(ol_w_id, ol_d_id, ol_o_id, ol_number)` | — |
| Item | `(i_id)` | — |
| Stock | `(s_w_id, s_i_id)` | — |

### B-tree API

```c
typedef struct BTreeNode BTreeNode;
typedef struct BTree BTree;

BTree *btree_create(void);
void   btree_destroy(BTree *tree);
void  *btree_lookup(BTree *tree, uint64_t key);
int    btree_insert(BTree *tree, uint64_t key, void *value);
int    btree_delete(BTree *tree, uint64_t key);
void  *btree_min(BTree *tree);  // for NewOrder oldest lookup
// Range scan for order lines, stock level
typedef int (*btree_scan_fn)(uint64_t key, void *value, void *ctx);
int    btree_range_scan(BTree *tree, uint64_t lo, uint64_t hi, btree_scan_fn fn, void *ctx);
```

Node splits and merges use `TRACKED_MALLOC`/`TRACKED_FREE`, which is the primary allocation churn.

## Determinism

Fixed-seed linear congruential generator, identical in C and Java:

```c
// LCG parameters (same as java.util.Random)
#define LCG_A 0x5DEECE66DLL
#define LCG_C 0xBLL
#define LCG_M ((1LL << 48) - 1)

static int64_t rng_state;

static int32_t rng_next(int32_t bits) {
    rng_state = (LCG_A * rng_state + LCG_C) & LCG_M;
    return (int32_t)(rng_state >> (48 - bits));
}

static int32_t rng_next_int(int32_t bound) {
    // Matches java.util.Random.nextInt(bound) exactly:
    // If bound is power of 2: return (bound * (long)next(31)) >> 31
    // Otherwise: rejection sampling to avoid modulo bias
    if ((bound & (bound - 1)) == 0)
        return (int32_t)(((int64_t)bound * (int64_t)rng_next(31)) >> 31);
    int32_t bits, val;
    do {
        bits = rng_next(31);
        val = bits % bound;
    } while (bits - val + (bound - 1) < 0);
    return val;
}
```

Seed: `42` (hardcoded, overridable via `--seed`).

TPC-C last name generation uses the standard syllable table:
```
BAR, OUGHT, ABLE, PRI, PRES, ESE, ANTI, CALLY, ATION, EING
```

## Module Breakdown

### `h2.h` (~300 lines)
- All struct typedefs (schema above)
- B-tree API declarations
- Transaction function prototypes
- Database context struct:
  ```c
  typedef struct {
      BTree *warehouse_pk;
      BTree *district_pk;
      BTree *customer_pk;
      BTree *customer_name_idx;
      BTree *order_pk;
      BTree *order_cust_idx;
      BTree *neworder_pk;
      BTree *orderline_pk;
      BTree *item_pk;
      BTree *stock_pk;
      History *history;          // append-only dynamic array
      int32_t  history_count;
      int32_t  history_capacity;
      int32_t  num_warehouses;
  } Database;
  ```
- Workload stats struct, allocation tracking macros
- CLI size presets

### `btree.c` (~400 lines)
- B+ tree implementation (order 16)
- `btree_create`, `btree_destroy`, `btree_lookup`, `btree_insert`, `btree_delete`
- `btree_min` (find minimum key — used by Delivery to find oldest NewOrder)
- `btree_range_scan` (iterate keys in [lo, hi] — used by Stock Level, Order Status)
- Node split/merge with `TRACKED_MALLOC`/`TRACKED_FREE`
- All allocations tracked for profiling

### `schema.c` (~350 lines)
- `db_create(int num_warehouses)` — Create all indexes, populate initial data
- `db_destroy(Database *db)` — Free everything
- TPC-C data generation:
  - 100,000 items (fixed)
  - Per warehouse: 10 districts, 3000 customers/district, initial orders, stock
- Last name generation from syllable table
- Random string/address generation using LCG

### `transactions.c` (~400 lines)
- `txn_new_order(Database *db, TpccRng *rng)` — Full New Order with 5-15 order lines
- `txn_payment(Database *db, TpccRng *rng)` — Payment by ID (60%) or by name (40%)
- `txn_order_status(Database *db, TpccRng *rng)` — Order Status by ID or name
- `txn_delivery(Database *db, TpccRng *rng)` — Delivery for all 10 districts
- `txn_stock_level(Database *db, TpccRng *rng)` — Stock Level with threshold
- Each function returns a result struct for equivalence checking
- Counters incremented for workload stats

### `h2.c` (~250 lines)
- `main()`: CLI parsing (`-s`, `-t`, `-n`, `--alloc-stats`, `--workload-stats`, `--output`, `--seed`)
- Workload driver: select transaction type by TPC-C ratios using LCG
- Per-transaction output to file (for equivalence testing)
- Workload stats JSON output
- Threading: partition transactions across threads (same as lusearch)

### `alloc_track.c` (~30 lines)
- Standard `TRACKED_MALLOC`/`TRACKED_FREE` macros
- Allocation counter, byte counter, size distribution buckets

## Golden Reference: `JavaH2Tpcc.java` (~300 lines)

Standalone Java program:
1. Creates in-memory H2 database via JDBC (`jdbc:h2:mem:tpcc`)
2. Creates 9 TPC-C tables with same schema
3. Populates with same LCG seed (Java `Random(42)`)
4. Executes 400 transactions (small) with same type selection sequence
5. Outputs:
   - `tpcc_results.tsv`: `txn_id \t txn_type \t key_result` per transaction
   - `workload_stats.json`: counters (txn counts by type, rows inserted/updated/deleted)
   - Prints summary matching DaCapo format for aggregate sanity check

Key results per transaction type:
- New Order: `order_id, ol_count, total_amount`
- Payment: `customer_id, new_balance`
- Order Status: `customer_id, order_id, ol_count`
- Delivery: `delivered_count`
- Stock Level: `low_stock_count`

## Tests

### `test_h2_equivalence.py` (~250 lines)

Follows c-lusearch/c-xalan pattern: Java golden → C output → compare.

```python
# Fixtures
golden_results   # Parse JavaH2Tpcc TSV output
c_results        # Run C h2, parse output
paired_txns      # Match by txn_id

# Tests
test_transaction_counts()        # Same count per type
test_new_order_results()         # Order IDs, line counts match
test_payment_results()           # Balance updates within float tolerance (1e-6)
test_order_status_results()      # Same customer/order retrieved
test_delivery_results()          # Same delivered counts
test_stock_level_results()       # Same low-stock counts (exact)
test_determinism()               # Two C runs produce identical output
```

Thresholds:
- Integer results (order IDs, counts): exact match
- Float results (balances, amounts): relative error ≤ 1e-6
- Transaction type counts: exact match (deterministic LCG)

### `test_h2_workload.py` (~150 lines)

```python
# Tests
test_workload_transactions_executed()    # Total = 400 (small)
test_workload_new_orders()               # Count matches
test_workload_payments()                 # Count matches
test_workload_rows_inserted()            # Within ±5%
test_workload_rows_updated()             # Within ±5%
test_allocation_nontrivial_c()           # >= 1000 allocs, >= 100KB
test_allocation_nontrivial_java()        # >= 1000 allocs, >= 100KB
test_allocation_report_generated()       # Report has content
```

## CLI Interface

```bash
# Run with size presets
./h2 -s small --alloc-stats
./h2 -s default --alloc-stats
./h2 -s small -t 4                    # 4 threads

# Full output for testing
./h2 -s small --output scratch/ --workload-stats scratch/workload_stats.json

# Custom configuration
./h2 --warehouses 4 --transactions 1000 --seed 42

# Head-to-head comparison
./benchmark.sh small 3 1
```

## Makefile

Follows c-lusearch pattern:
- `make` → build `h2` binary
- `make test` → run C unit tests (test_btree_main, test_schema_main, test_transactions_main)
- `make allocator-variants` → build h2_mimalloc, h2_jemalloc, h2_tcmalloc
- `make clean`

No `setup-data` target needed (h2 generates its own data, no external files).

## Expected Allocation Profile (small: 2 warehouses, 400 txns)

| Source | Allocations | Bytes | Notes |
|--------|------------|-------|-------|
| Schema population | ~70K | ~15 MB | 100K items, 60K customers, 60K stock, initial orders |
| B-tree nodes | ~5K | ~1 MB | Node splits during population + transactions |
| New Order txns (~179) | ~3K | ~200 KB | Order + OrderLine structs, ~10 lines/order |
| Payment txns (~171) | ~200 | ~10 KB | History rows |
| Other txns (~50) | ~100 | ~5 KB | Read-heavy, minimal allocation |
| **Total** | **~78K** | **~16 MB** | |

C advantages over Java:
- No 16-byte object header per row
- Fixed-size char arrays vs Java String objects (header + char[] + length)
- Stack-allocated transaction result structs
- B-tree nodes hold inline data vs Java's boxed Integer keys + Object values
- No JDBC layer overhead (PreparedStatement, ResultSet objects)

## File Tree

```
benchmarks/c-h2/
├── h2.h                        # Structs, prototypes, macros
├── h2.c                        # Main, CLI, workload driver
├── btree.c                     # B+ tree implementation
├── schema.c                    # Table creation, TPC-C data generation
├── transactions.c              # 5 TPC-C transaction types
├── alloc_track.c               # Allocation tracking
├── Makefile                    # Build system
├── benchmark.sh                # C vs Java comparison
├── JavaH2Tpcc.java             # Java golden reference
├── test_btree_main.c           # B-tree unit tests
├── test_schema_main.c          # Schema/population unit tests
├── test_transactions_main.c    # Transaction unit tests
├── test_h2_equivalence.py      # C vs Java equivalence tests
├── test_h2_workload.py         # Workload stats comparison tests
├── golden/                     # Java golden output (generated)
│   ├── tpcc_results.tsv
│   ├── workload_stats.json
│   └── metadata.json
└── test_outputs/               # Test artifacts (generated)
```
