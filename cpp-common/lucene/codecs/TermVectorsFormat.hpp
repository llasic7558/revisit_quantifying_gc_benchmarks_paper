#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.TermVectorsFormat.
// Controls the format of term vectors.
// Header-only stub — no use in Phase 2 read pipeline.
// TODO(Phase 4): add vectorsReader() / vectorsWriter() when term vectors are needed.

namespace lucene::codecs {

class TermVectorsFormat {
 public:
  virtual ~TermVectorsFormat() = default;
};

}  // namespace lucene::codecs
