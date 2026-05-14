#pragma once

#include <memory>
#include <string>

namespace lucene::store {

class Directory;
class Lock;

class LockFactory {
 public:
  virtual ~LockFactory() = default;
  virtual std::shared_ptr<Lock> obtainLock(Directory& dir, const std::string& lockName) = 0;
};

}  // namespace lucene::store
