#pragma once

#include "IOException.hpp"

namespace lucene {

class AlreadyClosedException : public LuceneException {
 public:
  explicit AlreadyClosedException(const std::string& msg) : LuceneException(msg) {}
};

}  // namespace lucene
