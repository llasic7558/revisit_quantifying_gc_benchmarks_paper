# Phase 9 Exit Summary

**Status:** GREEN. Four-way round-trip equivalence holds over the canonical
DaCapo lusearch corpus. Total ctest: 91/91 (90 phase 1–8 unit tests + 1
Phase 9 equivalence gate).

Implementation plan: `docs/superpowers/plans/2026-04-27-cpp-luindex-phase-9-equivalence-gate.md`
Design spec: `docs/superpowers/specs/2026-04-24-cpp-luindex-cpp-lusearch-lucene-codec-design.md` §6.9 + §7.3

## Goal

Final phase. Execute the four-way (Java/cpp × write/read) round-trip
equivalence gate per design spec §6.9:

| Writer | Reader | Cell label |
|---|---|---|
| Java luindex | Java lusearch | J/J |
| Java luindex | cpp-lusearch  | J/cpp |
| cpp-luindex  | Java lusearch | cpp/J |
| cpp-luindex  | cpp-lusearch  | cpp/cpp |

Plus fix the two latent bugs Phase 8 worked around:
1. TextField stored=false field lookup (Phase 9 Task 3).
2. StandardAnalyzer end-to-end correctness (Phase 9 Task 4).

## Scope delivered (Tasks 1–12)

| Task | Artifact | Commit |
|------|---------|--------|
| 1 | Phase 9 scaffold + queries fixture | cbffe45 |
| 2 | DaCapoIndexBuilder.java + build.sh + DumpTopDocs stub | fa20afc (+ 94d3da4 UTF-8 fix) |
| 3 | TextField stored=false field lookup regression probe | c4a3e6c |
| 4 | StandardAnalyzer integration fix + regression probe + dump tool | fb6240b (+ 95ed5c5 polish) |
| 5 | Luindex.cpp workarounds reverted (StandardAnalyzer + stored=false) | 20d81a1 |
| 6 | DumpTopDocs.java reference searcher | f97438f |
| 7 | cpp-lusearch --key-by-path output flag | f24aaa9 (+ 5cc6aa4 -t 1 guard) |
| 8 | Four-way harness skeleton + smoke | f51fe50 |
| 8.5 | cpp-luindex SIGSEGV at 26+ docs (FST/BlockTree UAFs, Java interop, DirectWriter LSB, StringField string-vs-bytes) | 28dad3a, 58ebb55, cd87a92, a0ea82c |
| 9 | BM25 tolerance calibration vs measured data | 61aed9d |
| 10 | Six pair-equivalence assertions — EXIT GATE | be52e49 |
| 11 | CTest + Makefile umbrella | d48a290 |
| 12 | This PHASE9_EXIT.md | (this commit) |

## Phase 9 exit criterion (per design spec §6.9)

1. Phase 1–8 unit tests still pass — yes (90/90 green).
2. Luindex.cpp uses StandardAnalyzer + stored=false on contents — yes.
3. Phase 8 smoke (`cpp_luindex_smoke`) still green — yes.
4. dacapo-luindex.jar produces java_index/ — yes (DaCapoIndexBuilder.java).
5. cpp-luindex produces cpp_index/ readable by both readers — yes.
6. All six pairwise diffs pass at calibrated tolerances — yes.

## BM25 tolerance calibration

See `cpp-luindex/PHASE9_CALIBRATION.md` for the measured per-pair deltas
and the rationale behind each chosen tolerance.

## Bugs fixed in Phase 9

1. **TextField stored=false field lookup** (Task 3, commit `c4a3e6c`):
   Phase 8 documented a latent failure where Luindex.cpp with
   `TextField stored=false` produced indexes whose `seg->terms("contents")`
   came back null. Task 3 built a self-contained probe that drives the
   exact 8-doc Luindex.cpp field schema (StringField stored "path" +
   TextField stored=false "contents" + StoredField "modified") through
   `runLuindex()` plus a 3-doc direct-IndexWriter probe. Neither
   reproduced the failure on the current codebase — the read-side audit
   confirmed no place in cpp-common/lucene or cpp-lusearch gates field
   lookup on `stored()`. The probe was kept as defense-in-depth: any
   future change that re-introduces stored/indexed conflation will fail
   `cpp_luindex_test_phase9_stored_false_probe`.

2. **StandardAnalyzer end-to-end** (Task 4, commit `fb6240b`):
   Indexing under StandardAnalyzer produced an unreadable terms dict
   (cpp-lusearch returned nullptr on `terms(field)`). Root cause was in
   `cpp-common/lucene/analysis/Tokenizer.cpp::reset()`: the "subsequent
   reset" branch called `seekg()` before `clear()` on the underlying
   istringstream. After the first reset reads input to EOF, eofbit and
   failbit are set, and both libc++ and libstdc++ silently no-op the
   seek while those bits are live — leaving tellg() at EOF.
   `CharacterUtils::fill()` then read zero bytes, StandardTokenizer
   produced no tokens, and DefaultIndexingChain wrote an empty terms
   dict. StandardAnalyzer hit this because it calls `reset()` inside
   `tokenStream()` to size the scanner buffer; WhitespaceAnalyzer
   doesn't, which is why every Phase 6/7 round-trip test missed it.
   Fix: swap the two calls — `clear()` BEFORE `seekg()`. Two regression
   binaries (`phase9_standard_analyzer_probe` and
   `phase9_standard_analyzer_dump`) lock in the new behaviour.

## Known follow-ups / deferred

- **cpp StoredFieldsReader is not thread-safe in `visitDocument`.**
  `Lucene90CompressingStoredFieldsReader` mutates internal decompression
  buffers per call; concurrent callers race. Guarded operationally by
  `cpp-lusearch --key-by-path` requiring `-t 1` (commit `5cc6aa4`).
  Long-term fix: clone reader state per worker, matching Java Lucene.
- **Pre-existing "Next segment name counter 0" in segments file.**
  cpp `IndexWriter` does not write the next-generation segment-name
  counter into the segments_N file. Doesn't break Phase 9 because the
  harness only writes one commit per index, and downstream readers don't
  rely on the counter for read-only access. Worth fixing before any work
  that opens a cpp-built index, adds documents, and commits again.

## Project completion

Phase 9 was the final phase per design spec §6.9. The cpp-luindex/cpp-lusearch
port is complete. The two-binary pair, sitting on the shared `cpp-common/lucene/`
codec, produces and consumes Lucene 9.7.0 indexes that are round-trip-equivalent
to stock Java Lucene over the canonical DaCapo lusearch corpus.

## Files added (Phase 9)

```
cpp-luindex/java_reference/DaCapoIndexBuilder.java          (T2)
cpp-luindex/java_reference/DumpTopDocs.java                 (T2/T6)
cpp-luindex/java_reference/build.sh                         (T2)
cpp-luindex/java_reference/.gitignore                       (T1)
cpp-luindex/test_fixtures/queries_phase9.txt                (T1)
cpp-luindex/test_phase9_stored_false_probe_main.cpp         (T3)
cpp-luindex/test_phase9_standard_analyzer_probe_main.cpp    (T4)
cpp-luindex/test_phase9_standard_analyzer_dump_main.cpp     (T4)
cpp-luindex/test_cpp_luindex_equivalence.py                 (T8/T9/T10)
cpp-luindex/PHASE9_CALIBRATION.md                           (T9)
cpp-luindex/PHASE9_EXIT.md                                  (T12)
```

Modified:
- `cpp-luindex/Luindex.cpp` (T5 — workarounds reverted)
- `cpp-luindex/CMakeLists.txt` (T3, T4, T11)
- `cpp-lusearch/main.cpp` (T7 — `--key-by-path` flag)
- top-level `Makefile` (T11 — umbrella target)
- `cpp-common/lucene/analysis/Tokenizer.cpp` (T4 — reset() clear/seek order)
- `cpp-common/lucene/codecs/lucene90/Lucene90CompressingStoredFieldsWriter.cpp` (T8.5 — Java interop)
- `cpp-common/lucene/index/StringField.cpp` (T8.5 — string-vs-bytes value)
- `cpp-common/lucene/util/packed/DirectWriter.cpp` (T8.5 — multi-chunk LSB-first .fdx bit packing)
- `cpp-common/lucene/util/fst/*.cpp`, `cpp-common/lucene/codecs/blocktree/*.cpp` (T8.5 — three FST/BlockTree UAFs)
