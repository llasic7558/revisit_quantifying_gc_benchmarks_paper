#ifndef CPP_COMMON_ALLOC_TRACK_HPP
#define CPP_COMMON_ALLOC_TRACK_HPP

#include <atomic>
#include <cstddef>
#include <cstdio>

// T1 — global operator new / delete interposer.
//
// Counters are std::atomic<long> so benchmark ports that use pthreads
// (cpp-h2, possibly cpp-sunflow / cpp-graphchi) get correct counts
// without needing their own synchronisation.

extern std::atomic<long> alloc_count;
extern std::atomic<long> alloc_bytes;
extern std::atomic<long> free_count;
extern std::atomic<long> alloc_by_bucket[8];

// Toggles recording on/off at runtime. Benchmark main() typically sets
// this to 1 only if --alloc-stats was passed, so non-stats runs pay
// no counter traffic.
extern int track_allocs;

int  size_to_bucket(std::size_t sz);
void print_alloc_stats(std::FILE* out);  // prints alloc_count / alloc_bytes / buckets

#endif
