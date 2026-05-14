#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

#include "BaseDirectory.hpp"

namespace lucene::store {

class FSDirectory : public BaseDirectory {
 public:
  FSDirectory(std::string path, std::shared_ptr<LockFactory> lockFactory);

  std::vector<std::string> listAll() override;
  void deleteFile(const std::string& name) override;
  int64_t fileLength(const std::string& name) override;

  std::shared_ptr<IndexOutput> createOutput(const std::string& name,
                                             const IOContext& ctx) override;
  std::shared_ptr<IndexOutput> createTempOutput(const std::string& prefix,
                                                 const std::string& suffix,
                                                 const IOContext& ctx) override;

  void sync(const std::set<std::string>& names) override;
  void syncMetaData() override;
  void rename(const std::string& source, const std::string& dest) override;

  void close() override;

  const std::filesystem::path& getDirectory() const { return path_; }

 protected:
  const std::filesystem::path path_;
  uint64_t nextTempCounter_ = 0;
};

}  // namespace lucene::store
