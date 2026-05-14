#include "BytesRef.hpp"
#include <algorithm>
#include <cstring>

namespace lucene {

BytesRef::BytesRef() : offset(0), length(0) {}

BytesRef::BytesRef(int capacity) : bytes(static_cast<std::size_t>(capacity), 0),
                                    offset(0), length(0) {}

BytesRef::BytesRef(const std::vector<uint8_t>& b)
    : bytes(b), offset(0), length(static_cast<int>(b.size())) {}

BytesRef::BytesRef(const std::vector<uint8_t>& b, int off, int len)
    : bytes(b), offset(off), length(len) {}

BytesRef::BytesRef(const std::string& utf8)
    : bytes(utf8.begin(), utf8.end()), offset(0),
      length(static_cast<int>(utf8.size())) {}

BytesRef BytesRef::fromArenaPtr(const uint8_t* p, int len) {
    BytesRef r;
    r.slice_ptr = p;
    r.offset = 0;
    r.length = len;
    return r;
}

bool BytesRef::bytesEquals(const BytesRef& other) const {
    if (length != other.length) return false;
    if (length == 0) return true;
    return std::memcmp(data(), other.data(),
                       static_cast<std::size_t>(length)) == 0;
}

int BytesRef::compareTo(const BytesRef& other) const {
    int minLen = length < other.length ? length : other.length;
    if (minLen > 0) {
        int cmp = std::memcmp(data(), other.data(),
                              static_cast<std::size_t>(minLen));
        if (cmp != 0) return cmp;
    }
    return length - other.length;
}

std::size_t BytesRef::hashCode() const {
    // FNV-1 over the slice. Matches Lucene's hashing intent; exact bit-compat
    // with Java's int hashCode is not required (we don't cross the boundary).
    std::size_t h = 0;
    const uint8_t* p = data();
    for (int i = 0; i < length; i++) {
        h = (h * 31) + p[i];
    }
    return h;
}

std::string BytesRef::utf8ToString() const {
    return std::string(reinterpret_cast<const char*>(data()),
                       static_cast<std::size_t>(length));
}

BytesRef BytesRef::deepCopyOf(const BytesRef& src) {
    BytesRef out;
    const uint8_t* p = src.data();
    out.bytes.assign(p, p + src.length);
    out.offset = 0;
    out.length = src.length;
    return out;
}

}  // namespace lucene
