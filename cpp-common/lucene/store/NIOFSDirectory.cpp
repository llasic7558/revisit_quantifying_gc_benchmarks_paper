#include "NIOFSDirectory.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <memory>
#include <utility>

#include "../IOException.hpp"
#include "BufferedIndexInput.hpp"
#include "IOContext.hpp"
#include "NoLockFactory.hpp"

namespace lucene::store {

namespace {

struct SharedFD {
  int fd;
  int64_t length;
  explicit SharedFD(const std::filesystem::path& p) {
    fd = ::open(p.string().c_str(), O_RDONLY);
    if (fd < 0) {
      throw lucene::IOException("open(" + p.string() + ") failed: " + std::strerror(errno));
    }
    struct stat st {};
    if (::fstat(fd, &st) != 0) {
      ::close(fd);
      throw lucene::IOException(std::string("fstat failed: ") + std::strerror(errno));
    }
    length = static_cast<int64_t>(st.st_size);
  }
  ~SharedFD() { if (fd >= 0) ::close(fd); }
  SharedFD(const SharedFD&) = delete;
  SharedFD& operator=(const SharedFD&) = delete;
};

class NIOFSIndexInput : public BufferedIndexInput {
 public:
  NIOFSIndexInput(std::shared_ptr<SharedFD> sfd, const std::string& name,
                  int64_t off, int64_t len)
      : BufferedIndexInput(name), sfd_(std::move(sfd)), offset_(off), length_(len) {}

  int64_t length() const override { return length_; }

  void readInternal(int64_t pos, uint8_t* buf, size_t len) override {
    size_t done = 0;
    while (done < len) {
      ssize_t n = ::pread(sfd_->fd, buf + done, len - done,
                          offset_ + pos + static_cast<off_t>(done));
      if (n < 0) {
        if (errno == EINTR) continue;
        throw lucene::IOException(std::string("pread failed: ") + std::strerror(errno));
      }
      if (n == 0) throw lucene::EOFException("NIOFSIndexInput EOF");
      done += static_cast<size_t>(n);
    }
  }

  std::shared_ptr<IndexInput> slice(const std::string& sliceDesc, int64_t off,
                                     int64_t len) override {
    if (off < 0 || len < 0 || off + len > length_) {
      throw lucene::IllegalArgumentException("slice out of range");
    }
    return std::make_shared<NIOFSIndexInput>(sfd_, sliceDesc, offset_ + off, len);
  }

  std::shared_ptr<DataInput> clone() const override {
    auto c = std::make_shared<NIOFSIndexInput>(sfd_, resourceDescription, offset_, length_);
    c->seek(const_cast<NIOFSIndexInput*>(this)->getFilePointer());
    return c;
  }

  void close() override { sfd_.reset(); }

 private:
  std::shared_ptr<SharedFD> sfd_;
  int64_t offset_;
  int64_t length_;
};

}  // namespace

NIOFSDirectory::NIOFSDirectory(std::string path, std::shared_ptr<LockFactory> lockFactory)
    : FSDirectory(std::move(path),
                  lockFactory ? lockFactory
                              : std::shared_ptr<LockFactory>(&NoLockFactory::INSTANCE(),
                                                              [](LockFactory*) {})) {}

std::shared_ptr<IndexInput> NIOFSDirectory::openInput(const std::string& name,
                                                       const IOContext& /*ctx*/) {
  ensureOpen();
  auto full = path_ / name;
  auto sfd = std::make_shared<SharedFD>(full);
  return std::make_shared<NIOFSIndexInput>(sfd, name, 0, sfd->length);
}

}  // namespace lucene::store
