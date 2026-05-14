#ifndef STD_TOKENIZER_IMPL_H
#define STD_TOKENIZER_IMPL_H

#include <stdint.h>
#include <stdbool.h>
#include "lucene_chars.h"  /* portable char16_t (shim for Apple clang) */

/* Token kinds — values must match StandardTokenizerImpl.java constants
   (see YYEOF, ALPHANUM, NUM, SOUTHEAST_ASIAN, IDEOGRAPHIC, HIRAGANA,
   KATAKANA, HANGUL, EMOJI). */
enum {
    STI_YYEOF = -1,
    STI_ALPHANUM = 0,
    STI_NUM = 1,
    STI_SOUTHEAST_ASIAN = 2,
    STI_IDEOGRAPHIC = 3,
    STI_HIRAGANA = 4,
    STI_KATAKANA = 5,
    STI_HANGUL = 6,
    STI_EMOJI = 7
};

/* Opaque scanner state. */
typedef struct StdTokenizerImpl StdTokenizerImpl;

StdTokenizerImpl *sti_new(void);
void              sti_free(StdTokenizerImpl *s);

/* Supply UTF-16 input; the scanner copies into its own zzBuffer. */
void   sti_set_reader(StdTokenizerImpl *s, const char16_t *utf16, int32_t utf16_len);
void   sti_yyreset(StdTokenizerImpl *s);

/* One scan step. Returns token-kind enum or STI_YYEOF. */
int    sti_get_next_token(StdTokenizerImpl *s);

/* Accessors after a successful sti_get_next_token. */
int32_t sti_yychar(const StdTokenizerImpl *s);            /* start offset (UTF-16) */
int32_t sti_yylength(const StdTokenizerImpl *s);          /* token length (UTF-16) */

/* Copy the current match into a caller-provided buffer. Returns length. */
int32_t sti_copy_token(StdTokenizerImpl *s, char16_t *dst, int32_t dst_cap);

#endif
