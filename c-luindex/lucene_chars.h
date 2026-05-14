#ifndef LUCENE_CHARS_H
#define LUCENE_CHARS_H

#include <stdint.h>

/* <uchar.h> is C11 and ships with glibc/musl but not with Apple's libc.
   Fall back to the equivalent typedef (char16_t is defined as
   uint_least16_t by the C11 standard). */
#if defined(__has_include)
#  if __has_include(<uchar.h>)
#    include <uchar.h>
#  else
typedef uint_least16_t char16_t;
#  endif
#else
#  include <uchar.h>
#endif

/* Convert UTF-8 bytes to UTF-16 code units (Java `char` model).
   Returns number of UTF-16 code units written. Does not null-terminate.
   Invalid sequences are replaced with U+FFFD. */
int32_t lc_utf8_to_utf16(const char *utf8, int32_t utf8_len,
                         char16_t *out, int32_t out_cap);

/* Reverse conversion. Returns number of UTF-8 bytes written.
   Does not null-terminate. */
int32_t lc_utf16_to_utf8(const char16_t *utf16, int32_t utf16_len,
                         char *out, int32_t out_cap);

/* Read a code point from a UTF-16 buffer at index i; advance i past
   the consumed code units. Matches Java Character.codePointAt semantics. */
int32_t lc_codepoint_at(const char16_t *buf, int32_t i, int32_t limit);

/* Write a code point as UTF-16 into buf[i..]; returns number of code
   units written (1 or 2). Matches Java Character.toChars. */
int32_t lc_code_point_to_chars(int32_t cp, char16_t *buf, int32_t i);

#endif
