#include "Directory.hpp"

#include "BufferedChecksumIndexInput.hpp"
#include "IOContext.hpp"
#include <memory>

namespace lucene::store {

std::shared_ptr<ChecksumIndexInput> Directory::openChecksumInput(const std::string& name,
                                                                   const IOContext& ctx) {
  return std::make_shared<BufferedChecksumIndexInput>(openInput(name, ctx));
}

}  // namespace lucene::store
