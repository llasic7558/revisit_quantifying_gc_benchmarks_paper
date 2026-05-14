#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.DocValuesType.
// DocValues is strongly typed; a field cannot have different types
// across different documents.

namespace lucene::index {

enum class DocValuesType {
  /** No doc values for this field. */
  NONE,
  /** A per-document Number */
  NUMERIC,
  /** A per-document byte[]. */
  BINARY,
  /** A pre-sorted byte[]. Values must be <= 32766 bytes. */
  SORTED,
  /** A pre-sorted Number[]. */
  SORTED_NUMERIC,
  /** A pre-sorted Set<byte[]>. Values must be <= 32766 bytes. */
  SORTED_SET,
};

}  // namespace lucene::index
