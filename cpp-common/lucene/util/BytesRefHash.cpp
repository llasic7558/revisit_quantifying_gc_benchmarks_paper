#include "BytesRefHash.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <utility>

#include "../IOException.hpp"

namespace lucene::util {

static uint32_t murmur_hash(const uint8_t* data, int len) {
  // TODO(Phase 2): port StringHelper.murmurhash3_x86_32 for FST byte parity.
  uint32_t h = 0x9747b28c;
  for (int i = 0; i < len; i++) {
    h ^= data[i];
    h *= 0x5bd1e995;
    h ^= h >> 15;
  }
  return h;
}

BytesRefHash::BytesRefHash(std::shared_ptr<ByteBlockPool> pool)
    : pool_(std::move(pool)), hashSize_(DEFAULT_CAPACITY),
      hashHalfSize_(DEFAULT_CAPACITY / 2), hashMask_(DEFAULT_CAPACITY - 1) {
  ids_.assign(hashSize_, -1);
  byteStarts_.reserve(hashHalfSize_);
}

int BytesRefHash::doHash(const lucene::BytesRef& bytes) const {
  return static_cast<int>(
      murmur_hash(bytes.bytes.data() + bytes.offset, bytes.length) & hashMask_);
}

int BytesRefHash::findHash(const lucene::BytesRef& bytes, int code) const {
  int idx = code;
  int id;
  while ((id = ids_[idx]) != -1) {
    if (equalsAt(byteStarts_[id], bytes)) return id;
    idx = (idx + 1) & hashMask_;
  }
  return -1;
}

int BytesRefHash::find(const lucene::BytesRef& bytes) const {
  int code = doHash(bytes);
  return findHash(bytes, code);
}

int BytesRefHash::add(const lucene::BytesRef& bytes) {
  int code = doHash(bytes);
  int idx = code;
  int id;
  while ((id = ids_[idx]) != -1) {
    if (equalsAt(byteStarts_[id], bytes)) return -id - 1;
    idx = (idx + 1) & hashMask_;
  }

  int64_t start = writeToPool(bytes);
  id = count_++;
  if (static_cast<int>(byteStarts_.size()) < id + 1) byteStarts_.resize(id + 1);
  byteStarts_[id] = start;
  ids_[idx] = id;

  if (count_ >= hashHalfSize_) rehash(hashSize_ * 2);
  return id;
}

bool BytesRefHash::equalsAt(int64_t offset, const lucene::BytesRef& bytes) const {
  // Phase 1: 2-byte little-endian length prefix; Phase 2 replaces with VInt.
  uint8_t lo = pool_->read(static_cast<size_t>(offset));
  uint8_t hi = pool_->read(static_cast<size_t>(offset + 1));
  int len = static_cast<int>(lo) | (static_cast<int>(hi) << 8);
  if (len != bytes.length) return false;
  for (int i = 0; i < len; i++) {
    if (pool_->read(static_cast<size_t>(offset + 2 + i)) != bytes.bytes[bytes.offset + i]) return false;
  }
  return true;
}

int64_t BytesRefHash::writeToPool(const lucene::BytesRef& bytes) {
  int64_t start = pool_->byteOffset + pool_->byteUpto;
  pool_->append(static_cast<uint8_t>(bytes.length & 0xFF));
  pool_->append(static_cast<uint8_t>((bytes.length >> 8) & 0xFF));
  pool_->appendBytes(bytes.bytes.data() + bytes.offset,
                     static_cast<size_t>(bytes.length));
  lastTermStart_ = start;
  return start;
}

bool BytesRefHash::equalsAtPoolOffset(int64_t poolOffset, int64_t textStart) const {
  // Both are pool offsets; compare the raw bytes they point to.
  // Read lengths from both.
  uint8_t lo1 = pool_->read(static_cast<size_t>(poolOffset));
  uint8_t hi1 = pool_->read(static_cast<size_t>(poolOffset + 1));
  int len1 = static_cast<int>(lo1) | (static_cast<int>(hi1) << 8);

  uint8_t lo2 = pool_->read(static_cast<size_t>(textStart));
  uint8_t hi2 = pool_->read(static_cast<size_t>(textStart + 1));
  int len2 = static_cast<int>(lo2) | (static_cast<int>(hi2) << 8);

  if (len1 != len2) return false;
  for (int i = 0; i < len1; i++) {
    if (pool_->read(static_cast<size_t>(poolOffset + 2 + i)) !=
        pool_->read(static_cast<size_t>(textStart + 2 + i)))
      return false;
  }
  return true;
}

int BytesRefHash::addByPoolOffset(int32_t textStart) {
  // Read the BytesRef at textStart to compute the hash.
  uint8_t lo = pool_->read(static_cast<size_t>(textStart));
  uint8_t hi = pool_->read(static_cast<size_t>(textStart + 1));
  int len = static_cast<int>(lo) | (static_cast<int>(hi) << 8);

  // Build a temporary BytesRef for hashing.
  std::vector<uint8_t> tmp(static_cast<size_t>(len));
  for (int i = 0; i < len; i++) {
    tmp[static_cast<size_t>(i)] = pool_->read(static_cast<size_t>(textStart + 2 + i));
  }
  lucene::BytesRef ref;
  ref.bytes = tmp;
  ref.offset = 0;
  ref.length = len;

  uint32_t h = 0x9747b28c;
  for (int i = 0; i < len; i++) {
    h ^= tmp[static_cast<size_t>(i)];
    h *= 0x5bd1e995;
    h ^= h >> 15;
  }
  int code = static_cast<int>(h & static_cast<uint32_t>(hashMask_));

  int idx = code;
  int id;
  while ((id = ids_[idx]) != -1) {
    if (equalsAtPoolOffset(textStart, byteStarts_[id])) return -id - 1;
    idx = (idx + 1) & hashMask_;
  }

  // New term — we don't write to the pool again; the bytes are already there.
  id = count_++;
  if (static_cast<int>(byteStarts_.size()) < id + 1) byteStarts_.resize(id + 1);
  byteStarts_[id] = textStart;
  lastTermStart_ = textStart;
  ids_[idx] = id;

  if (count_ >= hashHalfSize_) rehash(hashSize_ * 2);
  return id;
}

void BytesRefHash::clear(bool /*resetPool*/) {
  // Reset the hash table.
  std::fill(ids_.begin(), ids_.end(), -1);
  byteStarts_.clear();
  count_ = 0;
}

void BytesRefHash::reinit() {
  clear(false);
}

void BytesRefHash::rehash(int newSize) {
  hashSize_ = newSize;
  hashMask_ = newSize - 1;
  hashHalfSize_ = newSize / 2;
  std::vector<int32_t> newIds(newSize, -1);
  for (int oldIdx = 0; oldIdx < static_cast<int>(ids_.size()); oldIdx++) {
    int id = ids_[oldIdx];
    if (id < 0) continue;
    lucene::BytesRef ref = get(id);
    int code = static_cast<int>(
        murmur_hash(ref.bytes.data() + ref.offset, ref.length) & hashMask_);
    int idx = code;
    while (newIds[idx] != -1) idx = (idx + 1) & hashMask_;
    newIds[idx] = id;
  }
  ids_ = std::move(newIds);
}

lucene::BytesRef BytesRefHash::get(int id) const {
  int64_t offset = byteStarts_[id];
  uint8_t lo = pool_->read(static_cast<size_t>(offset));
  uint8_t hi = pool_->read(static_cast<size_t>(offset + 1));
  int len = static_cast<int>(lo) | (static_cast<int>(hi) << 8);
  lucene::BytesRef r;
  r.bytes.resize(len);
  for (int i = 0; i < len; i++) r.bytes[i] = pool_->read(static_cast<size_t>(offset + 2 + i));
  r.offset = 0;
  r.length = len;
  return r;
}

std::vector<int32_t> BytesRefHash::sort() {
  std::vector<int32_t> result;
  result.reserve(static_cast<size_t>(count_));
  for (int i = 0; i < count_; i++) result.push_back(i);
  std::sort(result.begin(), result.end(), [this](int a, int b) {
    lucene::BytesRef ra = get(a);
    lucene::BytesRef rb = get(b);
    int minLen = std::min(ra.length, rb.length);
    for (int i = 0; i < minLen; i++) {
      int diff = static_cast<int>(static_cast<uint8_t>(ra.bytes[ra.offset + i])) -
                 static_cast<int>(static_cast<uint8_t>(rb.bytes[rb.offset + i]));
      if (diff != 0) return diff < 0;
    }
    return ra.length < rb.length;
  });
  return result;
}

}  // namespace lucene::util
