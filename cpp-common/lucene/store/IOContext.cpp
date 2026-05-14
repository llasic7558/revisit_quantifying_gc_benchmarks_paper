#include "IOContext.hpp"

#include <stdexcept>
#include <memory>
#include <utility>

#include "../IOException.hpp"
#include "FlushInfo.hpp"
#include "MergeInfo.hpp"

namespace lucene::store {

IOContext::IOContext()
    : context(Context::DEFAULT), mergeInfo(nullptr), flushInfo(nullptr),
      readOnce(false), load(false) {}

IOContext::IOContext(Context c)
    : context(c), mergeInfo(nullptr), flushInfo(nullptr), readOnce(false), load(false) {
  if (c == Context::MERGE || c == Context::FLUSH) {
    throw lucene::IllegalArgumentException(
        "IOContext(Context) constructor can only be used for READ/DEFAULT");
  }
}

IOContext::IOContext(std::shared_ptr<const MergeInfo> m)
    : context(Context::MERGE), mergeInfo(std::move(m)), flushInfo(nullptr),
      readOnce(false), load(false) {
  if (!mergeInfo) throw lucene::IllegalArgumentException("MergeInfo must not be null");
}

IOContext::IOContext(std::shared_ptr<const FlushInfo> f)
    : context(Context::FLUSH), mergeInfo(nullptr), flushInfo(std::move(f)),
      readOnce(false), load(false) {
  if (!flushInfo) throw lucene::IllegalArgumentException("FlushInfo must not be null");
}

IOContext::IOContext(Context c, std::shared_ptr<const MergeInfo> m,
                     std::shared_ptr<const FlushInfo> f, bool readOnce_, bool load_)
    : context(c), mergeInfo(std::move(m)), flushInfo(std::move(f)),
      readOnce(readOnce_), load(load_) {}

const IOContext& IOContext::DEFAULT_CTX() {
  static const IOContext ctx;
  return ctx;
}

const IOContext& IOContext::READ_CTX() {
  static const IOContext ctx(Context::READ);
  return ctx;
}

const IOContext& IOContext::READONCE_CTX() {
  static const IOContext ctx(Context::READ, nullptr, nullptr, true, false);
  return ctx;
}

}  // namespace lucene::store
