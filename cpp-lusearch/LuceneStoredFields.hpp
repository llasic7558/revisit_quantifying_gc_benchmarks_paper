#ifndef CPP_LUSEARCH_LUCENE_STORED_FIELDS_HPP
#define CPP_LUSEARCH_LUCENE_STORED_FIELDS_HPP

#include "index/StoredFieldVisitor.hpp"
#include <cstdint>
#include <string>
#include <vector>
#include <utility>

namespace lucene::index { class FieldInfo; }

namespace cpplusearch {

// StoredFieldVisitor that captures the value of a single named field. Other
// fields are skipped (Status::NO). Numeric and binary fields are converted
// to string representations to fit cpp-lusearch's std::string-typed
// stored-field API.
class CaptureFieldVisitor : public lucene::index::StoredFieldVisitor {
 public:
  explicit CaptureFieldVisitor(std::string field);

  Status needsField(const lucene::index::FieldInfo& fi) override;
  void stringField(const lucene::index::FieldInfo& fi, const std::string& value) override;
  void binaryField(const lucene::index::FieldInfo& fi, const std::vector<uint8_t>& bytes) override;
  void intField   (const lucene::index::FieldInfo& fi, int value) override;
  void longField  (const lucene::index::FieldInfo& fi, int64_t value) override;
  void floatField (const lucene::index::FieldInfo& fi, float value) override;
  void doubleField(const lucene::index::FieldInfo& fi, double value) override;

  bool        found() const { return found_; }
  std::string take() { return std::move(captured_); }

 private:
  std::string field_;
  bool        found_ = false;
  std::string captured_;
};

}  // namespace cpplusearch

#endif
