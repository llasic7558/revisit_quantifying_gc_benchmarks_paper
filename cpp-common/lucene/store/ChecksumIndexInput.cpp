#include "ChecksumIndexInput.hpp"

namespace lucene::store {

void ChecksumIndexInput::seek(int64_t pos) {
  int64_t curFP = getFilePointer();
  if (pos < curFP) {
    throw lucene::IOException("ChecksumIndexInput cannot seek backward");
  }
  skipBytes(static_cast<size_t>(pos - curFP));
}

}  // namespace lucene::store
