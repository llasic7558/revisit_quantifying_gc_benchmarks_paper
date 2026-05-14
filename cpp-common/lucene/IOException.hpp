#pragma once

#include <stdexcept>
#include <string>

namespace lucene {

class LuceneException : public std::runtime_error {
 public:
  explicit LuceneException(const std::string& msg) : std::runtime_error(msg) {}
};

class IOException : public LuceneException {
 public:
  explicit IOException(const std::string& msg) : LuceneException(msg) {}
};

class EOFException : public IOException {
 public:
  explicit EOFException(const std::string& msg) : IOException(msg) {}
};

class IllegalStateException : public LuceneException {
 public:
  explicit IllegalStateException(const std::string& msg) : LuceneException(msg) {}
};

class IllegalArgumentException : public LuceneException {
 public:
  explicit IllegalArgumentException(const std::string& msg) : LuceneException(msg) {}
};

class UnsupportedOperationException : public LuceneException {
 public:
  explicit UnsupportedOperationException(const std::string& msg) : LuceneException(msg) {}
};

}  // namespace lucene
