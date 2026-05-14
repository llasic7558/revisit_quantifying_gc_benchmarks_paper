#include "DocumentsWriterPerThreadPool.hpp"
#include <memory>

namespace lucene::index {

DocumentsWriterPerThreadPool::DocumentsWriterPerThreadPool()
    : threadState_(std::make_shared<ThreadState>()) {}

}  // namespace lucene::index
