#pragma once

#include <memory>
#include <string>
#include <utility>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.PostingsFormat.
// Encodes/decodes terms, postings, and proximity data.
// Read-side only: fieldsConsumer (write) is deferred to Phase 4.

namespace lucene::codecs {

class FieldsProducer;
struct SegmentReadState;

class PostingsFormat {
 public:
  explicit PostingsFormat(std::string name) : name_(std::move(name)) {}
  virtual ~PostingsFormat() = default;

  /** Returns this postings format's name. */
  const std::string& getName() const { return name_; }

  /**
   * Reads a segment.
   * By the time this call returns, it must hold open any files it will need.
   */
  virtual std::shared_ptr<FieldsProducer> fieldsProducer(
      const SegmentReadState& state) = 0;

 private:
  std::string name_;
};

}  // namespace lucene::codecs
