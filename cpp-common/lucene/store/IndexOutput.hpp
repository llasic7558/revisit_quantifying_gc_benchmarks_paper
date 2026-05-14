#pragma once

#include <cstdint>
#include <string>
#include <utility>

#include "DataOutput.hpp"

namespace lucene::store {

class IndexOutput : public DataOutput {
 public:
  const std::string resourceDescription;
  const std::string name;

  IndexOutput(std::string resourceDesc, std::string n)
      : resourceDescription(std::move(resourceDesc)), name(std::move(n)) {}

  virtual int64_t getFilePointer() const = 0;
  virtual int64_t getChecksum() const = 0;
  virtual void close() = 0;

  const std::string& getName() const { return name; }
};

}  // namespace lucene::store
