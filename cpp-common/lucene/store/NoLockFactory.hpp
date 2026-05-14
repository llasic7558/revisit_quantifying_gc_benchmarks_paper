#pragma once

#include "LockFactory.hpp"
#include <memory>

namespace lucene::store {

class NoLockFactory : public LockFactory {
 public:
  std::shared_ptr<Lock> obtainLock(Directory& dir, const std::string& lockName) override;
  static NoLockFactory& INSTANCE();
};

}  // namespace lucene::store
