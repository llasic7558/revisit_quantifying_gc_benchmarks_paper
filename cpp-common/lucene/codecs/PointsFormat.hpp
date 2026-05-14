#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.PointsFormat.
// Encodes/decodes indexed points.
// Header-only stub — no use in Phase 2 read pipeline.
// TODO(Phase 4): add fieldsReader() / fieldsWriter() when points are needed.

namespace lucene::codecs {

class PointsFormat {
 public:
  virtual ~PointsFormat() = default;
};

}  // namespace lucene::codecs
