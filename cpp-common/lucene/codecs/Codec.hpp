#pragma once

#include <memory>
#include <string>
#include <utility>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.Codec.
// Encodes/decodes an inverted index segment.
// SPI resolution (forName / setDefault) is omitted — not needed for read-only port.
// DocValuesFormat omitted in Phase 2 (norms covers what we need).
// KnnVectorsFormat omitted in Phase 2.

namespace lucene::codecs {

class PostingsFormat;
class StoredFieldsFormat;
class NormsFormat;
class FieldInfosFormat;
class SegmentInfoFormat;
class CompoundFormat;
class TermVectorsFormat;
class LiveDocsFormat;
class PointsFormat;

class Codec {
 public:
  explicit Codec(std::string name) : name_(std::move(name)) {}
  virtual ~Codec() = default;

  /** Returns this codec's name. */
  const std::string& getName() const { return name_; }

  /** Encodes/decodes postings. */
  virtual std::shared_ptr<PostingsFormat> postingsFormat() const = 0;

  /** Encodes/decodes stored fields. */
  virtual std::shared_ptr<StoredFieldsFormat> storedFieldsFormat() const = 0;

  /** Encodes/decodes term vectors. */
  virtual std::shared_ptr<TermVectorsFormat> termVectorsFormat() const = 0;

  /** Encodes/decodes field infos file. */
  virtual std::shared_ptr<FieldInfosFormat> fieldInfosFormat() const = 0;

  /** Encodes/decodes segment info file. */
  virtual std::shared_ptr<SegmentInfoFormat> segmentInfoFormat() const = 0;

  /** Encodes/decodes document normalization values. */
  virtual std::shared_ptr<NormsFormat> normsFormat() const = 0;

  /** Encodes/decodes live docs. */
  virtual std::shared_ptr<LiveDocsFormat> liveDocsFormat() const = 0;

  /** Encodes/decodes compound files. */
  virtual std::shared_ptr<CompoundFormat> compoundFormat() const = 0;

  /** Encodes/decodes points index. */
  virtual std::shared_ptr<PointsFormat> pointsFormat() const = 0;

 private:
  std::string name_;
};

}  // namespace lucene::codecs
