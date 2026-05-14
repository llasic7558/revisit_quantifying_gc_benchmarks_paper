#pragma once

namespace lucene::store {

class Lock {
 public:
  virtual ~Lock() = default;
  virtual void ensureValid() = 0;
  virtual void close() = 0;
};

}  // namespace lucene::store
