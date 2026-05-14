#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace lucene::store {

class IOContext;
class IndexInput;
class IndexOutput;
class ChecksumIndexInput;
class Lock;

class Directory {
 public:
  virtual ~Directory() = default;

  virtual std::vector<std::string> listAll() = 0;
  virtual void deleteFile(const std::string& name) = 0;
  virtual int64_t fileLength(const std::string& name) = 0;

  virtual std::shared_ptr<IndexOutput> createOutput(const std::string& name,
                                                    const IOContext& ctx) = 0;
  virtual std::shared_ptr<IndexOutput> createTempOutput(const std::string& prefix,
                                                        const std::string& suffix,
                                                        const IOContext& ctx) = 0;

  virtual void sync(const std::set<std::string>& names) = 0;
  virtual void syncMetaData() = 0;
  virtual void rename(const std::string& source, const std::string& dest) = 0;

  virtual std::shared_ptr<IndexInput> openInput(const std::string& name,
                                                 const IOContext& ctx) = 0;

  /** Open a ChecksumIndexInput (wraps openInput in BufferedChecksumIndexInput). */
  std::shared_ptr<ChecksumIndexInput> openChecksumInput(const std::string& name,
                                                         const IOContext& ctx);

  virtual std::shared_ptr<Lock> obtainLock(const std::string& name) = 0;

  virtual void close() = 0;
};

}  // namespace lucene::store
