#pragma once

#include <memory>
#include <string>
#include <utility>

#include "DataInput.hpp"
#include "RandomAccessInput.hpp"

namespace lucene::store {

class IndexInput : public DataInput {
 public:
  const std::string resourceDescription;

  explicit IndexInput(std::string resourceDesc)
      : resourceDescription(std::move(resourceDesc)) {}

  virtual int64_t getFilePointer() const = 0;
  virtual void seek(int64_t pos) = 0;
  virtual int64_t length() const = 0;

  virtual std::shared_ptr<IndexInput> slice(const std::string& sliceDesc,
                                            int64_t offset, int64_t len) = 0;

  std::shared_ptr<DataInput> clone() const override = 0;

  const std::string& getName() const { return resourceDescription; }

  virtual void close() = 0;

  /**
   * Creates a RandomAccessInput over a byte range of this input.
   * Default implementation uses slice() + seek-based reads.
   * Subclasses may override for performance (e.g. mmap).
   *
   * Mirrors Apache Lucene 9.7.0 IndexInput.randomAccessSlice().
   */
  virtual std::shared_ptr<RandomAccessInput> randomAccessSlice(
      int64_t offset, int64_t length);
};

}  // namespace lucene::store
