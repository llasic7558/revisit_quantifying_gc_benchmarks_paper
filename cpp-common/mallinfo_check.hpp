#ifndef CPP_COMMON_MALLINFO_CHECK_HPP
#define CPP_COMMON_MALLINFO_CHECK_HPP

#include <cstdio>

// T3 — glibc mallinfo2 reader, independent of T1.
//
// On non-glibc platforms (macOS, musl, etc.) get_mallinfo_total_bytes()
// returns 0 and the summary prints "unavailable". The T1↔T3 agreement
// check skips cleanly on those platforms.

long get_mallinfo_total_bytes();             // uordblks + hblkhd on Linux/glibc; 0 elsewhere
void print_mallinfo_summary(std::FILE* out);
void print_t1_t3_agreement(std::FILE* out);  // reads T1's alloc_bytes; flags drift >20%

#endif
