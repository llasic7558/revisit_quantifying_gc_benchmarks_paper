#pragma once

#include "IOException.hpp"

namespace lucene {

class CorruptIndexException : public IOException {
 public:
  explicit CorruptIndexException(const std::string& msg) : IOException(msg) {}
};

class IndexFormatTooOldException : public IOException {
 public:
  explicit IndexFormatTooOldException(const std::string& msg) : IOException(msg) {}
};

class IndexFormatTooNewException : public IOException {
 public:
  explicit IndexFormatTooNewException(const std::string& msg) : IOException(msg) {}
};

}  // namespace lucene
