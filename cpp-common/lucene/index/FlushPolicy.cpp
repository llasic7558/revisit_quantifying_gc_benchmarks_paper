#include "FlushPolicy.hpp"

#include "LiveIndexWriterConfig.hpp"
#include <memory>

namespace lucene::index {

void FlushPolicy::init(std::shared_ptr<LiveIndexWriterConfig> config) {
  indexWriterConfig_ = config;
}

}  // namespace lucene::index
