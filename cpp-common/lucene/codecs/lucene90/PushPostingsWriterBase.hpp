#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.PushPostingsWriterBase.
// Declaration only — write side deferred to Phase 4.
//
// PushPostingsWriterBase extends PostingsWriterBase and provides a push-style
// (SAX-like) API for writing each element of the postings list.
// The concrete Lucene90PostingsWriter (Phase 4) inherits from this class.
//
// TODO(Phase 4): implement PushPostingsWriterBase and Lucene90PostingsWriter.

namespace lucene::codecs::lucene90 {

/**
 * Stub declaration for the write-side postings base class.
 * Full implementation deferred to Phase 4.
 */
class PushPostingsWriterBase {
 public:
  PushPostingsWriterBase() = default;
  virtual ~PushPostingsWriterBase() = default;

  // TODO(Phase 4): port full API from PushPostingsWriterBase.java
};

}  // namespace lucene::codecs::lucene90
