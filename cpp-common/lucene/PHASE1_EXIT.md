# Phase 1 Exit Summary

**Status:** green. All 12 Phase 1 unit test binaries pass. Exit gate reached.

Implementation plan: `docs/superpowers/plans/2026-04-24-cpp-luindex-phase-1-primitives.md`
Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.1

## Scope delivered

**store/** — Directory/IO chain
- `DataInput` / `DataOutput` (abstract) with Lucene wire format (big-endian int/long, 7-bit-group VInt/VLong, zigzag ZInt/ZLong, length-prefixed string).
- `IndexInput` / `IndexOutput` (abstract), `IOContext`, `FlushInfo`, `MergeInfo`.
- `BufferedIndexInput` / `BufferedIndexOutput` with `readInternal`/`writeInternal` hooks.
- `BufferedChecksum` (zlib `crc32_z`), `ChecksumIndexInput`, `BufferedChecksumIndexInput`. Checksum wired into `BufferedIndexOutput::getChecksum`.
- `Lock`, `LockFactory`, `NoLockFactory` (Meyers-singleton, no-op for DaCapo single-threaded).
- `Directory` + `BaseDirectory` (abstract).
- `FSDirectory` (filesystem-backed, `pwrite` sink, `fsync`, rename, delete) + `NIOFSDirectory` (`pread`-backed `openInput` with `SharedFD` RAII, slice, clone).

**util/**
- `ArrayUtil` (`oversize` + `grow` helpers).
- `UnicodeUtil` (`UTF8toUTF16`, `UTF16toUTF8` with surrogate-pair handling).
- `ByteBlockPool` (32 KiB slabs, `DirectAllocator`).
- `IntBlockPool` (8192-int slabs).
- `BytesRefHash` (open-addressed term→id dictionary backed by `ByteBlockPool`; tested with 10k unique terms + rehash + duplicate-add).
- Extended `BytesRef` with `deepCopyOf` (`bytesEquals`, `compareTo`, `utf8ToString` were already present).

**util/packed/**
- `PackedInts` facade + `Packed64` concrete — all widths 1..64 round-trip in `test_packed_ints_main`.
- `DirectReader` / `DirectWriter` — byte-stream packed reader/writer. Supported widths 1, 2, 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64.
- `MonotonicBlockPackedReader` / `MonotonicBlockPackedWriter` — affine-residual encoded monotonic sequences; per-block (min, avg, bpv) header, residual-offset-encoded payload via `DirectWriter`.

## Tests (12 green)

```
cpp_common_lucene_data_io               passed
cpp_common_lucene_buffered_io           passed
cpp_common_lucene_checksum_io           passed
cpp_common_lucene_fs_directory          passed
cpp_common_lucene_array_util            passed
cpp_common_lucene_unicode_util          passed
cpp_common_lucene_byte_block_pool       passed
cpp_common_lucene_int_block_pool        passed
cpp_common_lucene_bytes_ref_hash        passed
cpp_common_lucene_packed_ints           passed
cpp_common_lucene_direct_packed         passed
cpp_common_lucene_monotonic_packed      passed
```

Run with: `make test-cpp-lucene` (from repo root, not `benchmarks/`).

## Exit criteria (spec §6.1) met

1. ✅ `test_packed_ints_main` round-trips all widths 1..64 for `Packed64`, `DirectReader/Writer`, and `MonotonicBlockPacked`.
2. ✅ `test_fs_directory_main` round-trips a file via `NIOFSDirectory` (create, write, close, open, read, delete, rename, listAll, fileLength).
3. ✅ `test_bytes_ref_hash_main` passes with 10k unique random terms, 10k re-finds, and 10k duplicate-add negative-encoding checks.

## Known Phase 2 follow-ups (TODO markers in source)

1. **`BytesRefHash::murmur_hash`** — Phase 1 uses a simple stable non-crypto hash. Phase 2 must replace with exact upstream `StringHelper.murmurhash3_x86_32` for byte-parity when the FST traversal order depends on insertion sequence.
2. **`BytesRefHash` length prefix** — Phase 1 stores a 2-byte little-endian length. Upstream Lucene uses VInt. Swap if byte-level parity against Java-produced pool files becomes necessary.
3. **`MonotonicBlockPacked` residual encoding** — Phase 1 uses a simple offset (`res + maxRes`). Upstream Lucene uses a more compact zigzag form. Swap for `.fdx` byte-parity in Phase 2.
4. **`DirectReader`** — reads the stream lazily via `IndexInput::clone` + `skipBytes`; Phase 2 should expose a `RandomAccessInput`-backed variant for codec use.

## CMake targets added (per-class STATIC convention)

`cpp_common_lucene_data_io`, `_index_io`, `_buffered_io`, `_checksum_io`, `_lock`, `_directory`, `_fs_directory`, `_array_util`, `_unicode_util`, `_byte_block_pool`, `_int_block_pool`, `_bytes_ref_hash`, `_packed_ints`, `_direct_packed`, `_monotonic_packed` — plus matching `_test_*` executables.

Spec §5.3 envisions a single consolidated `libcpp_lucene.a` that both cpp-luindex and cpp-lusearch link against. That consolidation is deferred until Phase 2 stabilizes — per-class libs keep dependency boundaries explicit during rapid-growth phases.

## Next: Phase 2 (read-side codec)

See design spec §6.2. Write the Phase 2 plan with `/superpowers:writing-plans` once this branch is reviewed.
