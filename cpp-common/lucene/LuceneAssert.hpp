#pragma once

#include <cstdio>
#include <cstdlib>

// LUCENE_ASSERT mirrors Java's `assert cond : msg`.
// Enabled when -DLUCENE_ASSERT is passed to the compiler (debug builds).
// In release builds the expression is not evaluated.
#ifdef LUCENE_ASSERT
#  define LUCENE_ASSERT_MSG(cond, msg)                                          \
    do {                                                                        \
      if (!(cond)) {                                                            \
        std::fprintf(stderr,                                                    \
                     "LUCENE_ASSERT failed: %s\n  at %s:%d in %s\n  msg: %s\n", \
                     #cond, __FILE__, __LINE__, __func__, (msg));               \
        std::abort();                                                           \
      }                                                                         \
    } while (0)
#  define LUCENE_ASSERT_TRUE(cond) LUCENE_ASSERT_MSG(cond, "")
#else
#  define LUCENE_ASSERT_MSG(cond, msg) ((void)0)
#  define LUCENE_ASSERT_TRUE(cond) ((void)0)
#endif
