#include "alloc_track.hpp"
#include <cstdlib>
#include <new>
#include <atomic>

std::atomic<long> alloc_count{0};
std::atomic<long> alloc_bytes{0};
std::atomic<long> free_count{0};
std::atomic<long> alloc_by_bucket[8]{};
int track_allocs = 0;

int size_to_bucket(std::size_t sz) {
    if (sz <= 16)   return 0;
    if (sz <= 32)   return 1;
    if (sz <= 64)   return 2;
    if (sz <= 128)  return 3;
    if (sz <= 256)  return 4;
    if (sz <= 512)  return 5;
    if (sz <= 1024) return 6;
    return 7;
}

namespace {
inline void record(std::size_t n) {
    if (!track_allocs) return;
    alloc_count.fetch_add(1, std::memory_order_relaxed);
    alloc_bytes.fetch_add(static_cast<long>(n), std::memory_order_relaxed);
    alloc_by_bucket[size_to_bucket(n)].fetch_add(1, std::memory_order_relaxed);
}
inline void record_free() {
    if (!track_allocs) return;
    free_count.fetch_add(1, std::memory_order_relaxed);
}
}  // namespace

void* operator new(std::size_t n) {
    record(n);
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t n) {
    record(n);
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc{};
}
void* operator new(std::size_t n, std::align_val_t al) {
    record(n);
    std::size_t align = static_cast<std::size_t>(al);
    std::size_t padded = (n + align - 1) & ~(align - 1);
    if (void* p = ::aligned_alloc(align, padded)) return p;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t n, std::align_val_t al) {
    record(n);
    std::size_t align = static_cast<std::size_t>(al);
    std::size_t padded = (n + align - 1) & ~(align - 1);
    if (void* p = ::aligned_alloc(align, padded)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept                                  { record_free(); std::free(p); }
void operator delete[](void* p) noexcept                                { record_free(); std::free(p); }
void operator delete(void* p, std::size_t) noexcept                     { record_free(); std::free(p); }
void operator delete[](void* p, std::size_t) noexcept                   { record_free(); std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept                { record_free(); std::free(p); }
void operator delete[](void* p, std::align_val_t) noexcept              { record_free(); std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept   { record_free(); std::free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { record_free(); std::free(p); }

void print_alloc_stats(std::FILE* out) {
    std::fprintf(out, "alloc_count=%ld alloc_bytes=%ld free_count=%ld\n",
                 alloc_count.load(), alloc_bytes.load(), free_count.load());
    static const char* labels[8] = {
        "0-16", "17-32", "33-64", "65-128",
        "129-256", "257-512", "513-1024", "1025+"
    };
    for (int i = 0; i < 8; i++)
        std::fprintf(out, "  bucket %s: %ld\n", labels[i], alloc_by_bucket[i].load());
}
