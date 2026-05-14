#pragma once

#include "IndexInput.hpp"

namespace lucene::store {

class ChecksumIndexInput : public IndexInput {
 public:
  using IndexInput::IndexInput;

  virtual int64_t getChecksum() const = 0;

  void seek(int64_t pos) override;
};

}  // namespace lucene::store
