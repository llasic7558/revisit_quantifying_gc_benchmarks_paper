#include "NoLockFactory.hpp"

#include "Lock.hpp"
#include <memory>

namespace lucene::store {

namespace {
class NoLock : public Lock {
 public:
  void ensureValid() override {}
  void close() override {}
};
}  // namespace

std::shared_ptr<Lock> NoLockFactory::obtainLock(Directory&, const std::string&) {
  return std::make_shared<NoLock>();
}

NoLockFactory& NoLockFactory::INSTANCE() {
  static NoLockFactory inst;
  return inst;
}

}  // namespace lucene::store
