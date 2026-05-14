#ifndef CPP_COMMON_LUCENE_UTIL_BYTES_ARENA_HPP
#define CPP_COMMON_LUCENE_UTIL_BYTES_ARENA_HPP

// Per-segment bump allocator over a list of byte blocks. Hands out
// BytesRef slices (slice_ptr-mode) that remain valid for the arena's
// lifetime. Single-threaded (one arena per consumer scope). Move-only.
//
// Block list (std::deque of std::vector<uint8_t>) is used so that
// previously allocated slices keep stable addresses when a new block
// is pushed — std::vector's resize would invalidate older slices.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

#include "../BytesRef.hpp"

namespace lucene {

class BytesArena {
public:
    static constexpr std::size_t kBlockSize = 64 * 1024;

    BytesArena();
    ~BytesArena() = default;
    BytesArena(const BytesArena&) = delete;
    BytesArena& operator=(const BytesArena&) = delete;
    BytesArena(BytesArena&&) = default;
    BytesArena& operator=(BytesArena&&) = default;

    // Allocate `len` bytes initialized from `src`, return slice referring to them.
    BytesRef allocate(const uint8_t* src, std::size_t len);

    // Allocate `len` bytes, leave them uninitialized. Caller fills via
    // mutableData(). Slice remains valid for arena lifetime.
    BytesRef reserve(std::size_t len);

    // Allocate a + b concatenated.
    BytesRef concat(const BytesRef& a, const BytesRef& b);

    // Mutable pointer into a slice owned by this arena. Caller must ensure
    // the slice was returned by this arena.
    uint8_t* mutableData(const BytesRef& slice) {
        // Slice mode stores const pointer to keep BytesRef API const-correct;
        // the underlying block storage is non-const inside this arena.
        return const_cast<uint8_t*>(slice.slice_ptr);
    }

    // Total bytes allocated (sum across all blocks).
    std::size_t bytesUsed() const { return bytes_used_; }

private:
    // Allocate `len` raw bytes; returns pointer into a block whose lifetime
    // matches this arena. Pointer is stable for arena lifetime.
    uint8_t* allocate_raw(std::size_t len);

    void push_block(std::size_t at_least);

    std::deque<std::vector<uint8_t>> blocks_;
    std::size_t cursor_ = 0;       // bytes used in the current (last) block
    std::size_t bytes_used_ = 0;   // total bytes used across all blocks
};

}  // namespace lucene

#endif
