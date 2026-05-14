#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.LiveDocsFormat.
// Format for live/deleted documents.
// Header-only stub — no use in Phase 2 read pipeline.
// TODO(Phase 4): add readLiveDocs() / writeLiveDocs() when live docs are needed.

namespace lucene::codecs {

class LiveDocsFormat {
 public:
  virtual ~LiveDocsFormat() = default;
};

}  // namespace lucene::codecs
