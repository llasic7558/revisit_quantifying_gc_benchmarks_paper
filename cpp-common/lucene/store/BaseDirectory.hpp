#pragma once

#include <memory>
#include <string>

#include "Directory.hpp"
#include "LockFactory.hpp"

namespace lucene::store {

class BaseDirectory : public Directory {
 public:
  explicit BaseDirectory(std::shared_ptr<LockFactory> lockFactory);
  std::shared_ptr<Lock> obtainLock(const std::string& name) override;

 protected:
  const std::shared_ptr<LockFactory> lockFactory_;
  bool isOpen_ = true;

  void ensureOpen() const;
};

}  // namespace lucene::store
