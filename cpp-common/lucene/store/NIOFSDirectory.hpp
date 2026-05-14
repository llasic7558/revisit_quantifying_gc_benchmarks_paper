#pragma once

#include "FSDirectory.hpp"
#include <memory>

namespace lucene::store {

class NIOFSDirectory : public FSDirectory {
 public:
  explicit NIOFSDirectory(std::string path,
                          std::shared_ptr<LockFactory> lockFactory = nullptr);
  std::shared_ptr<IndexInput> openInput(const std::string& name,
                                         const IOContext& ctx) override;
};

}  // namespace lucene::store
