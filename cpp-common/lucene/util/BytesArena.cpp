#include "BytesArena.hpp"

#include <algorithm>
#include <cstring>

namespace lucene {

BytesArena::BytesArena() {
    // Lazily push first block on first allocation; nothing to do here.
}

void BytesArena::push_block(std::size_t at_least) {
    std::size_t cap = std::max(kBlockSize, at_least);
    blocks_.emplace_back();
    blocks_.back().resize(cap);
    cursor_ = 0;
}

uint8_t* BytesArena::allocate_raw(std::size_t len) {
    if (blocks_.empty()) {
        push_block(len);
    } else if (cursor_ + len > blocks_.back().size()) {
        // Current block can't fit; push a new one. Older slices into prior
        // blocks remain valid because std::deque does not relocate elements.
        push_block(len);
    }
    uint8_t* p = blocks_.back().data() + cursor_;
    cursor_ += len;
    bytes_used_ += len;
    return p;
}

BytesRef BytesArena::allocate(const uint8_t* src, std::size_t len) {
    uint8_t* p = allocate_raw(len);
    if (len) std::memcpy(p, src, len);
    return BytesRef::fromArenaPtr(p, static_cast<int>(len));
}

BytesRef BytesArena::reserve(std::size_t len) {
    uint8_t* p = allocate_raw(len);
    return BytesRef::fromArenaPtr(p, static_cast<int>(len));
}

BytesRef BytesArena::concat(const BytesRef& a, const BytesRef& b) {
    std::size_t total = static_cast<std::size_t>(a.length) +
                        static_cast<std::size_t>(b.length);
    uint8_t* p = allocate_raw(total);
    if (a.length) std::memcpy(p, a.data(), static_cast<std::size_t>(a.length));
    if (b.length) std::memcpy(p + a.length, b.data(),
                              static_cast<std::size_t>(b.length));
    return BytesRef::fromArenaPtr(p, static_cast<int>(total));
}

}  // namespace lucene
