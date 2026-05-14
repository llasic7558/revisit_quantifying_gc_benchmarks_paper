# Vendored Apache Lucene 9.7.0 Source (Reference Only)

This directory holds Apache Lucene 9.7.0 source as a **read-only reference** for transliterating hot Java methods into C++ (`cpp-lusearch/`). The Lucene source is NOT compiled or linked — it's used the way a developer uses documentation.

## Version + provenance

- Version: **9.7.0** (DaCapo 23.11 ships `lucene-core-9.7.0-SNAPSHOT.jar`; 9.7.0 release is the closest stable source match)
- Source: `https://archive.apache.org/dist/lucene/java/9.7.0/lucene-9.7.0-src.tgz`
- Tarball SHA-256: see `lucene-9.7.0-src.tgz.sha256` after download
- License: Apache License 2.0 (see `LICENSE`)
- Attribution notices: `NOTICE` (third-party dependencies; required by Apache 2.0 §4(d))

## Regenerating the source tree

```bash
cd cpp-lusearch/upstream
curl -L -o lucene-9.7.0-src.tgz https://archive.apache.org/dist/lucene/java/9.7.0/lucene-9.7.0-src.tgz
shasum -a 256 lucene-9.7.0-src.tgz  # verify against lucene-9.7.0-src.tgz.sha256 or Apache's published hash
tar xzf lucene-9.7.0-src.tgz
```

## Where the classes we port live

Most of Phase α's classes come from `lucene-9.7.0/lucene/core/src/java/`:

| Class | Source file |
|---|---|
| `BytesRef` | `org/apache/lucene/util/BytesRef.java` |
| `IntsRef` | `org/apache/lucene/util/IntsRef.java` |
| `Term` | `org/apache/lucene/index/Term.java` |
| `PriorityQueue` | `org/apache/lucene/util/PriorityQueue.java` |
| `Terms` | `org/apache/lucene/index/Terms.java` |
| `PostingsEnum` | `org/apache/lucene/index/PostingsEnum.java` |

Phase β and γ add IndexReader, Similarity, Query, QueryParser, Scorer — paths documented when those phases start.

## Port policy

Per `../PORT_POLICY.md`: hot methods (≥10 JFR execution samples from DaCapo lusearch default) get full ports; cold methods on hot classes get minimal stubs; classes not in `../REACHABLE_SET.md` are skipped.

## Attribution

Each C++ file that transliterates a Lucene Java method includes a header comment:

```cpp
// Algorithm transliterated from Apache Lucene 9.7.0,
//   <relative/path/to/File.java>
// Original: (c) The Apache Software Foundation. Apache License 2.0.
```
