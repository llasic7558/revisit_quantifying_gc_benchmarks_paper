# c-luindex Binary Index Format

This is the on-disk format that `c-luindex` writes and `c-lusearch` reads. `cpp-lusearch/SimplifiedInvIndex` (Phase 2) implements the reader side in C++.

**Source of truth:** `benchmarks/c-lusearch/index_reader.c` (reader) and `benchmarks/c-luindex/index.c` (writer). If this document disagrees, the C source wins and this document is the bug.

**Byte order:** little-endian (host order on x86_64 / ARM64 Linux and macOS — no explicit byteswap in the C code). The port assumes the same host architecture on reader and writer.

## Files

| File | Contents | Required? |
|---|---|---|
| `index.bin` | Terms + postings | Yes |
| `norms.bin` | Per-document SmallFloat norm | Optional, but needed for BM25 scoring |

## `index.bin` layout

```
+---------------------+
| u32 num_terms       |
+---------------------+
| u32 num_docs        |
+---------------------+
| term[0]             |
+---------------------+
| ...                 |
+---------------------+
| term[num_terms-1]   |
+---------------------+
```

Each `term` record:

```
+-------------------------+
| u16 term_length         |    bytes of the UTF-8 term string
+-------------------------+
| byte[term_length] term  |    NOT null-terminated on disk; reader appends '\0'
+-------------------------+
| u32 doc_count           |    number of postings that follow
+-------------------------+
| posting[0]              |
+-------------------------+
| ...                     |
+-------------------------+
| posting[doc_count-1]    |
+-------------------------+
```

Each `posting` record:

```
+---------------------+
| u32 doc_id          |
+---------------------+
| u32 term_freq       |
+---------------------+
```

### Sort order

Terms are written in **lexicographic byte order** (`memcmp` on the raw UTF-8 bytes). The reader relies on this for O(log n) binary-search lookups. Phase 2's reader must preserve this invariant.

### Derived fields (computed at load time, not stored)

- `sum_total_term_freq` = sum of all `posting.term_freq` across all terms.
- `avg_doc_length` = `(float)((double)sum_total_term_freq / num_docs)`.

## `norms.bin` layout

```
+---------------------+
| u32 num_docs        |    must equal index.bin's num_docs
+---------------------+
| byte[num_docs] norms |
+---------------------+
```

Each byte is a **SmallFloat** encoding of that document's length, matching Lucene's `SmallFloat.intToByte4` quantization. See `c-lusearch/norms.c` for the encoding/decoding functions; Phase 4 transliterates them.

`norms.bin` is optional — if absent, BM25 scoring cannot proceed and the reader must error cleanly. A missing file is not silently zero-filled.

## Reading sequence

1. Open `<dir>/index.bin`.
2. Read `num_terms` (u32), then `num_docs` (u32).
3. For each of `num_terms` iterations:
   a. Read `term_length` (u16).
   b. Read `term_length` bytes of UTF-8.
   c. Read `doc_count` (u32).
   d. Read `doc_count` postings, each `(doc_id u32, term_freq u32)`.
4. Close `index.bin`.
5. Compute `sum_total_term_freq` and `avg_doc_length`.
6. Open `<dir>/norms.bin`. If missing, record `norms=nullptr` and continue — the caller decides whether that's fatal.
7. Read `norms_num_docs` (u32). Must equal `num_docs`; mismatch is a fatal error.
8. Read `num_docs` bytes of norms.
9. Close `norms.bin`.

## Cross-platform concerns

- Writer and reader are the same host architecture in this study (x86_64 Linux measurement host, ARM64 macOS dev host). No byte-swapping path needed.
- All counts are `u32` — indexes larger than `2^32 - 1` terms aren't representable; c-luindex's default input stays well below that limit.
- `fread` error handling: the C reader prints `"ERROR: unexpected end of index file"` on short reads and returns 0. The C++ port should raise / return an error status instead of continuing silently.

## Example: default-size index shape

From `c-luindex -s default` on the DaCapo Wikipedia sample, based on c-luindex's own profiling:
- `num_terms` ≈ 500K–1M
- `num_docs` ≈ 35K (DaCapo luindex default article count)
- `sum_total_term_freq` ≈ 20M–40M

Phase 2 should not hardcode these numbers; they appear here for sanity-checking.
