#include "BaseDirectory.hpp"

#include "../AlreadyClosedException.hpp"
#include "Lock.hpp"
#include <memory>
#include <utility>

namespace lucene::store {

BaseDirectory::BaseDirectory(std::shared_ptr<LockFactory> lockFactory)
    : lockFactory_(std::move(lockFactory)) {}

std::shared_ptr<Lock> BaseDirectory::obtainLock(const std::string& name) {
  ensureOpen();
  return lockFactory_->obtainLock(*this, name);
}

void BaseDirectory::ensureOpen() const {
  if (!isOpen_) throw lucene::AlreadyClosedException("this Directory is closed");
}

}  // namespace lucene::store
