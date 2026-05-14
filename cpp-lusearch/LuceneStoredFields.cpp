#include "LuceneStoredFields.hpp"
#include "index/FieldInfo.hpp"
#include <cstdio>
#include <utility>

namespace cpplusearch {

CaptureFieldVisitor::CaptureFieldVisitor(std::string field) : field_(std::move(field)) {}

CaptureFieldVisitor::Status CaptureFieldVisitor::needsField(
    const lucene::index::FieldInfo& fi) {
  return fi.getName() == field_ ? Status::YES : Status::NO;
}

void CaptureFieldVisitor::stringField(const lucene::index::FieldInfo&,
                                      const std::string& v) {
  captured_ = v;
  found_ = true;
}

void CaptureFieldVisitor::binaryField(const lucene::index::FieldInfo&,
                                      const std::vector<uint8_t>& b) {
  captured_.assign(reinterpret_cast<const char*>(b.data()), b.size());
  found_ = true;
}

void CaptureFieldVisitor::intField(const lucene::index::FieldInfo&, int v) {
  captured_ = std::to_string(v);
  found_ = true;
}

void CaptureFieldVisitor::longField(const lucene::index::FieldInfo&, int64_t v) {
  captured_ = std::to_string(v);
  found_ = true;
}

void CaptureFieldVisitor::floatField(const lucene::index::FieldInfo&, float v) {
  char buf[32]; std::snprintf(buf, sizeof(buf), "%g", v);
  captured_ = buf;
  found_ = true;
}

void CaptureFieldVisitor::doubleField(const lucene::index::FieldInfo&, double v) {
  char buf[32]; std::snprintf(buf, sizeof(buf), "%g", v);
  captured_ = buf;
  found_ = true;
}

}  // namespace cpplusearch
