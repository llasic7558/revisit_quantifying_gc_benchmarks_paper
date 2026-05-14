# c-lusearch + c-luindex: Exact Lucene 9.10.0 Match — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rebuild c-luindex and c-lusearch to produce byte-identical search results to Apache Lucene 9.10.0 as used by DaCapo Chopin.

**Architecture:** Fix three bugs in the existing C code: (1) replace `isalpha()` tokenizer with ICU4C UAX#29, (2) remove the 33 stop words (Lucene's `StandardAnalyzer` has none), (3) add SmallFloat norm encoding and use Lucene's exact BM25 formula. Validate by comparing output against real Lucene via `LuceneTermDumper.java` and `LuceneSearcher.java`.

**Tech Stack:** C11, ICU4C (`libicu`), pthreads, Lucene 9.10.0 (Java, for validation only)

**Spec:** `docs/superpowers/specs/2026-04-01-c-lusearch-lucene-exact-match-design.md`

---

## File Structure

```
benchmarks/
├── c-luindex/
│   ├── luindex.h          # MODIFY: remove stop words, add norm types + ICU token API
│   ├── luindex.c          # MODIFY: track doc token counts, pass to writer
│   ├── tokenizer.c        # REWRITE: ICU4C UAX#29, no stop words
│   ├── norms.c            # NEW: SmallFloat encode/decode, LENGTH_TABLE
│   ├── index.c            # NO CHANGE
│   ├── input.c            # NO CHANGE
│   ├── writer.c           # MODIFY: write norms.bin alongside index.bin
│   ├── alloc_track.c      # NO CHANGE
│   ├── Makefile            # MODIFY: add ICU flags
│   ├── LuceneTermDumper.java  # VERIFY: uses StandardAnalyzer defaults
│   ├── test_tokenizer_main.c  # REWRITE: ICU tokenizer tests
│   ├── test_norms_main.c      # NEW: SmallFloat tests
│   └── test_writer_main.c     # MODIFY: verify norms.bin output
│
├── c-lusearch/
│   ├── lusearch.h         # MODIFY: add norms + sumTotalTermFreq to SearchIndex
│   ├── lusearch.c         # NO CHANGE (threading/output logic unchanged)
│   ├── index_reader.c     # MODIFY: load norms.bin, compute sumTotalTermFreq
│   ├── searcher.c         # MODIFY: Lucene BM25 formula with LENGTH_TABLE
│   ├── query.c            # MODIFY: ICU lowercase query terms
│   ├── norms.c            # NEW: copy of c-luindex/norms.c (same pattern as alloc_track.c)
│   ├── alloc_track.c      # NO CHANGE
│   ├── Makefile            # MODIFY: add ICU flags, add norms.c
│   ├── LuceneSearcher.java    # VERIFY: uses StandardAnalyzer defaults
│   ├── test_index_reader_main.c  # MODIFY: test norms loading
│   ├── test_searcher_main.c      # MODIFY: test Lucene BM25 formula
│   └── test_query_main.c        # MODIFY: test lowercase query terms
│
└── install_deps.sh        # MODIFY: add --icu flag
```

---

### Task 1: SmallFloat Norm Encoding Module

**Files:**
- Create: `c-luindex/norms.c`
- Modify: `c-luindex/luindex.h` (add prototypes)
- Create: `c-luindex/test_norms_main.c`
- Modify: `c-luindex/Makefile` (add test target)

- [ ] **Step 1: Write the failing test**

Create `c-luindex/test_norms_main.c`:

```c
#include "luindex.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static int tests_run = 0;
static int tests_passed = 0;

#define ASSERT(msg, cond) do { \
    tests_run++; \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); } \
    else { tests_passed++; } \
} while(0)

int main(void) {
    /* Lucene SmallFloat.intToByte4() exact values verified against Java */

    /* Values 0-23 stored exactly */
    ASSERT("encode(0) == 0", encode_norm(0) == 0);
    ASSERT("encode(1) == 1", encode_norm(1) == 1);
    ASSERT("encode(23) == 23", encode_norm(23) == 23);

    /* First lossy bucket */
    ASSERT("encode(24) == 24", encode_norm(24) == 24);
    ASSERT("encode(25) == 25", encode_norm(25) == 25);
    ASSERT("encode(39) == 39", encode_norm(39) == 39);
    ASSERT("encode(40) == 40", encode_norm(40) == 40);
    ASSERT("encode(41) == 40", encode_norm(41) == 40);
    ASSERT("encode(42) == 41", encode_norm(42) == 41);

    /* Larger values */
    ASSERT("encode(100) == 62", encode_norm(100) == 62);
    ASSERT("encode(1000) == 132", encode_norm(1000) == 132);

    /* Round-trip: decode(encode(x)) should be close to x */
    init_length_table();

    ASSERT("decode(encode(1)) == 1", LENGTH_TABLE[encode_norm(1)] == 1.0f);
    ASSERT("decode(encode(23)) == 23", LENGTH_TABLE[encode_norm(23)] == 23.0f);
    ASSERT("decode(encode(100)) close to 100",
           fabsf(LENGTH_TABLE[encode_norm(100)] - 100.0f) <= 4.0f);
    ASSERT("decode(encode(1000)) close to 1000",
           fabsf(LENGTH_TABLE[encode_norm(1000)] - 1000.0f) <= 32.0f);

    /* Clamp at 255 */
    ASSERT("encode(very large) == 255", encode_norm(10000000) == 255);

    /* LENGTH_TABLE[0] should be 0 (empty doc) */
    ASSERT("LENGTH_TABLE[0] == 0", LENGTH_TABLE[0] == 0.0f);

    printf("norms: %d/%d tests passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
```

- [ ] **Step 2: Add prototypes to luindex.h**

Add after the existing function prototypes (after `void document_free(Document *doc);` around line 81):

```c
/* ── Norm Encoding (SmallFloat, matches Lucene intToByte4/byte4ToInt) ── */
uint8_t encode_norm(int32_t doc_length);
int32_t decode_norm(uint8_t encoded);
extern float LENGTH_TABLE[256];
void init_length_table(void);
```

Also add `#include <stdint.h>` to the includes at the top of luindex.h if not already present.

- [ ] **Step 3: Implement norms.c**

Create `c-luindex/norms.c`:

```c
#include "luindex.h"
#include <stdint.h>

/*
 * SmallFloat encoding matching Lucene's SmallFloat.intToByte4() / byte4ToInt().
 * Values 0-23 (NUM_FREE_VALUES) are stored exactly.
 * Values 24+ use a 4-bit mantissa float encoding.
 */

#define NUM_FREE_VALUES 24
#define MANTISSA_BITS   4
#define MANTISSA_MASK   ((1 << MANTISSA_BITS) - 1)  /* 15 */

float LENGTH_TABLE[256];

uint8_t encode_norm(int32_t doc_length) {
    if (doc_length < NUM_FREE_VALUES) return (uint8_t)doc_length;
    int shift = 0;
    int adjusted = doc_length - NUM_FREE_VALUES;
    while (adjusted >= (1 << MANTISSA_BITS)) {
        adjusted >>= 1;
        shift++;
    }
    int encoded = NUM_FREE_VALUES + (shift << MANTISSA_BITS) + adjusted;
    return (uint8_t)(encoded < 255 ? encoded : 255);
}

int32_t decode_norm(uint8_t encoded) {
    if (encoded < NUM_FREE_VALUES) return (int32_t)encoded;
    int bits = encoded - NUM_FREE_VALUES;
    int shift = bits >> MANTISSA_BITS;
    int mantissa = bits & MANTISSA_MASK;
    int decoded = (mantissa << shift) + NUM_FREE_VALUES;
    if (shift > 0) {
        decoded += (1 << (shift - 1));  /* add back the implicit bit */
    }
    return decoded;
}

void init_length_table(void) {
    for (int i = 0; i < 256; i++) {
        LENGTH_TABLE[i] = (float)decode_norm((uint8_t)i);
    }
}
```

- [ ] **Step 4: Add test target to Makefile**

Add to `c-luindex/Makefile` after the existing test targets:

```makefile
test_norms_main: test_norms_main.c norms.c luindex.h
	$(CC) $(CFLAGS) -o $@ test_norms_main.c norms.c alloc_track.c -lm
```

Add `test_norms_main` to the `test` and `clean` targets.

- [ ] **Step 5: Run test to verify**

Run: `cd benchmarks/c-luindex && make test_norms_main && ./test_norms_main`

Expected: Some tests may fail because `decode_norm` needs verification against Lucene's exact `byte4ToInt()`. Adjust decode logic until all pass.

**IMPORTANT:** To get the exact Lucene values, write a one-off Java program that prints `SmallFloat.intToByte4(x)` for key values (0, 1, 23, 24, 25, 39, 40, 41, 42, 100, 1000) and `SmallFloat.byte4ToInt(y)` for y in 0..255. Use those values to fix the test assertions and decode function.

```java
// VerifySmallFloat.java — run once to get exact values
import org.apache.lucene.util.SmallFloat;
public class VerifySmallFloat {
    public static void main(String[] args) {
        System.out.println("=== intToByte4 ===");
        for (int v : new int[]{0,1,23,24,25,39,40,41,42,100,1000,100000}) {
            System.out.printf("encode(%d) = %d%n", v, SmallFloat.intToByte4(v));
        }
        System.out.println("=== byte4ToInt ===");
        for (int i = 0; i < 256; i++) {
            System.out.printf("decode(%d) = %d%n", i, SmallFloat.byte4ToInt(i));
        }
    }
}
```

Run with: `java -cp lib/lucene-core-9.10.0.jar:. VerifySmallFloat`

Update test assertions and `decode_norm()` to match exactly.

- [ ] **Step 6: Commit**

```bash
git add c-luindex/norms.c c-luindex/test_norms_main.c
git commit -m "feat(c-luindex): add SmallFloat norm encoding matching Lucene intToByte4"
```

---

### Task 2: ICU4C Tokenizer for c-luindex

**Files:**
- Modify: `c-luindex/tokenizer.c` (full rewrite)
- Modify: `c-luindex/luindex.h` (remove stop words, update tokenize signature)
- Modify: `c-luindex/test_tokenizer_main.c` (rewrite tests)
- Modify: `c-luindex/Makefile` (add ICU flags)

- [ ] **Step 1: Update Makefile with ICU flags**

Replace the existing compiler flags section in `c-luindex/Makefile`. Add at the top, after `CC ?= gcc`:

```makefile
# ICU4C for UAX#29 tokenization
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
  ICU_PREFIX := $(shell brew --prefix icu4c 2>/dev/null)
  ICU_CFLAGS := $(if $(ICU_PREFIX),-I$(ICU_PREFIX)/include,)
  ICU_LDFLAGS := $(if $(ICU_PREFIX),-L$(ICU_PREFIX)/lib,) -licuuc -licudata -licui18n
else
  ICU_CFLAGS := $(shell pkg-config --cflags icu-uc icu-i18n 2>/dev/null)
  ICU_LDFLAGS := $(shell pkg-config --libs icu-uc icu-i18n 2>/dev/null)
endif

CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic $(ICU_CFLAGS)
```

Add `$(ICU_LDFLAGS)` to all link commands for `luindex` and test targets that use tokenizer.c.

- [ ] **Step 2: Update luindex.h — remove stop words, update token API**

Remove:
- The `STOP_WORDS_COUNT` define (line 51)
- The `STOP_WORDS[]` array (lines 44-49)
- The `is_stop_word()` prototype (line 64)

Keep:
- `TokenList` struct (unchanged)
- `tokenize()` prototype (unchanged signature: `TokenList *tokenize(const char *text)`)
- `token_list_free()` prototype (unchanged)

- [ ] **Step 3: Rewrite tokenizer.c with ICU4C**

Replace the entire contents of `c-luindex/tokenizer.c`:

```c
#include "luindex.h"
#include <unicode/ubrk.h>
#include <unicode/ustring.h>
#include <unicode/uchar.h>
#include <unicode/utypes.h>

#define MAX_TOKEN_LENGTH 255

TokenList *tokenize(const char *text) {
    TokenList *tl = TRACKED_MALLOC(sizeof(TokenList));
    tl->count = 0;
    tl->capacity = 256;
    tl->tokens = TRACKED_MALLOC(tl->capacity * sizeof(char *));

    if (!text || !*text) return tl;

    /* Convert UTF-8 to UTF-16 for ICU */
    int32_t text_len = (int32_t)strlen(text);
    int32_t u16_cap = text_len + 1;  /* UTF-16 never longer than UTF-8 in code units */
    UChar *u16_buf = TRACKED_MALLOC(u16_cap * sizeof(UChar));

    UErrorCode status = U_ZERO_ERROR;
    int32_t u16_len = 0;
    u_strFromUTF8(u16_buf, u16_cap, &u16_len, text, text_len, &status);
    if (U_FAILURE(status) && status != U_BUFFER_OVERFLOW_ERROR) {
        TRACKED_FREE(u16_buf);
        return tl;
    }
    if (status == U_BUFFER_OVERFLOW_ERROR) {
        /* Reallocate with exact size */
        status = U_ZERO_ERROR;
        u16_cap = u16_len + 1;
        u16_buf = TRACKED_REALLOC(u16_buf, u16_cap * sizeof(UChar));
        u_strFromUTF8(u16_buf, u16_cap, &u16_len, text, text_len, &status);
    }

    /* Create word break iterator (locale-independent for reproducibility) */
    UBreakIterator *bi = ubrk_open(UBRK_WORD, "en_US", u16_buf, u16_len, &status);
    if (U_FAILURE(status)) {
        TRACKED_FREE(u16_buf);
        return tl;
    }

    /* Lowercase buffer (reused across tokens) */
    UChar lc_buf[MAX_TOKEN_LENGTH + 1];
    char utf8_buf[MAX_TOKEN_LENGTH * 4 + 1];  /* UTF-8 can be up to 4x UTF-16 */

    int32_t start = ubrk_first(bi);
    int32_t end = ubrk_next(bi);

    while (end != UBRK_DONE) {
        int32_t rule_status = ubrk_getRuleStatus(bi);

        /* Keep WORD_LETTER (200-299) and WORD_NUMBER (100-199), skip WORD_NONE (0-99) */
        if (rule_status >= UBRK_WORD_NUMBER) {
            int32_t token_u16_len = end - start;

            /* Enforce max token length (in UTF-16 code units, like Lucene) */
            if (token_u16_len <= MAX_TOKEN_LENGTH) {
                /* Lowercase the token */
                status = U_ZERO_ERROR;
                int32_t lc_len = u_strToLower(lc_buf, MAX_TOKEN_LENGTH + 1,
                                              u16_buf + start, token_u16_len,
                                              "en_US", &status);
                if (U_SUCCESS(status) && lc_len > 0 && lc_len <= MAX_TOKEN_LENGTH) {
                    /* Convert back to UTF-8 */
                    status = U_ZERO_ERROR;
                    int32_t utf8_len = 0;
                    u_strToUTF8(utf8_buf, sizeof(utf8_buf), &utf8_len,
                                lc_buf, lc_len, &status);

                    if (U_SUCCESS(status) && utf8_len > 0 &&
                        utf8_len <= MAX_TOKEN_LENGTH) {
                        utf8_buf[utf8_len] = '\0';

                        /* Add token to list */
                        if (tl->count >= tl->capacity) {
                            tl->capacity *= 2;
                            tl->tokens = TRACKED_REALLOC(tl->tokens,
                                                         tl->capacity * sizeof(char *));
                        }
                        tl->tokens[tl->count] = TRACKED_STRDUP(utf8_buf);
                        tl->count++;
                        wl_tokens_generated++;
                    }
                }
            }
        }

        start = end;
        end = ubrk_next(bi);
    }

    ubrk_close(bi);
    TRACKED_FREE(u16_buf);
    return tl;
}

void token_list_free(TokenList *tl) {
    if (!tl) return;
    for (int i = 0; i < tl->count; i++) {
        TRACKED_FREE(tl->tokens[i]);
    }
    TRACKED_FREE(tl->tokens);
    TRACKED_FREE(tl);
}
```

- [ ] **Step 4: Rewrite test_tokenizer_main.c**

Replace the entire contents of `c-luindex/test_tokenizer_main.c`:

```c
#include "luindex.h"
#include <stdio.h>
#include <string.h>

static int tests_run = 0;
static int tests_passed = 0;

#define ASSERT(msg, cond) do { \
    tests_run++; \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); } \
    else { tests_passed++; } \
} while(0)

static void assert_tokens(const char *input, const char *expected[], int expected_count) {
    TokenList *tl = tokenize(input);
    char msg[256];
    snprintf(msg, sizeof(msg), "'%s': expected %d tokens, got %d",
             input, expected_count, tl->count);
    ASSERT(msg, tl->count == expected_count);
    for (int i = 0; i < expected_count && i < tl->count; i++) {
        snprintf(msg, sizeof(msg), "'%s' token[%d]: expected '%s', got '%s'",
                 input, i, expected[i], tl->tokens[i]);
        ASSERT(msg, strcmp(tl->tokens[i], expected[i]) == 0);
    }
    token_list_free(tl);
}

int main(void) {
    /* Basic word splitting and lowercasing */
    assert_tokens("Hello World",
                  (const char *[]){"hello", "world"}, 2);

    /* Apostrophe kept within word (UAX#29 MidLetter rule) */
    assert_tokens("don't",
                  (const char *[]){"don't"}, 1);

    /* Numeric tokens kept */
    assert_tokens("3.14",
                  (const char *[]){"3.14"}, 1);

    /* Hyphen splits words */
    assert_tokens("foo-bar",
                  (const char *[]){"foo", "bar"}, 2);

    /* No stop words — "the", "is", "a" should all be kept */
    assert_tokens("the cat is a dog",
                  (const char *[]){"the", "cat", "is", "a", "dog"}, 5);

    /* Empty input */
    assert_tokens("", (const char *[]){}, 0);

    /* Punctuation only */
    assert_tokens("...,,,!!!", (const char *[]){}, 0);

    /* Mixed case preserved after lowering */
    assert_tokens("UPPER lower MiXeD",
                  (const char *[]){"upper", "lower", "mixed"}, 3);

    /* Unicode accented characters */
    assert_tokens("caf\xc3\xa9 na\xc3\xafve",
                  (const char *[]){"caf\xc3\xa9", "na\xc3\xafve"}, 2);

    printf("tokenizer: %d/%d tests passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
```

- [ ] **Step 5: Build and run tokenizer tests**

Run: `cd benchmarks/c-luindex && make test_tokenizer_main && ./test_tokenizer_main`

Expected: All tests pass. If ICU's UAX#29 behavior differs from expectations on specific inputs (e.g., `"3.14"` might be `["3", "14"]` depending on ICU version), adjust test expectations to match what ICU actually produces, then verify that `LuceneTermDumper.java` produces the same tokens for the same input. The goal is C == Java, not C == our assumptions.

- [ ] **Step 6: Commit**

```bash
git add c-luindex/tokenizer.c c-luindex/test_tokenizer_main.c c-luindex/luindex.h c-luindex/Makefile
git commit -m "feat(c-luindex): replace isalpha tokenizer with ICU4C UAX#29, remove stop words"
```

---

### Task 3: Update c-luindex Writer to Output norms.bin

**Files:**
- Modify: `c-luindex/writer.c` (add norms writing)
- Modify: `c-luindex/luindex.c` (track doc token counts, pass to writer)
- Modify: `c-luindex/luindex.h` (update `index_write` signature)
- Modify: `c-luindex/test_writer_main.c` (test norms.bin output)

- [ ] **Step 1: Update index_write signature in luindex.h**

Change the `index_write` prototype from:
```c
int index_write(const InvertedIndex *idx, const char *output_dir, int num_docs);
```
to:
```c
int index_write(const InvertedIndex *idx, const char *output_dir,
                int num_docs, const int *doc_token_counts);
```

- [ ] **Step 2: Update writer.c to write norms.bin**

At the end of `index_write()`, after closing `index.bin`, add norms writing. Add this before the final `return 0`:

```c
    /* Write norms.bin */
    if (doc_token_counts) {
        char norms_path[512];
        snprintf(norms_path, sizeof(norms_path), "%s/norms.bin", output_dir);
        FILE *nf = fopen(norms_path, "wb");
        if (!nf) {
            fprintf(stderr, "Cannot write %s: %s\n", norms_path, strerror(errno));
            return -1;
        }
        uint32_t nd = (uint32_t)num_docs;
        write_u32(nf, nd);
        uint8_t *norm_bytes = malloc(num_docs * sizeof(uint8_t));
        for (int i = 0; i < num_docs; i++) {
            norm_bytes[i] = encode_norm(doc_token_counts[i]);
        }
        fwrite(norm_bytes, 1, num_docs, nf);
        free(norm_bytes);
        fclose(nf);
        printf("Wrote norms: %d docs -> %s\n", num_docs, norms_path);
    }
```

- [ ] **Step 3: Update luindex.c to track doc token counts**

In `main()` of `luindex.c`, add a `doc_token_counts` array. Before the indexing loop (around line 147), allocate it:

```c
int *doc_token_counts = calloc(max_docs, sizeof(int));
```

Where `max_docs` is a reasonable upper bound (e.g., 100000 for DaCapo small). Use dynamic resizing if needed.

Inside the per-document loop, after `tokenize()` returns, record:

```c
if (doc_id >= doc_token_capacity) {
    doc_token_capacity *= 2;
    doc_token_counts = realloc(doc_token_counts, doc_token_capacity * sizeof(int));
    memset(doc_token_counts + doc_token_capacity/2, 0,
           (doc_token_capacity/2) * sizeof(int));
}
doc_token_counts[doc_id] = tokens->count;
```

Update the `index_write()` call to pass `doc_token_counts`:

```c
index_write(idx, output_dir, num_docs, doc_token_counts);
```

Free at the end:

```c
free(doc_token_counts);
```

- [ ] **Step 4: Update test_writer_main.c**

Add a test that verifies `norms.bin` is written correctly:

```c
/* After existing index_write test, add: */

/* Verify norms.bin */
{
    char norms_path[256];
    snprintf(norms_path, sizeof(norms_path), "%s/norms.bin", test_dir);
    FILE *nf = fopen(norms_path, "rb");
    ASSERT("norms.bin exists", nf != NULL);
    if (nf) {
        uint32_t nd;
        fread(&nd, 4, 1, nf);
        ASSERT("norms num_docs == 3", nd == 3);

        uint8_t norms[3];
        fread(norms, 1, 3, nf);
        /* doc 0 had 5 tokens, doc 1 had 3 tokens, doc 2 had 7 tokens */
        ASSERT("norm[0] == encode(5)", norms[0] == encode_norm(5));
        ASSERT("norm[1] == encode(3)", norms[1] == encode_norm(3));
        ASSERT("norm[2] == encode(7)", norms[2] == encode_norm(7));
        fclose(nf);
    }
}
```

Update the `index_write` call in the test to pass `doc_token_counts`:

```c
int doc_token_counts[3] = {5, 3, 7};  /* token counts for test docs */
index_write(idx, test_dir, 3, doc_token_counts);
```

- [ ] **Step 5: Build and run**

Run: `cd benchmarks/c-luindex && make test_writer_main && ./test_writer_main`

Expected: All tests pass, including norms.bin verification.

- [ ] **Step 6: Commit**

```bash
git add c-luindex/writer.c c-luindex/luindex.c c-luindex/luindex.h c-luindex/test_writer_main.c
git commit -m "feat(c-luindex): write norms.bin with SmallFloat-encoded doc lengths"
```

---

### Task 4: Update c-lusearch to Load Norms and Compute sumTotalTermFreq

**Files:**
- Modify: `c-lusearch/lusearch.h` (add norms + sumTotalTermFreq to SearchIndex)
- Create: `c-lusearch/norms.c` (copy from c-luindex)
- Modify: `c-lusearch/index_reader.c` (load norms.bin, compute sumTotalTermFreq)
- Modify: `c-lusearch/Makefile` (add norms.c)
- Modify: `c-lusearch/test_index_reader_main.c` (test norms loading)

- [ ] **Step 1: Copy norms.c to c-lusearch**

```bash
cp benchmarks/c-luindex/norms.c benchmarks/c-lusearch/norms.c
```

Change the `#include` at the top from `"luindex.h"` to `"lusearch.h"`.

- [ ] **Step 2: Update lusearch.h**

Add to the `SearchIndex` struct (replacing `float *doc_lengths` and `float avg_doc_length`):

```c
typedef struct {
    TermEntry *terms;
    uint32_t num_terms;
    uint32_t num_docs;
    uint8_t *norms;           /* SmallFloat-encoded doc lengths (1 byte each) */
    int64_t sum_total_term_freq; /* exact sum of all term frequencies */
    float avg_doc_length;     /* (float)((double)sum_total_term_freq / num_docs) */
} SearchIndex;
```

Add the norm function prototypes (same as luindex.h):

```c
/* ── Norm Encoding (SmallFloat, matches Lucene intToByte4/byte4ToInt) ── */
uint8_t encode_norm(int32_t doc_length);
int32_t decode_norm(uint8_t encoded);
extern float LENGTH_TABLE[256];
void init_length_table(void);
```

- [ ] **Step 3: Update index_reader.c to load norms.bin and compute sumTotalTermFreq**

After loading `index.bin`, add norms loading:

```c
    /* Compute sumTotalTermFreq from posting data (exact, like Lucene) */
    int64_t sum_ttf = 0;
    for (uint32_t t = 0; t < idx->num_terms; t++) {
        for (uint32_t p = 0; p < idx->terms[t].doc_count; p++) {
            sum_ttf += idx->terms[t].postings[p].term_freq;
        }
    }
    idx->sum_total_term_freq = sum_ttf;
    idx->avg_doc_length = (float)((double)sum_ttf / (double)idx->num_docs);

    /* Load norms.bin */
    char norms_path[512];
    snprintf(norms_path, sizeof(norms_path), "%s/norms.bin", index_dir);
    FILE *nf = fopen(norms_path, "rb");
    if (!nf) {
        fprintf(stderr, "Cannot open %s (required for BM25 scoring)\n", norms_path);
        /* Fallback: no norms file, index_free_search will handle NULL */
        idx->norms = NULL;
    } else {
        uint32_t norms_num_docs;
        fread(&norms_num_docs, 4, 1, nf);
        if (norms_num_docs != idx->num_docs) {
            fprintf(stderr, "norms.bin num_docs (%u) != index num_docs (%u)\n",
                    norms_num_docs, idx->num_docs);
            fclose(nf);
            idx->norms = NULL;
        } else {
            idx->norms = TRACKED_MALLOC(idx->num_docs);
            fread(idx->norms, 1, idx->num_docs, nf);
            fclose(nf);
        }
    }

    /* Initialize LENGTH_TABLE for BM25 scoring */
    init_length_table();
```

Remove the old `doc_lengths` computation (the loop that sums term frequencies per doc into a float array) and remove the `doc_lengths` and `avg_doc_length` fields from the old code.

Update `index_free_search()`:
```c
    /* Replace: TRACKED_FREE(idx->doc_lengths); */
    TRACKED_FREE(idx->norms);
```

- [ ] **Step 4: Update test_index_reader_main.c**

Add a test that creates a minimal norms.bin and verifies loading:

```c
/* Create norms.bin for the test index */
{
    char norms_path[256];
    snprintf(norms_path, sizeof(norms_path), "%s/norms.bin", test_dir);
    FILE *nf = fopen(norms_path, "wb");
    uint32_t nd = 3;
    fwrite(&nd, 4, 1, nf);
    /* doc 0: 3 tokens, doc 1: 3 tokens, doc 2: 1 token */
    uint8_t norms[3];
    norms[0] = encode_norm(3);
    norms[1] = encode_norm(3);
    norms[2] = encode_norm(1);
    fwrite(norms, 1, 3, nf);
    fclose(nf);
}

/* Load and verify */
SearchIndex *idx = index_load(test_dir);
ASSERT("norms loaded", idx->norms != NULL);
ASSERT("norm[0] == encode(3)", idx->norms[0] == encode_norm(3));
ASSERT("norm[2] == encode(1)", idx->norms[2] == encode_norm(1));

/* sumTotalTermFreq: doc0 has tf=2+1=3, doc1 has tf=1+2=3, doc2 has tf=1 → total=7 */
ASSERT("sum_total_term_freq == 7", idx->sum_total_term_freq == 7);

/* avgdl = 7.0 / 3.0 = 2.333... */
ASSERT("avg_doc_length close to 2.333",
       fabsf(idx->avg_doc_length - 2.333333f) < 0.001f);
```

- [ ] **Step 5: Update Makefile**

Add `norms.c` to the c-lusearch source file list and add ICU flags:

```makefile
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
  ICU_PREFIX := $(shell brew --prefix icu4c 2>/dev/null)
  ICU_CFLAGS := $(if $(ICU_PREFIX),-I$(ICU_PREFIX)/include,)
  ICU_LDFLAGS := $(if $(ICU_PREFIX),-L$(ICU_PREFIX)/lib,) -licuuc -licudata -licui18n
else
  ICU_CFLAGS := $(shell pkg-config --cflags icu-uc icu-i18n 2>/dev/null)
  ICU_LDFLAGS := $(shell pkg-config --libs icu-uc icu-i18n 2>/dev/null)
endif

CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic $(ICU_CFLAGS)
```

Add `norms.c` to the SRCS and `$(ICU_LDFLAGS)` to link commands.

- [ ] **Step 6: Build and run**

Run: `cd benchmarks/c-lusearch && make test_index_reader_main && ./test_index_reader_main`

Expected: All tests pass including norms loading and sumTotalTermFreq computation.

- [ ] **Step 7: Commit**

```bash
git add c-lusearch/norms.c c-lusearch/lusearch.h c-lusearch/index_reader.c \
        c-lusearch/test_index_reader_main.c c-lusearch/Makefile
git commit -m "feat(c-lusearch): load norms.bin, compute exact sumTotalTermFreq"
```

---

### Task 5: Update c-lusearch BM25 Scoring to Match Lucene

**Files:**
- Modify: `c-lusearch/searcher.c` (Lucene BM25 formula with norm cache)
- Modify: `c-lusearch/test_searcher_main.c` (updated scoring tests)

- [ ] **Step 1: Update test_searcher_main.c with Lucene formula expectations**

Update the BM25 test to use Lucene's exact formula. First compute expected values by hand:

```c
/* Test: Lucene BM25 formula with norm encoding */
/* Setup: tf=2, df=1, N=10, doc has encoded norm for length 100, avgdl=100.0 */
{
    init_length_table();

    uint32_t tf = 2, df = 1, N = 10;
    float avgdl = 100.0f;
    uint8_t norm = encode_norm(100);
    float dl = LENGTH_TABLE[norm];  /* decoded (lossy) doc length */

    /* Lucene formula: */
    float idf = logf(1.0f + ((float)N - (float)df + 0.5f) / ((float)df + 0.5f));
    float weight = idf;  /* boost = 1.0 */
    float k1 = 1.2f, b = 0.75f;
    float normInverse = 1.0f / (k1 * ((1.0f - b) + b * dl / avgdl));
    float expected = weight - weight / (1.0f + (float)tf * normInverse);

    /* Build cache and score using the new API */
    float cache[256];
    build_bm25_cache(cache, avgdl);
    float actual = bm25_score_cached(tf, idf, cache, norm);

    ASSERT("Lucene BM25 score matches",
           fabsf(actual - expected) < 1e-6f);
}
```

- [ ] **Step 2: Rewrite searcher.c with Lucene's BM25 formula**

Replace the BM25 scoring implementation in `searcher.c`:

```c
#include "lusearch.h"
#include <math.h>

#define BM25_K1  1.2f
#define BM25_B   0.75f

/* Build the 256-entry norm cache (called once per search, not per term) */
void build_bm25_cache(float cache[256], float avgdl) {
    for (int i = 0; i < 256; i++) {
        float dl = LENGTH_TABLE[i];
        cache[i] = 1.0f / (BM25_K1 * ((1.0f - BM25_B) + BM25_B * dl / avgdl));
    }
}

/* Compute IDF for a term */
float bm25_idf(uint32_t df, uint32_t num_docs) {
    return logf(1.0f + ((float)num_docs - (float)df + 0.5f) / ((float)df + 0.5f));
}

/* Score a single document using Lucene's rewritten formula */
float bm25_score_cached(uint32_t tf, float weight, const float cache[256],
                        uint8_t norm) {
    float normInverse = cache[norm];
    return weight - weight / (1.0f + (float)tf * normInverse);
}
```

Update `search_term()` to use the new scoring:

```c
TopNCollector *search_term(const SearchIndex *idx, const char *term, int top_n,
                           const float bm25_cache[256]) {
    TopNCollector *col = collector_create(top_n);
    TermEntry *entry = index_lookup(idx, term);
    if (!entry) return col;

    float weight = bm25_idf(entry->doc_count, idx->num_docs);

    for (uint32_t i = 0; i < entry->doc_count; i++) {
        uint32_t doc_id = entry->postings[i].doc_id;
        uint32_t tf = entry->postings[i].term_freq;
        uint8_t norm = idx->norms[doc_id];
        float score = bm25_score_cached(tf, weight, bm25_cache, norm);
        wl_documents_scored++;
        collector_add(col, doc_id, score);
        wl_results_collected++;
    }
    return col;
}
```

- [ ] **Step 3: Update lusearch.h prototypes**

Replace the old `bm25_score` and `search_term` prototypes:

```c
/* Searcher */
TopNCollector *collector_create(int capacity);
void collector_free(TopNCollector *col);
void collector_add(TopNCollector *col, uint32_t doc_id, float score);
void build_bm25_cache(float cache[256], float avgdl);
float bm25_idf(uint32_t df, uint32_t num_docs);
float bm25_score_cached(uint32_t tf, float weight, const float cache[256], uint8_t norm);
TopNCollector *search_term(const SearchIndex *idx, const char *term, int top_n,
                           const float bm25_cache[256]);
```

- [ ] **Step 4: Update lusearch.c search_worker to use cache**

In `search_worker()`, build the BM25 cache once before the query loop:

```c
static void *search_worker(void *arg) {
    ThreadCtx *ctx = (ThreadCtx *)arg;
    /* Build BM25 norm cache once (shared across all queries in this thread) */
    float bm25_cache[256];
    build_bm25_cache(bm25_cache, ctx->index->avg_doc_length);

    /* ... existing query loop ... */
    /* Update search_term calls to pass bm25_cache: */
    TopNCollector *col = search_term(ctx->index, term, ctx->top_n, bm25_cache);
    /* ... rest unchanged ... */
}
```

- [ ] **Step 5: Build and run all tests**

Run: `cd benchmarks/c-lusearch && make test_searcher_main && ./test_searcher_main`

Expected: All tests pass with Lucene's exact BM25 formula.

- [ ] **Step 6: Commit**

```bash
git add c-lusearch/searcher.c c-lusearch/lusearch.h c-lusearch/lusearch.c \
        c-lusearch/test_searcher_main.c
git commit -m "feat(c-lusearch): use Lucene's exact BM25 formula with norm cache"
```

---

### Task 6: ICU Lowercase for Query Terms

**Files:**
- Modify: `c-lusearch/query.c` (lowercase terms with ICU)
- Modify: `c-lusearch/test_query_main.c` (test lowercasing)

- [ ] **Step 1: Update test_query_main.c**

Add a test for query term lowercasing:

```c
/* Test: query terms are lowercased */
{
    /* Create temp query file with mixed-case terms */
    char path[] = "/tmp/c-lusearch-test-lc-XXXXXX";
    int fd = mkstemp(path);
    const char *content = "Masashi\nOPENSTEP\nJeff\nhello\n";
    write(fd, content, strlen(content));
    close(fd);

    QuerySet *qs = query_load_file(path);
    ASSERT("lc: 4 terms loaded", qs->count == 4);
    ASSERT("lc: Masashi -> masashi", strcmp(qs->terms[0], "masashi") == 0);
    ASSERT("lc: OPENSTEP -> openstep", strcmp(qs->terms[1], "openstep") == 0);
    ASSERT("lc: Jeff -> jeff", strcmp(qs->terms[2], "jeff") == 0);
    ASSERT("lc: hello unchanged", strcmp(qs->terms[3], "hello") == 0);
    query_set_free(qs);
    unlink(path);
}
```

- [ ] **Step 2: Update query.c to lowercase terms**

In `query_load_file()`, after reading each line and stripping whitespace, lowercase the term using ICU:

```c
#include <unicode/ustring.h>
#include <unicode/utypes.h>

/* Add this helper at the top of query.c: */
static void icu_lowercase(char *term) {
    int32_t len = (int32_t)strlen(term);
    /* Convert to UTF-16 */
    UChar u16[256];
    UErrorCode status = U_ZERO_ERROR;
    int32_t u16_len = 0;
    u_strFromUTF8(u16, 256, &u16_len, term, len, &status);
    if (U_FAILURE(status)) return;

    /* Lowercase */
    UChar lc[256];
    int32_t lc_len = u_strToLower(lc, 256, u16, u16_len, "en_US", &status);
    if (U_FAILURE(status)) return;

    /* Convert back to UTF-8 */
    int32_t utf8_len = 0;
    u_strToUTF8(term, 256, &utf8_len, lc, lc_len, &status);
    if (U_SUCCESS(status)) {
        term[utf8_len] = '\0';
    }
}
```

Then in `query_load_file()`, after stripping whitespace from each line and before adding to the QuerySet, lowercase the term. Find where the existing code does the equivalent of:

```c
qs->terms[qs->count] = TRACKED_STRDUP(line);
```

And add the lowercase call immediately after:

```c
qs->terms[qs->count] = TRACKED_STRDUP(line);
icu_lowercase(qs->terms[qs->count]);
qs->count++;
```

Note: The term buffer is large enough since lowercasing never increases byte length for ASCII/Latin text in UTF-8.

- [ ] **Step 3: Build and run**

Run: `cd benchmarks/c-lusearch && make test_query_main && ./test_query_main`

Expected: All tests pass including lowercase verification.

- [ ] **Step 4: Commit**

```bash
git add c-lusearch/query.c c-lusearch/test_query_main.c
git commit -m "feat(c-lusearch): lowercase query terms with ICU to match Lucene QueryParser"
```

---

### Task 7: Verify Java Golden References

**Files:**
- Modify: `c-luindex/LuceneTermDumper.java` (verify StandardAnalyzer defaults)
- Modify: `c-lusearch/LuceneSearcher.java` (verify StandardAnalyzer defaults)

- [ ] **Step 1: Audit LuceneTermDumper.java**

Read `c-luindex/LuceneTermDumper.java` and verify:
- Uses `new StandardAnalyzer()` (no-arg, no stop words) — currently correct
- Field type for "contents" is `DOCS_AND_FREQS` (not `DOCS_AND_FREQS_AND_POSITIONS`) — check and fix if needed
- Force merges to single segment — currently correct

If the analyzer is already `new StandardAnalyzer()` with no stop words, no changes needed. If it uses a custom stop word set or `EnglishAnalyzer`, fix it.

- [ ] **Step 2: Audit LuceneSearcher.java**

Read `c-lusearch/LuceneSearcher.java` and verify:
- Uses `new StandardAnalyzer()` for indexing
- Uses `new BM25Similarity(1.2f, 0.75f)` for searching — check if it uses the explicit constructor or default. Both should produce the same result since defaults are k1=1.2, b=0.75.
- Lowercases query terms before lookup
- Output TSV format matches what c-lusearch produces

- [ ] **Step 3: Regenerate golden reference data**

Run `LuceneTermDumper.java` against DaCapo small linedoc data:

```bash
cd benchmarks/c-luindex
java -cp .:lib/* LuceneTermDumper \
    ../dacapo-23.11-MR2-chopin/dat/luindex/wikipedia/enwiki-20071018-pages-articles-100.txt.bz2.linedoc \
    golden/terms.tsv golden/workload_stats.json
```

Run `LuceneSearcher.java` against the same data:

```bash
cd benchmarks/c-lusearch
java -cp .:lib/* LuceneSearcher \
    ../dacapo-23.11-MR2-chopin/dat/luindex/wikipedia/enwiki-20071018-pages-articles-100.txt.bz2.linedoc \
    data/queries 10 golden/search_results.tsv 10 golden/workload_stats.json
```

- [ ] **Step 4: Commit updated golden references**

```bash
git add c-luindex/golden/ c-lusearch/golden/
git commit -m "chore: regenerate golden references with StandardAnalyzer (no stop words)"
```

---

### Task 8: End-to-End Validation

**Files:**
- No new files — run existing pipeline and compare

- [ ] **Step 1: Build everything**

```bash
cd benchmarks/c-luindex && make clean && make
cd benchmarks/c-lusearch && make clean && make
```

- [ ] **Step 2: Run c-luindex on DaCapo small data**

```bash
cd benchmarks/c-luindex
./luindex -s small --output index_out --dump-terms test_outputs/c_terms.tsv
```

- [ ] **Step 3: Compare c-luindex terms against Lucene golden**

```bash
diff <(sort golden/terms.tsv) <(sort test_outputs/c_terms.tsv) > test_outputs/diff_terms.tsv
wc -l test_outputs/diff_terms.tsv
```

Expected: **0 lines** (zero differences). If there are differences, they indicate tokenizer mismatches — investigate each one.

Common issues to check:
- Numeric tokens: does ICU keep `"3.14"` as one token or split it?
- Apostrophes: `"don't"` vs `"don"` + `"t"`
- Hyphens: consistent splitting behavior
- Unicode normalization differences

- [ ] **Step 4: Run c-lusearch on the index**

```bash
cd benchmarks/c-lusearch
./lusearch -s small --index ../c-luindex/index_out --queries data/queries \
    --output test_outputs --workload-stats test_outputs/c_workload.json
```

Combine output into comparable format:

```bash
# Extract (term, rank, doc_id, score) from c-lusearch output
python3 -c "
import os, re
with open('test_outputs/c_search_results.tsv', 'w') as out:
    out.write('query_file\tterm\trank\tdoc_id\tscore\n')
    for f in sorted(os.listdir('test_outputs')):
        if not f.startswith('lusearch.out'): continue
        with open(f'test_outputs/{f}') as fin:
            for line in fin:
                line = line.rstrip()
                if '\t' in line and not line.startswith(' '):
                    parts = line.split('\t')
                    term, count = parts[0], int(parts[1])
                    if count == 0:
                        out.write(f'{f}\t{term}\t0\t\t\n')
                elif line.startswith('  '):
                    parts = line.strip().split('\t')
                    rank, doc_id, score = parts[0], parts[1], parts[2]
                    out.write(f'{f}\t{term}\t{rank}\t{doc_id}\t{score}\n')
"
```

- [ ] **Step 5: Compare c-lusearch results against Lucene golden**

```bash
diff golden/search_results.tsv test_outputs/c_search_results.tsv > test_outputs/diff_search.tsv
wc -l test_outputs/diff_search.tsv
```

Expected: **0 lines** (or near-zero with only float rounding differences in score column).

If there are rank/doc_id differences, investigate:
1. Check if the term exists in both indexes (term-list parity)
2. Check if BM25 scores differ (norm encoding issue)
3. Check tie-breaking (Lucene breaks ties by lower doc_id)

- [ ] **Step 6: Add tie-breaking to collector if needed**

If comparison reveals tie-breaking differences, update `collector_add()` in `searcher.c` to match Lucene's rule: when scores are equal, **lower doc_id wins** (stays in heap):

```c
void collector_add(TopNCollector *col, uint32_t doc_id, float score) {
    if (col->count < col->capacity) {
        col->hits[col->count].doc_id = doc_id;
        col->hits[col->count].score = score;
        heap_sift_up(col->hits, col->count);
        col->count++;
    } else if (score > col->hits[0].score ||
               (score == col->hits[0].score && doc_id < col->hits[0].doc_id)) {
        col->hits[0].doc_id = doc_id;
        col->hits[0].score = score;
        heap_sift_down(col->hits, col->count, 0);
    }
}
```

Also update `heap_sift_up` and `heap_sift_down` comparators to use the same tie-breaking rule.

- [ ] **Step 7: Commit**

```bash
git add -A
git commit -m "feat: end-to-end validation of c-luindex + c-lusearch against Lucene 9.10.0"
```

---

### Task 9: Update install_deps.sh

**Files:**
- Modify: `install_deps.sh`

- [ ] **Step 1: Add --icu flag**

Add ICU4C installation support:

```bash
install_icu() {
    echo "Installing ICU4C..."
    if [[ "$OSTYPE" == "darwin"* ]]; then
        brew install icu4c
        echo "ICU4C installed (keg-only). Use: brew --prefix icu4c"
    else
        sudo apt-get install -y libicu-dev
    fi
}

check_icu() {
    if [[ "$OSTYPE" == "darwin"* ]]; then
        if brew --prefix icu4c &>/dev/null; then
            echo "  ICU4C: $(brew --prefix icu4c)"
        else
            echo "  ICU4C: NOT INSTALLED (brew install icu4c)"
        fi
    else
        if pkg-config --exists icu-uc 2>/dev/null; then
            echo "  ICU4C: $(pkg-config --modversion icu-uc)"
        else
            echo "  ICU4C: NOT INSTALLED (apt install libicu-dev)"
        fi
    fi
}
```

Add `--icu)` case to the argument parser and include `check_icu` in the `--check` output. Add `install_icu` to `--all`.

- [ ] **Step 2: Commit**

```bash
git add install_deps.sh
git commit -m "chore: add --icu flag to install_deps.sh for ICU4C dependency"
```

---

### Task 10: Final Cleanup and Full Test Suite

**Files:**
- All test files
- Both Makefiles

- [ ] **Step 1: Run full c-luindex test suite**

```bash
cd benchmarks/c-luindex && make test
```

Expected: All tests pass (test_input_main, test_tokenizer_main, test_index_main, test_writer_main, test_norms_main).

- [ ] **Step 2: Run full c-lusearch test suite**

```bash
cd benchmarks/c-lusearch && make test
```

Expected: All tests pass (test_query_main, test_index_reader_main, test_searcher_main).

- [ ] **Step 3: Run end-to-end pipeline with DaCapo small**

```bash
cd benchmarks/c-luindex
./luindex -s small --output ../c-lusearch/data/index --dump-terms golden/c_terms.tsv

cd ../c-lusearch
./lusearch -s small --output scratch
```

Verify clean execution with no crashes and expected output file counts.

- [ ] **Step 4: Run benchmark comparison (C vs Java)**

```bash
cd benchmarks/c-luindex && bash benchmark.sh
cd benchmarks/c-lusearch && bash benchmark.sh
```

Verify timing and allocation data are reasonable.

- [ ] **Step 5: Final commit**

```bash
git add -A
git commit -m "chore: complete Lucene 9.10.0 exact-match rebuild of c-luindex + c-lusearch"
```
