#pragma once

#include <memory>

namespace lucene::store {

class FlushInfo;
class MergeInfo;

class IOContext {
 public:
  enum class Context { MERGE, READ, FLUSH, DEFAULT };

  const Context context;
  const std::shared_ptr<const MergeInfo> mergeInfo;
  const std::shared_ptr<const FlushInfo> flushInfo;
  const bool readOnce;
  const bool load;

  IOContext();
  explicit IOContext(Context c);
  IOContext(std::shared_ptr<const MergeInfo> m);
  IOContext(std::shared_ptr<const FlushInfo> f);
  IOContext(Context c, std::shared_ptr<const MergeInfo> m,
            std::shared_ptr<const FlushInfo> f, bool readOnce, bool load);

  static const IOContext& DEFAULT_CTX();
  static const IOContext& READ_CTX();
  static const IOContext& READONCE_CTX();
};

}  // namespace lucene::store
