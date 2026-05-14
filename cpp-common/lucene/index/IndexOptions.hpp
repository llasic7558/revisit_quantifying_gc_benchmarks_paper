#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.IndexOptions.
// Order is significant: ordinal is persisted in .fnm files and used
// for comparisons (lower ordinal = fewer posting data).

namespace lucene::index {

enum class IndexOptions {
  /** Not indexed */
  NONE,
  /**
   * Only documents are indexed: term frequencies and positions are omitted.
   */
  DOCS,
  /**
   * Only documents and term frequencies are indexed: positions are omitted.
   */
  DOCS_AND_FREQS,
  /**
   * Indexes documents, frequencies and positions.
   */
  DOCS_AND_FREQS_AND_POSITIONS,
  /**
   * Indexes documents, frequencies, positions and offsets.
   */
  DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS,
};

}  // namespace lucene::index
