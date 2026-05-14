#include "FSDirectory.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <memory>
#include <system_error>
#include <utility>

#include "../IOException.hpp"
#include "BufferedIndexOutput.hpp"
#include "IOContext.hpp"
#include "NoLockFactory.hpp"

namespace lucene::store {

namespace {

class FSIndexOutput : public BufferedIndexOutput {
 public:
  FSIndexOutput(const std::filesystem::path& path, const std::string& name)
      : BufferedIndexOutput(path.string(), name) {
    fd_ = ::open(path.string().c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd_ < 0) throw lucene::IOException("open(" + path.string() + ") failed: " +
                                    std::strerror(errno));
  }

  ~FSIndexOutput() override {
    if (fd_ >= 0) {
      ::close(fd_);
      fd_ = -1;
    }
  }

  void writeInternal(int64_t pos, const uint8_t* buf, size_t len) override {
    size_t written = 0;
    while (written < len) {
      ssize_t n = ::pwrite(fd_, buf + written, len - written,
                           pos + static_cast<off_t>(written));
      if (n < 0) {
        if (errno == EINTR) continue;
        throw lucene::IOException(std::string("pwrite failed: ") + std::strerror(errno));
      }
      if (n == 0) throw lucene::IOException("pwrite returned 0");
      written += static_cast<size_t>(n);
    }
  }

  void close() override {
    if (fd_ < 0) return;
    flush();
    if (::close(fd_) != 0) {
      throw lucene::IOException(std::string("close failed: ") + std::strerror(errno));
    }
    fd_ = -1;
  }

 private:
  int fd_ = -1;
};

}  // namespace

FSDirectory::FSDirectory(std::string path, std::shared_ptr<LockFactory> lockFactory)
    : BaseDirectory(std::move(lockFactory)), path_(std::move(path)) {
  std::error_code ec;
  std::filesystem::create_directories(path_, ec);
  if (ec) throw lucene::IOException("create_directories failed: " + ec.message());
}

std::vector<std::string> FSDirectory::listAll() {
  ensureOpen();
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(path_, ec)) {
    if (!entry.is_regular_file()) continue;
    out.push_back(entry.path().filename().string());
  }
  if (ec) throw lucene::IOException("listAll failed: " + ec.message());
  std::sort(out.begin(), out.end());
  return out;
}

void FSDirectory::deleteFile(const std::string& name) {
  ensureOpen();
  std::error_code ec;
  std::filesystem::remove(path_ / name, ec);
  if (ec) throw lucene::IOException("remove failed: " + ec.message());
}

int64_t FSDirectory::fileLength(const std::string& name) {
  ensureOpen();
  std::error_code ec;
  auto sz = std::filesystem::file_size(path_ / name, ec);
  if (ec) throw lucene::IOException("file_size failed: " + ec.message());
  return static_cast<int64_t>(sz);
}

std::shared_ptr<IndexOutput> FSDirectory::createOutput(const std::string& name,
                                                        const IOContext& /*ctx*/) {
  ensureOpen();
  return std::make_shared<FSIndexOutput>(path_ / name, name);
}

std::shared_ptr<IndexOutput> FSDirectory::createTempOutput(const std::string& prefix,
                                                            const std::string& suffix,
                                                            const IOContext& /*ctx*/) {
  ensureOpen();
  for (;;) {
    std::string name = prefix + "_" + std::to_string(nextTempCounter_++) + "_" + suffix +
                       ".tmp";
    auto full = path_ / name;
    if (!std::filesystem::exists(full)) {
      return std::make_shared<FSIndexOutput>(full, name);
    }
  }
}

void FSDirectory::sync(const std::set<std::string>& names) {
  ensureOpen();
  for (const auto& name : names) {
    auto full = path_ / name;
    int fd = ::open(full.string().c_str(), O_RDONLY);
    if (fd < 0) throw lucene::IOException(std::string("sync open failed: ") + std::strerror(errno));
    if (::fsync(fd) != 0) {
      ::close(fd);
      throw lucene::IOException(std::string("sync fsync failed: ") + std::strerror(errno));
    }
    ::close(fd);
  }
}

void FSDirectory::syncMetaData() {
  ensureOpen();
  int fd = ::open(path_.string().c_str(), O_RDONLY);
  if (fd < 0) return;
  ::fsync(fd);
  ::close(fd);
}

void FSDirectory::rename(const std::string& source, const std::string& dest) {
  ensureOpen();
  std::error_code ec;
  std::filesystem::rename(path_ / source, path_ / dest, ec);
  if (ec) throw lucene::IOException("rename failed: " + ec.message());
}

void FSDirectory::close() { isOpen_ = false; }

}  // namespace lucene::store
