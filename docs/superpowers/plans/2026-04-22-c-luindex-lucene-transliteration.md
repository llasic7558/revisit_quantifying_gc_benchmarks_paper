# c-luindex Lucene Transliteration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace `c-luindex/tokenizer.c` with a line-for-line C transliteration of Lucene 9.7.0's `StandardAnalyzer` tokenization stack (scanner, filter, attribute objects), proven byte-identical to Java Lucene by diff test.

**Architecture:** Transliterate the JFlex-generated `StandardTokenizerImpl.java` and its wrappers preserving state tables, control flow, and allocation shape. Stream tokens through a C `TokenStream` vtable with shared-by-pointer attribute objects mutated in place — no per-token heap activity. Consumer (`index.c`) pulls tokens via `increment_token()` instead of receiving a materialized `TokenList`.

**Tech Stack:** C11, ICU4C (for `u_tolower` only; not word-break), Lucene 9.7.0 source (for reference), existing `alloc_track` macros, GNU Make.

**Spec:** `docs/superpowers/specs/2026-04-22-c-luindex-lucene-transliteration-design.md`

---

## File Structure

### Files created

**Tokenization stack (new):**
- `c-luindex/lucene_chars.{h,c}` — UTF-8 ↔ UTF-16 conversion, code-point helpers
- `c-luindex/char_term_attr.{h,c}` — `CharTermAttributeImpl` port
- `c-luindex/offset_attr.{h,c}` — `OffsetAttributeImpl` port
- `c-luindex/type_attr.{h,c}` — `TypeAttributeImpl` port
- `c-luindex/posinc_attr.{h,c}` — `PositionIncrementAttributeImpl` port
- `c-luindex/token_stream.{h,c}` — `TokenStream` vtable struct + base helpers
- `c-luindex/std_tokenizer_impl.{h,c}` — `StandardTokenizerImpl` port (JFlex tables + state machine)
- `c-luindex/std_tokenizer.{h,c}` — `StandardTokenizer` wrapper (owns attributes)
- `c-luindex/lowercase_filter.{h,c}` — `LowerCaseFilter` port
- `c-luindex/std_analyzer.{h,c}` — `StandardAnalyzer` factory

**Tests (new):**
- `c-luindex/test_char_term_attr_main.c`
- `c-luindex/test_token_stream_main.c`
- `c-luindex/test_std_tokenizer_impl_main.c`
- `c-luindex/test_tokenstream_dump_main.c`
- `c-luindex/test_tokenstream_equivalence.py`
- `c-luindex/LuceneTokenStreamDumper.java`
- `c-luindex/data/tokenizer_unit_corpus.txt` (hand-crafted UTF-8)

**Upstream reference (vendored, read-only):**
- `c-luindex/vendor/lucene-9.7.0/` — Lucene source tree, checked out at tag `releases/lucene/9.7.0`

### Files modified

- `c-luindex/luindex.h` — add forward declarations for new types
- `c-luindex/luindex.c` — replace `tokenize()` call site with `TokenStream` consumption
- `c-luindex/index.c` — `index_add_document` consumes `TokenStream`, not `TokenList`
- `c-luindex/Makefile` — new sources + new tests; drop `tokenizer.c`
- `c-luindex/CMakeLists.txt` — same
- `c-luindex/test_luindex_equivalence.py` — update allocation-profile baselines
- `c-luindex/VALIDATION.md` — full rewrite after M7
- `docs/benchmark-fidelity-scorecard.md` — luindex row update
- `C_BENCHMARKS.md` — luindex description update

### Files deleted

- `c-luindex/tokenizer.c`
- `c-luindex/test_tokenizer_main.c`

---

## Milestone 1 — TokenStream + Attribute Scaffolding

Ports the `AttributeSource` plumbing minus reflection. No scanner yet; a stub `TokenStream` exercises vtable dispatch.

### Task 1: Set up Lucene 9.7.0 reference source tree

**Files:**
- Create: `c-luindex/vendor/lucene-9.7.0/` (git-ignored)
- Modify: `c-luindex/.gitignore`

- [ ] **Step 1: Clone Lucene at the 9.7.0 tag into a vendor directory**

```bash
cd benchmarks/c-luindex
mkdir -p vendor
git clone --depth 1 --branch releases/lucene/9.7.0 \
    https://github.com/apache/lucene.git vendor/lucene-9.7.0
```

- [ ] **Step 2: Verify the source files we need exist**

Run:
```bash
ls benchmarks/c-luindex/vendor/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/analysis/standard/
ls benchmarks/c-luindex/vendor/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/analysis/tokenattributes/
ls benchmarks/c-luindex/vendor/lucene-9.7.0/lucene/analysis/common/src/java/org/apache/lucene/analysis/core/
```

Expected files present:
- `lucene/core/.../standard/StandardTokenizer.java`
- `lucene/core/.../standard/StandardTokenizerImpl.java`
- `lucene/core/.../standard/StandardTokenizerImpl.jflex`
- `lucene/core/.../standard/StandardAnalyzer.java`
- `lucene/core/.../tokenattributes/CharTermAttributeImpl.java`
- `lucene/core/.../tokenattributes/OffsetAttributeImpl.java`
- `lucene/core/.../tokenattributes/PackedTokenAttributeImpl.java`
- `lucene/core/.../tokenattributes/TypeAttributeImpl.java`
- `lucene/core/.../tokenattributes/PositionIncrementAttributeImpl.java`
- `lucene/analysis/common/.../core/LowerCaseFilter.java`  (note: lives in the **analysis-common** module at 9.7.0, not `lucene/core/`)

- [ ] **Step 3: Add vendor directory to gitignore**

Edit `c-luindex/.gitignore`, append:

```
vendor/
```

- [ ] **Step 4: Commit**

```bash
git add c-luindex/.gitignore
git commit -m "chore(c-luindex): ignore vendored Lucene source tree"
```

### Task 2: Implement `lucene_chars.{h,c}` — UTF-8 ↔ UTF-16 helpers

**Files:**
- Create: `c-luindex/lucene_chars.h`
- Create: `c-luindex/lucene_chars.c`
- Create: `c-luindex/test_lucene_chars_main.c`

- [ ] **Step 1: Write the failing test**

Create `c-luindex/test_lucene_chars_main.c`:

```c
#include "lucene_chars.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

static void test_ascii_roundtrip(void) {
    const char *s = "Hello, World!";
    char16_t u16[64];
    int32_t n = lc_utf8_to_utf16(s, (int32_t)strlen(s), u16, 64);
    assert(n == 13);
    char back[64];
    int32_t m = lc_utf16_to_utf8(u16, n, back, sizeof back);
    assert(m == 13);
    back[m] = 0;
    assert(strcmp(back, s) == 0);
}

static void test_bmp_roundtrip(void) {
    /* "café" — 'é' is U+00E9, 2 UTF-8 bytes, 1 UTF-16 code unit */
    const char *s = "caf\xc3\xa9";
    char16_t u16[16];
    int32_t n = lc_utf8_to_utf16(s, 5, u16, 16);
    assert(n == 4);
    assert(u16[3] == 0x00E9);
}

static void test_supplementary_roundtrip(void) {
    /* U+1F600 (grinning face) — 4 UTF-8 bytes, 2 UTF-16 code units (surrogate pair) */
    const char *s = "\xf0\x9f\x98\x80";
    char16_t u16[4];
    int32_t n = lc_utf8_to_utf16(s, 4, u16, 4);
    assert(n == 2);
    assert(u16[0] == 0xD83D);
    assert(u16[1] == 0xDE00);
}

int main(void) {
    test_ascii_roundtrip();
    test_bmp_roundtrip();
    test_supplementary_roundtrip();
    printf("test_lucene_chars: PASS\n");
    return 0;
}
```

- [ ] **Step 2: Implement `lucene_chars.h`**

```c
#ifndef LUCENE_CHARS_H
#define LUCENE_CHARS_H

#include <stdint.h>
#include <uchar.h>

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
```

- [ ] **Step 3: Implement `lucene_chars.c`**

```c
#include "lucene_chars.h"

int32_t lc_utf8_to_utf16(const char *utf8, int32_t utf8_len,
                         char16_t *out, int32_t out_cap) {
    int32_t i = 0, o = 0;
    while (i < utf8_len) {
        uint8_t b0 = (uint8_t)utf8[i];
        int32_t cp;
        int32_t adv;
        if (b0 < 0x80) { cp = b0; adv = 1; }
        else if ((b0 & 0xE0) == 0xC0 && i + 1 < utf8_len) {
            cp = ((b0 & 0x1F) << 6) | (utf8[i+1] & 0x3F);
            adv = 2;
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < utf8_len) {
            cp = ((b0 & 0x0F) << 12) | ((utf8[i+1] & 0x3F) << 6) | (utf8[i+2] & 0x3F);
            adv = 3;
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < utf8_len) {
            cp = ((b0 & 0x07) << 18) | ((utf8[i+1] & 0x3F) << 12) |
                 ((utf8[i+2] & 0x3F) << 6) | (utf8[i+3] & 0x3F);
            adv = 4;
        } else { cp = 0xFFFD; adv = 1; }

        if (cp < 0x10000) {
            if (o >= out_cap) return o;
            out[o++] = (char16_t)cp;
        } else {
            if (o + 1 >= out_cap) return o;
            cp -= 0x10000;
            out[o++] = (char16_t)(0xD800 | (cp >> 10));
            out[o++] = (char16_t)(0xDC00 | (cp & 0x3FF));
        }
        i += adv;
    }
    return o;
}

int32_t lc_utf16_to_utf8(const char16_t *utf16, int32_t utf16_len,
                         char *out, int32_t out_cap) {
    int32_t i = 0, o = 0;
    while (i < utf16_len) {
        uint32_t u = utf16[i++];
        if (u >= 0xD800 && u <= 0xDBFF && i < utf16_len) {
            uint32_t low = utf16[i++];
            u = 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00);
        }
        if (u < 0x80) {
            if (o + 1 > out_cap) return o;
            out[o++] = (char)u;
        } else if (u < 0x800) {
            if (o + 2 > out_cap) return o;
            out[o++] = (char)(0xC0 | (u >> 6));
            out[o++] = (char)(0x80 | (u & 0x3F));
        } else if (u < 0x10000) {
            if (o + 3 > out_cap) return o;
            out[o++] = (char)(0xE0 | (u >> 12));
            out[o++] = (char)(0x80 | ((u >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (u & 0x3F));
        } else {
            if (o + 4 > out_cap) return o;
            out[o++] = (char)(0xF0 | (u >> 18));
            out[o++] = (char)(0x80 | ((u >> 12) & 0x3F));
            out[o++] = (char)(0x80 | ((u >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (u & 0x3F));
        }
    }
    return o;
}

int32_t lc_codepoint_at(const char16_t *buf, int32_t i, int32_t limit) {
    uint32_t high = buf[i];
    if (high >= 0xD800 && high <= 0xDBFF && i + 1 < limit) {
        uint32_t low = buf[i + 1];
        if (low >= 0xDC00 && low <= 0xDFFF) {
            return (int32_t)(0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00));
        }
    }
    return (int32_t)high;
}

int32_t lc_code_point_to_chars(int32_t cp, char16_t *buf, int32_t i) {
    if (cp < 0x10000) {
        buf[i] = (char16_t)cp;
        return 1;
    }
    cp -= 0x10000;
    buf[i]     = (char16_t)(0xD800 | (cp >> 10));
    buf[i + 1] = (char16_t)(0xDC00 | (cp & 0x3FF));
    return 2;
}
```

- [ ] **Step 4: Add test target to Makefile**

Edit `c-luindex/Makefile`. In the `TESTS = …` line, append `test_lucene_chars_main`. After the other per-test rules add:

```make
test_lucene_chars_main: test_lucene_chars_main.c lucene_chars.c lucene_chars.h
	$(CC) $(CFLAGS) -o $@ test_lucene_chars_main.c lucene_chars.c
```

- [ ] **Step 5: Run test — expect PASS**

```bash
cd benchmarks/c-luindex && make test_lucene_chars_main && ./test_lucene_chars_main
```

Expected: `test_lucene_chars: PASS`.

- [ ] **Step 6: Commit**

```bash
git add c-luindex/lucene_chars.h c-luindex/lucene_chars.c c-luindex/test_lucene_chars_main.c c-luindex/Makefile
git commit -m "feat(c-luindex): add UTF-8/UTF-16 conversion helpers"
```

### Task 3: Implement `CharTermAttribute`

Matches `CharTermAttributeImpl.java`: a growable `char[]` buffer (we use `uint16_t[]`) with `append`, `copyBuffer`, `resizeBuffer`, `setLength`, `setEmpty`. Grow uses `ArrayUtil.oversize(minSize, 2)` = `(((minSize + minSize/8) + 3) & ~3)` clamped to ≥ 3 extra.

**Files:**
- Create: `c-luindex/char_term_attr.h`
- Create: `c-luindex/char_term_attr.c`
- Create: `c-luindex/test_char_term_attr_main.c`

- [ ] **Step 1: Write the failing test**

Create `c-luindex/test_char_term_attr_main.c`:

```c
#include "char_term_attr.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_init(void) {
    CharTermAttribute *a = cta_new();
    assert(a != NULL);
    assert(cta_length(a) == 0);
    assert(cta_buffer(a) != NULL);
    assert(cta_capacity(a) >= 10);
    cta_free(a);
}

static void test_copy_buffer(void) {
    CharTermAttribute *a = cta_new();
    char16_t src[] = { 'h', 'i', 0x00E9 };   /* "hié" */
    cta_copy_buffer(a, src, 0, 3);
    assert(cta_length(a) == 3);
    assert(cta_buffer(a)[0] == 'h');
    assert(cta_buffer(a)[2] == 0x00E9);
    cta_free(a);
}

static void test_grow(void) {
    CharTermAttribute *a = cta_new();
    int32_t prev = cta_capacity(a);
    cta_resize_buffer(a, 1000);
    assert(cta_capacity(a) >= 1000);
    assert(cta_capacity(a) > prev);
    assert((cta_capacity(a) & 3) == 0);  /* 4-byte aligned per ArrayUtil.oversize */
    cta_free(a);
}

static void test_set_empty(void) {
    CharTermAttribute *a = cta_new();
    uint16_t src[] = { 'x' };
    cta_copy_buffer(a, src, 0, 1);
    cta_set_empty(a);
    assert(cta_length(a) == 0);
    cta_free(a);
}

static void test_utf8_out(void) {
    CharTermAttribute *a = cta_new();
    char16_t src[] = { 0xD83D, 0xDE00 };  /* U+1F600 */
    cta_copy_buffer(a, src, 0, 2);
    char out[8];
    int32_t n = cta_to_utf8(a, out, sizeof out);
    assert(n == 4);
    assert((uint8_t)out[0] == 0xF0);
    cta_free(a);
}

int main(void) {
    test_init();
    test_copy_buffer();
    test_grow();
    test_set_empty();
    test_utf8_out();
    printf("test_char_term_attr: PASS\n");
    return 0;
}
```

- [ ] **Step 2: Implement `char_term_attr.h`**

```c
#ifndef CHAR_TERM_ATTR_H
#define CHAR_TERM_ATTR_H

#include <stdint.h>
#include <uchar.h>
#include "luindex.h"  /* for TRACKED_MALLOC etc. */

typedef struct CharTermAttribute {
    char16_t *buffer;
    int32_t   length;
    int32_t   capacity;
} CharTermAttribute;

CharTermAttribute *cta_new(void);
void               cta_free(CharTermAttribute *a);

char16_t *cta_buffer(CharTermAttribute *a);
int32_t   cta_length(const CharTermAttribute *a);
int32_t   cta_capacity(const CharTermAttribute *a);

void      cta_set_length(CharTermAttribute *a, int32_t len);
void      cta_set_empty(CharTermAttribute *a);
void      cta_copy_buffer(CharTermAttribute *a, const char16_t *src, int32_t off, int32_t len);
void      cta_resize_buffer(CharTermAttribute *a, int32_t new_size);

int32_t   cta_to_utf8(const CharTermAttribute *a, char *out, int32_t out_cap);

#endif
```

- [ ] **Step 3: Implement `char_term_attr.c`**

```c
#include "char_term_attr.h"
#include "lucene_chars.h"
#include <string.h>

#define MIN_BUFFER_SIZE 10  /* matches CharTermAttributeImpl */

/* Java ArrayUtil.oversize(minTargetSize, bytesPerElement=2):
 *   extra = max(minTargetSize/8, 3)
 *   newSize = minTargetSize + extra
 *   round up to multiple of 4 bytes / 2 chars
 */
static int32_t oversize_chars(int32_t min_size) {
    if (min_size < 0) min_size = 0;
    int32_t extra = min_size >> 3;
    if (extra < 3) extra = 3;
    int32_t new_size = min_size + extra;
    return (new_size + 3) & ~3;
}

CharTermAttribute *cta_new(void) {
    CharTermAttribute *a = TRACKED_MALLOC(sizeof *a);
    a->capacity = MIN_BUFFER_SIZE;
    a->length = 0;
    a->buffer = TRACKED_MALLOC((size_t)a->capacity * sizeof(char16_t));
    return a;
}

void cta_free(CharTermAttribute *a) {
    if (!a) return;
    TRACKED_FREE(a->buffer);
    TRACKED_FREE(a);
}

char16_t *cta_buffer(CharTermAttribute *a) { return a->buffer; }
int32_t   cta_length(const CharTermAttribute *a) { return a->length; }
int32_t   cta_capacity(const CharTermAttribute *a) { return a->capacity; }

void cta_set_length(CharTermAttribute *a, int32_t len) { a->length = len; }
void cta_set_empty(CharTermAttribute *a) { a->length = 0; }

void cta_resize_buffer(CharTermAttribute *a, int32_t new_size) {
    if (a->capacity >= new_size) return;
    int32_t target = oversize_chars(new_size);
    a->buffer = TRACKED_REALLOC(a->buffer, (size_t)target * sizeof(char16_t));
    a->capacity = target;
}

void cta_copy_buffer(CharTermAttribute *a, const char16_t *src, int32_t off, int32_t len) {
    cta_resize_buffer(a, len);
    memcpy(a->buffer, src + off, (size_t)len * sizeof(char16_t));
    a->length = len;
}

int32_t cta_to_utf8(const CharTermAttribute *a, char *out, int32_t out_cap) {
    return lc_utf16_to_utf8(a->buffer, a->length, out, out_cap);
}
```

- [ ] **Step 4: Add to Makefile**

Edit `c-luindex/Makefile`. Append to `TESTS`: `test_char_term_attr_main`. Add:

```make
test_char_term_attr_main: test_char_term_attr_main.c char_term_attr.c lucene_chars.c alloc_track.c luindex.h
	$(CC) $(CFLAGS) -o $@ test_char_term_attr_main.c char_term_attr.c lucene_chars.c alloc_track.c
```

- [ ] **Step 5: Run test — expect PASS**

```bash
cd benchmarks/c-luindex && make test_char_term_attr_main && ./test_char_term_attr_main
```

Expected: `test_char_term_attr: PASS`.

- [ ] **Step 6: Commit**

```bash
git add c-luindex/char_term_attr.h c-luindex/char_term_attr.c c-luindex/test_char_term_attr_main.c c-luindex/Makefile
git commit -m "feat(c-luindex): port CharTermAttribute with oversize() growth"
```

### Task 4: Implement `OffsetAttribute`, `TypeAttribute`, `PosIncAttribute`

Small structs — one struct, a setter, a getter, a default. Grouped into one task because each is <30 lines.

**Files:**
- Create: `c-luindex/offset_attr.h`, `offset_attr.c`
- Create: `c-luindex/type_attr.h`, `type_attr.c`
- Create: `c-luindex/posinc_attr.h`, `posinc_attr.c`

- [ ] **Step 1: Write `offset_attr.{h,c}`**

`offset_attr.h`:

```c
#ifndef OFFSET_ATTR_H
#define OFFSET_ATTR_H

#include <stdint.h>

typedef struct OffsetAttribute {
    int32_t start_offset;
    int32_t end_offset;
} OffsetAttribute;

OffsetAttribute *oa_new(void);
void             oa_free(OffsetAttribute *a);
void             oa_set_offset(OffsetAttribute *a, int32_t start, int32_t end);
int32_t          oa_start(const OffsetAttribute *a);
int32_t          oa_end(const OffsetAttribute *a);

#endif
```

`offset_attr.c`:

```c
#include "offset_attr.h"
#include "luindex.h"

OffsetAttribute *oa_new(void) {
    OffsetAttribute *a = TRACKED_MALLOC(sizeof *a);
    a->start_offset = 0;
    a->end_offset = 0;
    return a;
}
void oa_free(OffsetAttribute *a) { TRACKED_FREE(a); }
void oa_set_offset(OffsetAttribute *a, int32_t s, int32_t e) {
    a->start_offset = s; a->end_offset = e;
}
int32_t oa_start(const OffsetAttribute *a) { return a->start_offset; }
int32_t oa_end(const OffsetAttribute *a) { return a->end_offset; }
```

- [ ] **Step 2: Write `type_attr.{h,c}`**

`type_attr.h`:

```c
#ifndef TYPE_ATTR_H
#define TYPE_ATTR_H

/* Default: "word" (TypeAttribute.DEFAULT_TYPE in Lucene). */
typedef struct TypeAttribute {
    const char *type;   /* not owned — points to an interned C literal */
} TypeAttribute;

TypeAttribute *ta_new(void);
void           ta_free(TypeAttribute *a);
void           ta_set_type(TypeAttribute *a, const char *type);
const char    *ta_type(const TypeAttribute *a);

#endif
```

`type_attr.c`:

```c
#include "type_attr.h"
#include "luindex.h"

TypeAttribute *ta_new(void) {
    TypeAttribute *a = TRACKED_MALLOC(sizeof *a);
    a->type = "word";
    return a;
}
void ta_free(TypeAttribute *a) { TRACKED_FREE(a); }
void ta_set_type(TypeAttribute *a, const char *t) { a->type = t; }
const char *ta_type(const TypeAttribute *a) { return a->type; }
```

- [ ] **Step 3: Write `posinc_attr.{h,c}`**

`posinc_attr.h`:

```c
#ifndef POSINC_ATTR_H
#define POSINC_ATTR_H

#include <stdint.h>

typedef struct PosIncAttribute {
    int32_t position_increment;  /* default 1 */
} PosIncAttribute;

PosIncAttribute *pia_new(void);
void             pia_free(PosIncAttribute *a);
void             pia_set(PosIncAttribute *a, int32_t n);
int32_t          pia_get(const PosIncAttribute *a);

#endif
```

`posinc_attr.c`:

```c
#include "posinc_attr.h"
#include "luindex.h"

PosIncAttribute *pia_new(void) {
    PosIncAttribute *a = TRACKED_MALLOC(sizeof *a);
    a->position_increment = 1;
    return a;
}
void pia_free(PosIncAttribute *a) { TRACKED_FREE(a); }
void pia_set(PosIncAttribute *a, int32_t n) { a->position_increment = n; }
int32_t pia_get(const PosIncAttribute *a) { return a->position_increment; }
```

- [ ] **Step 4: Smoke test by compiling**

```bash
cd benchmarks/c-luindex
gcc -std=c11 -c offset_attr.c
gcc -std=c11 -c type_attr.c
gcc -std=c11 -c posinc_attr.c
```

Expected: clean compile (some `-Wunused-parameter` OK because these files are headers+impl pairs; add `-Wall -Wextra` to match Makefile to catch real issues).

```bash
gcc -std=c11 -Wall -Wextra -c offset_attr.c type_attr.c posinc_attr.c
```

Expected: no warnings.

- [ ] **Step 5: Commit**

```bash
git add c-luindex/offset_attr.h c-luindex/offset_attr.c \
        c-luindex/type_attr.h c-luindex/type_attr.c \
        c-luindex/posinc_attr.h c-luindex/posinc_attr.c
git commit -m "feat(c-luindex): port OffsetAttribute, TypeAttribute, PosIncAttribute"
```

### Task 5: Implement `TokenStream` vtable + stub tokenizer to exercise dispatch

**Files:**
- Create: `c-luindex/token_stream.h`
- Create: `c-luindex/token_stream.c`
- Create: `c-luindex/test_token_stream_main.c`

- [ ] **Step 1: Write the failing test**

`test_token_stream_main.c`:

```c
/* Stub TokenStream emits two tokens ("hi", "there") then EOS.
   Verifies vtable dispatch and attribute sharing. */
#include "token_stream.h"
#include "char_term_attr.h"
#include "offset_attr.h"
#include "type_attr.h"
#include "posinc_attr.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

typedef struct StubTokenizer {
    TokenStream base;
    int step;
} StubTokenizer;

static bool stub_increment(TokenStream *ts) {
    StubTokenizer *s = (StubTokenizer *)ts;
    cta_set_empty(ts->term_attr);
    if (s->step == 0) {
        char16_t buf[] = { 'h', 'i' };
        cta_copy_buffer(ts->term_attr, buf, 0, 2);
        oa_set_offset(ts->offset_attr, 0, 2);
        s->step++;
        return true;
    } else if (s->step == 1) {
        char16_t buf[] = { 't', 'h', 'e', 'r', 'e' };
        cta_copy_buffer(ts->term_attr, buf, 0, 5);
        oa_set_offset(ts->offset_attr, 3, 8);
        s->step++;
        return true;
    }
    return false;
}
static void stub_reset(TokenStream *ts) { ((StubTokenizer *)ts)->step = 0; }
static void stub_end(TokenStream *ts)   { (void)ts; }
static void stub_close(TokenStream *ts) { (void)ts; }

int main(void) {
    StubTokenizer s;
    ts_init(&s.base);
    s.base.increment_token = stub_increment;
    s.base.reset = stub_reset;
    s.base.end = stub_end;
    s.base.close = stub_close;
    s.step = 0;

    s.base.reset(&s.base);
    assert(s.base.increment_token(&s.base));
    assert(cta_length(s.base.term_attr) == 2);
    assert(s.base.increment_token(&s.base));
    assert(cta_length(s.base.term_attr) == 5);
    assert(!s.base.increment_token(&s.base));

    ts_deinit(&s.base);
    printf("test_token_stream: PASS\n");
    return 0;
}
```

- [ ] **Step 2: Implement `token_stream.h`**

```c
#ifndef TOKEN_STREAM_H
#define TOKEN_STREAM_H

#include <stdbool.h>

struct CharTermAttribute;
struct OffsetAttribute;
struct TypeAttribute;
struct PosIncAttribute;

typedef struct TokenStream {
    bool (*increment_token)(struct TokenStream *);
    void (*reset)(struct TokenStream *);
    void (*end)(struct TokenStream *);
    void (*close)(struct TokenStream *);

    struct CharTermAttribute *term_attr;
    struct OffsetAttribute   *offset_attr;
    struct TypeAttribute     *type_attr;
    struct PosIncAttribute   *posinc_attr;

    /* Ownership: true = this TokenStream allocated the attributes and must
       free them. false = they were received from an upstream TokenStream. */
    bool owns_attrs;
} TokenStream;

/* Default-initialises vtable slots to NULL and allocates all four
   attributes. Caller sets the function pointers. */
void ts_init(TokenStream *ts);

/* Frees attributes iff owns_attrs. Safe to call when partially initialised. */
void ts_deinit(TokenStream *ts);

#endif
```

- [ ] **Step 3: Implement `token_stream.c`**

```c
#include "token_stream.h"
#include "char_term_attr.h"
#include "offset_attr.h"
#include "type_attr.h"
#include "posinc_attr.h"
#include <stddef.h>

void ts_init(TokenStream *ts) {
    ts->increment_token = NULL;
    ts->reset = NULL;
    ts->end = NULL;
    ts->close = NULL;
    ts->term_attr   = cta_new();
    ts->offset_attr = oa_new();
    ts->type_attr   = ta_new();
    ts->posinc_attr = pia_new();
    ts->owns_attrs  = true;
}

void ts_deinit(TokenStream *ts) {
    if (ts->owns_attrs) {
        cta_free(ts->term_attr);
        oa_free(ts->offset_attr);
        ta_free(ts->type_attr);
        pia_free(ts->posinc_attr);
    }
    ts->term_attr = NULL;
    ts->offset_attr = NULL;
    ts->type_attr = NULL;
    ts->posinc_attr = NULL;
}
```

- [ ] **Step 4: Makefile entry**

Append `test_token_stream_main` to `TESTS`. Add:

```make
test_token_stream_main: test_token_stream_main.c token_stream.c char_term_attr.c lucene_chars.c offset_attr.c type_attr.c posinc_attr.c alloc_track.c luindex.h
	$(CC) $(CFLAGS) -o $@ test_token_stream_main.c token_stream.c char_term_attr.c lucene_chars.c offset_attr.c type_attr.c posinc_attr.c alloc_track.c
```

- [ ] **Step 5: Run test — expect PASS**

```bash
cd benchmarks/c-luindex && make test_token_stream_main && ./test_token_stream_main
```

Expected: `test_token_stream: PASS`.

- [ ] **Step 6: Commit**

```bash
git add c-luindex/token_stream.h c-luindex/token_stream.c c-luindex/test_token_stream_main.c c-luindex/Makefile
git commit -m "feat(c-luindex): add TokenStream vtable + attribute lifecycle"
```

---

## Milestone 2 — Scanner (JFlex Transliteration)

Highest risk. Port `StandardTokenizerImpl.java` verbatim. Tables are copied as packed-string literals; unpack routines and state-machine loop are transliterated line-for-line.

### Task 6: Stage Lucene scanner files + write transliteration checklist

**Files:**
- Create: `c-luindex/std_tokenizer_impl.h` (stub)
- Create: `c-luindex/std_tokenizer_impl.c` (with UPSTREAM comment block)

- [ ] **Step 1: Create `std_tokenizer_impl.h` with the public API shape**

Use the public method shape from `vendor/lucene-9.7.0/.../standard/StandardTokenizerImpl.java` as reference.

```c
#ifndef STD_TOKENIZER_IMPL_H
#define STD_TOKENIZER_IMPL_H

#include <stdint.h>
#include <stdbool.h>
#include <uchar.h>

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
```

- [ ] **Step 2: Create `std_tokenizer_impl.c` with attribution header and stubs**

```c
/*
 * std_tokenizer_impl.c
 *
 * Line-for-line C transliteration of Lucene 9.7.0:
 *   lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java
 *
 * The Java file is JFlex-generated from StandardTokenizerImpl.jflex.
 * We do NOT regenerate — we transliterate the generated output so that
 * output is byte-identical to Java Lucene by construction.
 *
 * Upstream: Apache License, Version 2.0 — Apache Lucene contributors.
 */

#include "std_tokenizer_impl.h"
#include "luindex.h"
#include <string.h>
#include <stdlib.h>

/* Subsequent tasks fill in: tables, unpack routines, state, scan loop. */

StdTokenizerImpl *sti_new(void)            { return NULL; }  /* M2 Task 11 */
void              sti_free(StdTokenizerImpl *s) { (void)s; }
void sti_set_reader(StdTokenizerImpl *s, const char16_t *u, int32_t n) { (void)s;(void)u;(void)n; }
void sti_yyreset(StdTokenizerImpl *s)      { (void)s; }
int  sti_get_next_token(StdTokenizerImpl *s) { (void)s; return STI_YYEOF; }
int32_t sti_yychar(const StdTokenizerImpl *s){ (void)s; return 0; }
int32_t sti_yylength(const StdTokenizerImpl *s){ (void)s; return 0; }
int32_t sti_copy_token(StdTokenizerImpl *s, char16_t *d, int32_t c) { (void)s;(void)d;(void)c; return 0; }
```

- [ ] **Step 3: Verify it compiles**

```bash
cd benchmarks/c-luindex
gcc -std=c11 -Wall -Wextra -c std_tokenizer_impl.c
```

Expected: clean compile.

- [ ] **Step 4: Commit**

```bash
git add c-luindex/std_tokenizer_impl.h c-luindex/std_tokenizer_impl.c
git commit -m "feat(c-luindex): add StandardTokenizerImpl scaffolding"
```

### Task 7: Transliterate packed tables

`StandardTokenizerImpl.java` declares several packed-string constants (`ZZ_CMAP_PACKED`, `ZZ_ACTION_PACKED0`, `ZZ_ROWMAP_PACKED_0`, `ZZ_TRANS_PACKED_0`, `ZZ_ATTRIBUTE_PACKED_0`). Each is a long Java `String` literal (often split with `+`). Copy every literal verbatim as a C string (stitched with adjacent literal concatenation), preserving all `\u` escapes.

**Files:**
- Create: `c-luindex/std_tokenizer_impl_tables.h` — all packed-string data

- [ ] **Step 1: Read the Java source to locate the tables**

```bash
cd benchmarks/c-luindex/vendor/lucene-9.7.0
grep -n "ZZ_CMAP_PACKED\|ZZ_ACTION_PACKED\|ZZ_ROWMAP_PACKED\|ZZ_TRANS_PACKED\|ZZ_ATTRIBUTE_PACKED\|ZZ_CMAP\|ZZ_ACTION\b\|ZZ_ROWMAP\b\|ZZ_TRANS\b\|ZZ_ATTRIBUTE\b\|ZZ_LEXSTATE" \
    lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java | head -40
```

Expected: line numbers for each `PACKED` constant declaration and for `ZZ_LEXSTATE`.

- [ ] **Step 2: Create `std_tokenizer_impl_tables.h` — copy all packed literals verbatim**

Do the following for each packed constant listed above, **one at a time**:

1. Open the Java file at the declaration line.
2. Copy the full string literal, including all `+`-joined continuations and all `\u` escapes.
3. Write it into `std_tokenizer_impl_tables.h` as a C string using adjacent-literal concatenation — **leave the `\u` escapes intact**; C11 supports `\uXXXX` for basic multilingual plane code points. For `\uXXXX` values ≥ `` in narrow strings: use `\xNN` byte escapes or switch to `u""` (char16_t) literals. **Use `u""` literals** — they are 16-bit by definition, matching Java's `char` and our `uint16_t` buffer.
4. Copy `ZZ_LEXSTATE` as a plain `static const int32_t ZZ_LEXSTATE[]` array.

Skeleton:

```c
#ifndef STD_TOKENIZER_IMPL_TABLES_H
#define STD_TOKENIZER_IMPL_TABLES_H

#include <stdint.h>
#include <uchar.h>

/* VERBATIM from StandardTokenizerImpl.java 9.7.0. Do not hand-edit. */
static const char16_t ZZ_CMAP_PACKED[] =
    u"<paste Java literal here — preserve \\u escapes, adjacent concatenation>"
    u"<second chunk if the Java source joined with +>";

static const char16_t ZZ_ACTION_PACKED_0[] =
    u"...";

static const char16_t ZZ_ROWMAP_PACKED_0[] =
    u"...";

static const char16_t ZZ_TRANS_PACKED_0[] =
    u"...";

static const char16_t ZZ_ATTRIBUTE_PACKED_0[] =
    u"...";

static const int32_t ZZ_LEXSTATE[] = {
    /* copy the int[] literal verbatim */
};

#endif
```

- [ ] **Step 3: Sanity-check by counting characters**

For each packed string, verify the C string length matches what the Java expands to. In Java, add up the lengths of each split literal; in C:

```bash
cd benchmarks/c-luindex
gcc -std=c11 -x c - <<'EOF' -o /tmp/_sizeprobe
#include "std_tokenizer_impl_tables.h"
#include <stdio.h>
#include <string.h>
int main(void) {
    int n_cmap = 0; while (ZZ_CMAP_PACKED[n_cmap]) n_cmap++;
    int n_act  = 0; while (ZZ_ACTION_PACKED_0[n_act]) n_act++;
    int n_row  = 0; while (ZZ_ROWMAP_PACKED_0[n_row]) n_row++;
    int n_trn  = 0; while (ZZ_TRANS_PACKED_0[n_trn]) n_trn++;
    int n_att  = 0; while (ZZ_ATTRIBUTE_PACKED_0[n_att]) n_att++;
    printf("cmap=%d action=%d rowmap=%d trans=%d attr=%d\n",
           n_cmap, n_act, n_row, n_trn, n_att);
    return 0;
}
EOF
/tmp/_sizeprobe
```

Compare each number against the Java source. The Java constants can be measured with:

```bash
cd benchmarks/c-luindex/vendor/lucene-9.7.0
javac -d /tmp lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java 2>&1 | head -20
# Or inspect via reflection in a tiny Java probe.
```

Simpler: write a one-off Java probe (`SizeProbe.java`) that reflects on the private static fields and prints lengths, then compile with `lucene-core-9.7.0.jar` on the classpath. Any mismatch means a pasted literal lost a `\uXXXX` — re-check.

- [ ] **Step 4: Commit**

```bash
git add c-luindex/std_tokenizer_impl_tables.h
git commit -m "feat(c-luindex): vendor StandardTokenizerImpl packed state tables"
```

### Task 8: Transliterate the unpack routines

JFlex generates four standard unpack routines: `zzUnpackCMap`, `zzUnpackAction`, `zzUnpackRowMap`, `zzUnpackTrans`, plus an `zzUnpackAttribute`. Each reads the packed string and fills an `int[]` or `char[]`. All have the same shape: read a count, then a value, write the value `count` times.

**Files:**
- Modify: `c-luindex/std_tokenizer_impl.c`

- [ ] **Step 1: Read the Java unpack routines and their call sites**

```bash
cd benchmarks/c-luindex/vendor/lucene-9.7.0
grep -n "zzUnpack" lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java
```

Identify the five unpack methods and their output-array sizes (declared as `ZZ_*` non-packed constants near the top of the class).

- [ ] **Step 2: Transliterate the unpack routines and allocate output arrays**

Insert into `std_tokenizer_impl.c`, near the top after the includes:

```c
#include "std_tokenizer_impl_tables.h"

/* Final (unpacked) tables. Sizes must match the Java ZZ_* constants.
   Fill in the numbers from the Java source — do NOT hand-calculate. */
#define ZZ_CMAP_LENGTH           /* value from Java */
#define ZZ_ACTION_LENGTH         /* value from Java */
#define ZZ_ROWMAP_LENGTH         /* value from Java */
#define ZZ_TRANS_LENGTH          /* value from Java */
#define ZZ_ATTRIBUTE_LENGTH      /* value from Java */

static char16_t ZZ_CMAP[ZZ_CMAP_LENGTH];
static int32_t  ZZ_ACTION[ZZ_ACTION_LENGTH];
static int32_t  ZZ_ROWMAP[ZZ_ROWMAP_LENGTH];
static int32_t  ZZ_TRANS[ZZ_TRANS_LENGTH];
static int32_t  ZZ_ATTRIBUTE[ZZ_ATTRIBUTE_LENGTH];
static int tables_unpacked = 0;

/* Ports zzUnpackCMap(String) from Java. */
static int zz_unpack_cmap(const char16_t *packed, char16_t *out) {
    int i = 0, j = 0;
    while (packed[i] != 0 && packed[i + 1] != 0) {
        int count = packed[i++];
        char16_t value = packed[i++];
        while (count-- > 0) out[j++] = value;
    }
    return j;
}

/* Ports zzUnpackAction(String,int,int[]) — same shape as above but emits int. */
static int zz_unpack_action(const char16_t *packed, int offset, int32_t *out) {
    int i = 0, j = offset;
    while (packed[i] != 0 && packed[i + 1] != 0) {
        int count = packed[i++];
        int value = packed[i++];
        while (count-- > 0) out[j++] = value;
    }
    return j;
}

/* Ports zzUnpackRowMap — values are packed in pairs (high << 16 | low). */
static int zz_unpack_rowmap(const char16_t *packed, int offset, int32_t *out) {
    int i = 0, j = offset;
    while (packed[i] != 0 && packed[i + 1] != 0) {
        int high = ((int32_t)packed[i++]) << 16;
        out[j++] = high | packed[i++];
    }
    return j;
}

/* Ports zzUnpackTrans — like Action but with value-1 offset. */
static int zz_unpack_trans(const char16_t *packed, int offset, int32_t *out) {
    int i = 0, j = offset;
    while (packed[i] != 0 && packed[i + 1] != 0) {
        int count = packed[i++];
        int value = packed[i++];
        value--;               /* JFlex: stored as value+1 so 0 can mean "no transition" */
        while (count-- > 0) out[j++] = value;
    }
    return j;
}

/* Ports zzUnpackAttribute. */
static int zz_unpack_attribute(const char16_t *packed, int offset, int32_t *out) {
    return zz_unpack_action(packed, offset, out);  /* same packing scheme */
}

static void ensure_tables(void) {
    if (tables_unpacked) return;
    zz_unpack_cmap(ZZ_CMAP_PACKED, ZZ_CMAP);
    zz_unpack_action(ZZ_ACTION_PACKED_0, 0, ZZ_ACTION);
    zz_unpack_rowmap(ZZ_ROWMAP_PACKED_0, 0, ZZ_ROWMAP);
    zz_unpack_trans(ZZ_TRANS_PACKED_0, 0, ZZ_TRANS);
    zz_unpack_attribute(ZZ_ATTRIBUTE_PACKED_0, 0, ZZ_ATTRIBUTE);
    tables_unpacked = 1;
}
```

**Fill in the `#define` sizes from the Java source** — they're declared as plain `int ZZ_CMAP_LENGTH = 0x110000;` style constants adjacent to the packed strings. Copy those values literally.

- [ ] **Step 3: Compile and verify**

```bash
cd benchmarks/c-luindex && gcc -std=c11 -Wall -Wextra -c std_tokenizer_impl.c
```

Expected: clean compile (zero warnings).

- [ ] **Step 4: Commit**

```bash
git add c-luindex/std_tokenizer_impl.c
git commit -m "feat(c-luindex): port JFlex unpack routines for scanner tables"
```

### Task 9: Transliterate scanner state + `yyreset` + `zzRefill`

Port the private state fields and lifecycle methods. `StandardTokenizerImpl` reads from a `java.io.Reader`; our input is already the full UTF-16 buffer, so `zzRefill` is a no-op that signals EOF when the buffer is consumed.

**Files:**
- Modify: `c-luindex/std_tokenizer_impl.c`

- [ ] **Step 1: Read the Java state fields and `yyreset` method**

```bash
cd benchmarks/c-luindex/vendor/lucene-9.7.0
grep -n "private.*zz\|public.*yyreset\|zzRefill" \
    lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java
```

Identify fields: `zzReader`, `zzState`, `zzLexicalState`, `zzBuffer`, `zzMarkedPos`, `zzCurrentPos`, `zzStartRead`, `zzEndRead`, `zzAtEOF`, `zzFinalHighSurrogate`, `yyline`, `yychar`, `yycolumn`, plus any `ZZ_*` non-packed constants.

Also look at the Java default `ZZ_BUFFERSIZE` and use its exact value — search `ZZ_BUFFERSIZE` in the Java source.

- [ ] **Step 2: Implement the struct + `sti_new` / `sti_free` / `sti_set_reader` / `sti_yyreset`**

Replace the stubs in `std_tokenizer_impl.c` with:

```c
#define ZZ_BUFFERSIZE /* copy value from Java, typically 255 or similar */

struct StdTokenizerImpl {
    char16_t *zzBuffer;
    int32_t   zzBuffer_cap;

    const char16_t *input;   /* caller-owned */
    int32_t         input_len;
    int32_t         input_pos;

    int32_t zzMarkedPos;
    int32_t zzCurrentPos;
    int32_t zzStartRead;
    int32_t zzEndRead;
    bool    zzAtEOF;
    int32_t zzFinalHighSurrogate;
    int32_t zzState;
    int32_t zzLexicalState;

    int32_t yychar;
};

StdTokenizerImpl *sti_new(void) {
    ensure_tables();
    StdTokenizerImpl *s = TRACKED_MALLOC(sizeof *s);
    s->zzBuffer_cap = ZZ_BUFFERSIZE;
    s->zzBuffer = TRACKED_MALLOC((size_t)s->zzBuffer_cap * sizeof(char16_t));
    s->input = NULL;
    s->input_len = 0;
    s->input_pos = 0;
    s->zzMarkedPos = 0;
    s->zzCurrentPos = 0;
    s->zzStartRead = 0;
    s->zzEndRead = 0;
    s->zzAtEOF = false;
    s->zzFinalHighSurrogate = 0;
    s->zzState = 0;
    s->zzLexicalState = 0;  /* YYINITIAL, confirm from Java */
    s->yychar = 0;
    return s;
}

void sti_free(StdTokenizerImpl *s) {
    if (!s) return;
    TRACKED_FREE(s->zzBuffer);
    TRACKED_FREE(s);
}

void sti_set_reader(StdTokenizerImpl *s, const char16_t *u, int32_t n) {
    s->input = u;
    s->input_len = n;
    s->input_pos = 0;
    sti_yyreset(s);
}

void sti_yyreset(StdTokenizerImpl *s) {
    /* Mirror Java yyreset(Reader). */
    s->zzAtEOF = false;
    s->zzEndRead = 0;
    s->zzStartRead = 0;
    s->zzCurrentPos = 0;
    s->zzMarkedPos = 0;
    s->zzFinalHighSurrogate = 0;
    s->yychar = 0;
    s->zzLexicalState = 0;  /* YYINITIAL */
}

/* Ports zzRefill: pulls more UTF-16 code units from `input` into zzBuffer.
   Returns true if EOF. */
static bool zz_refill(StdTokenizerImpl *s) {
    /* Shift unread data to front */
    if (s->zzStartRead > 0) {
        s->zzEndRead += s->zzFinalHighSurrogate;
        s->zzFinalHighSurrogate = 0;
        int32_t remaining = s->zzEndRead - s->zzStartRead;
        memmove(s->zzBuffer, s->zzBuffer + s->zzStartRead,
                (size_t)remaining * sizeof(char16_t));
        s->zzEndRead = remaining;
        s->zzCurrentPos -= s->zzStartRead;
        s->zzMarkedPos -= s->zzStartRead;
        s->zzStartRead = 0;
    }

    /* Grow buffer if full */
    if (s->zzCurrentPos >= s->zzBuffer_cap - s->zzFinalHighSurrogate) {
        int32_t new_cap = s->zzBuffer_cap * 2;
        s->zzBuffer = TRACKED_REALLOC(s->zzBuffer, (size_t)new_cap * sizeof(char16_t));
        s->zzBuffer_cap = new_cap;
    }

    /* Read from input */
    int32_t available = s->input_len - s->input_pos;
    int32_t space     = s->zzBuffer_cap - s->zzEndRead - s->zzFinalHighSurrogate;
    int32_t n = available < space ? available : space;
    if (n <= 0) return true;

    memcpy(s->zzBuffer + s->zzEndRead + s->zzFinalHighSurrogate,
           s->input + s->input_pos,
           (size_t)n * sizeof(char16_t));
    s->input_pos += n;

    /* Handle trailing lone high surrogate, per Java zzRefill */
    if (n > 0) {
        s->zzEndRead += n;
        if (s->zzEndRead > 0 &&
            s->zzBuffer[s->zzEndRead - 1] >= 0xD800 &&
            s->zzBuffer[s->zzEndRead - 1] <= 0xDBFF &&
            s->input_pos < s->input_len) {
            s->zzEndRead--;
            s->zzFinalHighSurrogate = 1;
        }
        return false;
    }
    return true;
}

int32_t sti_yychar(const StdTokenizerImpl *s)  { return s->yychar; }
int32_t sti_yylength(const StdTokenizerImpl *s) { return s->zzMarkedPos - s->zzStartRead; }

int32_t sti_copy_token(StdTokenizerImpl *s, char16_t *dst, int32_t cap) {
    int32_t n = s->zzMarkedPos - s->zzStartRead;
    if (n > cap) n = cap;
    memcpy(dst, s->zzBuffer + s->zzStartRead, (size_t)n * sizeof(char16_t));
    return n;
}
```

**For every `/* copy value from Java */` comment: open the Java source and paste the literal value.**

- [ ] **Step 3: Compile**

```bash
cd benchmarks/c-luindex && gcc -std=c11 -Wall -Wextra -c std_tokenizer_impl.c lucene_chars.c alloc_track.c
```

Expected: clean compile. `sti_get_next_token` is still a stub returning EOF.

- [ ] **Step 4: Commit**

```bash
git add c-luindex/std_tokenizer_impl.c
git commit -m "feat(c-luindex): scanner state, yyreset, zzRefill ported"
```

### Task 10: Transliterate `getNextToken()`

This is the JFlex main loop. Walk the state machine, consume code points through `ZZ_CMAP`, follow `ZZ_TRANS`, check `ZZ_ATTRIBUTE` for accept states, dispatch to the action `switch` via `ZZ_ACTION`.

**Files:**
- Modify: `c-luindex/std_tokenizer_impl.c`

- [ ] **Step 1: Find the Java `getNextToken` method**

```bash
cd benchmarks/c-luindex/vendor/lucene-9.7.0
sed -n '/public int getNextToken/,/^  }$/p' \
    lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java | wc -l
sed -n '/public int getNextToken/,/^  }$/p' \
    lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizerImpl.java
```

Expected: ~200–400 lines. Read the entire method.

- [ ] **Step 2: Transliterate into `sti_get_next_token`**

Replace the stub `sti_get_next_token` in `std_tokenizer_impl.c` with a line-for-line C port. Key mappings:

| Java | C |
|---|---|
| `throw new IOException(...)` | return an error sentinel; scanner never throws in our use |
| `Character.codePointAt(zzBuffer, zzCurrentPos, zzEndRead)` | `lc_codepoint_at(s->zzBuffer, s->zzCurrentPos, s->zzEndRead)` |
| `Character.charCount(zzInput)` | `(zzInput >= 0x10000 ? 2 : 1)` |
| `zzCMapL[zzInput]` | `ZZ_CMAP[zzInput]` |
| `zzActionL[...]` | `ZZ_ACTION[...]` |
| `zzRowMapL[...]` | `ZZ_ROWMAP[...]` |
| `zzTransL[...]` | `ZZ_TRANS[...]` |
| `zzAttrL[...]` | `ZZ_ATTRIBUTE[...]` |
| `zzRefill()` | `zz_refill(s)` |
| `return YYEOF` | `return STI_YYEOF` |
| `switch (zzAction < 0 ? zzAction : ZZ_ACTION[zzAction])` | identical |
| return token kind constants (e.g. `return ALPHANUM`) | return `STI_ALPHANUM`, etc. |

**Do not restructure.** Keep labels, `break`, `continue`, nested `switch`/`while` identical to Java. JFlex codegen is unusual-looking C — that's OK, don't "improve" it.

For any uses of `YY_BOL` or pushback (`yypushback`) that appear in the code, port verbatim.

- [ ] **Step 3: Compile**

```bash
cd benchmarks/c-luindex && gcc -std=c11 -Wall -Wextra -c std_tokenizer_impl.c
```

Expected: clean compile. Warnings are allowed for unused labels only if the Java source contains unreachable labels — otherwise fix.

- [ ] **Step 4: Commit**

```bash
git add c-luindex/std_tokenizer_impl.c
git commit -m "feat(c-luindex): port getNextToken() main scan loop"
```

### Task 11: Java-side dumper for diff test 1 (type + offsets)

**Files:**
- Create: `c-luindex/LuceneTokenStreamDumper.java`

- [ ] **Step 1: Write the Java dumper**

```java
import org.apache.lucene.analysis.TokenStream;
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.analysis.tokenattributes.*;

import java.io.*;

/**
 * For each line of the input (tab-separated doc: title\tdate\tbody),
 * emit one TSV line per token from the "contents" analysis:
 *   doc_id \t term \t start \t end \t type \t posinc
 *
 * Usage: java -cp .:lib/* LuceneTokenStreamDumper <linedoc> <out.tsv> [--fields=tso|tsmf|all]
 *   tso  = type,start,end          (M2 diff-1)
 *   tsmf = term,start,end,type     (M3 diff-2)
 *   all  = term,start,end,type,posinc (M5 diff-4)
 * Default: all.
 */
public class LuceneTokenStreamDumper {
    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: LuceneTokenStreamDumper <linedoc> <out.tsv> [--fields=...]");
            System.exit(1);
        }
        String input = args[0], out = args[1];
        String fields = "all";
        for (int i = 2; i < args.length; i++) {
            if (args[i].startsWith("--fields=")) fields = args[i].substring(9);
        }

        try (StandardAnalyzer analyzer = new StandardAnalyzer();
             BufferedReader br = new BufferedReader(new FileReader(input));
             PrintWriter pw = new PrintWriter(new FileWriter(out))) {

            int docId = 0;
            String line;
            while ((line = br.readLine()) != null) {
                String[] parts = line.split("\t", 3);
                String body = parts.length >= 3 ? parts[2] : "";
                try (TokenStream ts = analyzer.tokenStream("contents", new StringReader(body))) {
                    CharTermAttribute term = ts.addAttribute(CharTermAttribute.class);
                    OffsetAttribute off    = ts.addAttribute(OffsetAttribute.class);
                    TypeAttribute type     = ts.addAttribute(TypeAttribute.class);
                    PositionIncrementAttribute pia = ts.addAttribute(PositionIncrementAttribute.class);
                    ts.reset();
                    while (ts.incrementToken()) {
                        String t = term.toString();
                        int s = off.startOffset(), e = off.endOffset();
                        String ty = type.type();
                        int pi = pia.getPositionIncrement();
                        switch (fields) {
                            case "tso":   pw.println(docId + "\t" + ty + "\t" + s + "\t" + e); break;
                            case "tsmf":  pw.println(docId + "\t" + t  + "\t" + s + "\t" + e + "\t" + ty); break;
                            case "all":   pw.println(docId + "\t" + t  + "\t" + s + "\t" + e + "\t" + ty + "\t" + pi); break;
                            default: throw new IllegalArgumentException("bad fields");
                        }
                    }
                    ts.end();
                }
                docId++;
            }
        }
    }
}
```

- [ ] **Step 2: Build against the DaCapo-supplied Lucene jar**

```bash
cd benchmarks/c-luindex
# (lib/ already populated by the existing VALIDATION.md recipe)
javac -cp "lib/*" LuceneTokenStreamDumper.java
```

Expected: produces `LuceneTokenStreamDumper.class`. No errors.

- [ ] **Step 3: Commit**

```bash
git add c-luindex/LuceneTokenStreamDumper.java
git commit -m "test(c-luindex): Lucene TokenStream dumper for diff tests"
```

### Task 12: Unit corpus + C-side dumper for diff test 1

**Files:**
- Create: `c-luindex/data/tokenizer_unit_corpus.txt`
- Create: `c-luindex/test_tokenstream_dump_main.c`
- Create: `c-luindex/test_tokenstream_equivalence.py`

- [ ] **Step 1: Write the unit corpus**

`c-luindex/data/tokenizer_unit_corpus.txt`. Each line is a doc, format `title<TAB>date<TAB>body`. The body cells exercise scanner edges:

```
1	d	Hello, world!
2	d	don't stop 3.14 1,000 foo-bar foo_bar
3	d	café naïve résumé
4	d	חַיִּים 'shalom' WB7a
5	d	สวัสดีครับ
6	d	東京 大阪 京都
7	d	ひらがな カタカナシーケンス
8	d	한국어 테스트
9	d	한국어foo promote to ALPHANUM
10	d	Good morning 🌞 flag 🇺🇸 keycap 1️⃣ and ©®™
11	d	Surrogate 𐀀 𐀁 CJK 𠀀
12	d	Combining á é ó
13	d	AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA truncate-255
14	d	Email foo@bar.com URL https://example.com
15	d	Numbers: 10 100 1.5 3,14 1_000_000
```

Save as UTF-8; the tab characters must be literal tabs.

- [ ] **Step 2: Write the C-side dumper (M2 mode: type + offsets only)**

`c-luindex/test_tokenstream_dump_main.c`:

```c
#include "std_tokenizer_impl.h"
#include "lucene_chars.h"
#include "luindex.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *type_name(int t) {
    switch (t) {
        case STI_ALPHANUM:        return "<ALPHANUM>";
        case STI_NUM:             return "<NUM>";
        case STI_SOUTHEAST_ASIAN: return "<SOUTHEAST_ASIAN>";
        case STI_IDEOGRAPHIC:     return "<IDEOGRAPHIC>";
        case STI_HIRAGANA:        return "<HIRAGANA>";
        case STI_KATAKANA:        return "<KATAKANA>";
        case STI_HANGUL:          return "<HANGUL>";
        case STI_EMOJI:           return "<EMOJI>";
        default:                  return "<?>";
    }
}

static char *getline_chomp(FILE *f) {
    static char buf[1 << 20];
    if (!fgets(buf, sizeof buf, f)) return NULL;
    size_t n = strlen(buf);
    while (n && (buf[n-1] == '\n' || buf[n-1] == '\r')) buf[--n] = 0;
    return buf;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s <input> <out.tsv> [--fields=tso|tsmf|all]\n", argv[0]); return 1; }
    const char *fields = "tso";
    for (int i = 3; i < argc; i++) if (strncmp(argv[i], "--fields=", 9) == 0) fields = argv[i] + 9;
    FILE *in = fopen(argv[1], "r");
    FILE *out = fopen(argv[2], "w");
    if (!in || !out) { perror("open"); return 2; }

    StdTokenizerImpl *s = sti_new();
    int doc_id = 0;
    char *line;
    while ((line = getline_chomp(in)) != NULL) {
        const char *body = strchr(line, '\t');
        body = body ? strchr(body + 1, '\t') : NULL;
        body = body ? body + 1 : "";

        int32_t body_len = (int32_t)strlen(body);
        char16_t *u16 = malloc((size_t)(body_len + 1) * sizeof(char16_t));
        int32_t u16_len = lc_utf8_to_utf16(body, body_len, u16, body_len + 1);

        sti_set_reader(s, u16, u16_len);
        int tok;
        while ((tok = sti_get_next_token(s)) != STI_YYEOF) {
            int32_t st = sti_yychar(s);
            int32_t ln = sti_yylength(s);
            if (strcmp(fields, "tso") == 0) {
                fprintf(out, "%d\t%s\t%d\t%d\n", doc_id, type_name(tok), st, st + ln);
            } /* tsmf / all handled in later milestones */
        }
        free(u16);
        doc_id++;
    }
    sti_free(s);
    fclose(in); fclose(out);
    return 0;
}
```

- [ ] **Step 3: Write the equivalence diff script**

`c-luindex/test_tokenstream_equivalence.py`:

```python
#!/usr/bin/env python3
"""Diff Java and C TokenStream dumps on the same input.
Usage: test_tokenstream_equivalence.py <input.txt> <fields: tso|tsmf|all>"""
import subprocess, sys, os, tempfile, pathlib

def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(f"FAIL: {' '.join(cmd)}\n{r.stderr}\n")
        sys.exit(2)

def main():
    if len(sys.argv) != 3:
        sys.exit("usage: test_tokenstream_equivalence.py <input.txt> <fields>")
    inp, fields = sys.argv[1], sys.argv[2]
    here = pathlib.Path(__file__).parent.resolve()
    with tempfile.TemporaryDirectory() as td:
        j_out = os.path.join(td, "java.tsv")
        c_out = os.path.join(td, "c.tsv")
        run(["java", "-cp", f".:lib/*", "LuceneTokenStreamDumper", inp, j_out, f"--fields={fields}"])
        run([str(here / "test_tokenstream_dump_main"), inp, c_out, f"--fields={fields}"])
        diff = subprocess.run(["diff", "-u", j_out, c_out], capture_output=True, text=True)
        if diff.returncode != 0:
            sys.stderr.write("DIVERGENCE (first 100 lines):\n")
            sys.stderr.write("\n".join(diff.stdout.splitlines()[:100]))
            sys.exit(1)
        print(f"EQUIVALENCE OK — {fields}: {inp}")

if __name__ == "__main__":
    main()
```

`chmod +x c-luindex/test_tokenstream_equivalence.py`.

- [ ] **Step 4: Add Makefile target**

Append to `c-luindex/Makefile`:

```make
test_tokenstream_dump_main: test_tokenstream_dump_main.c std_tokenizer_impl.c lucene_chars.c alloc_track.c std_tokenizer_impl_tables.h std_tokenizer_impl.h luindex.h
	$(CC) $(CFLAGS) -o $@ test_tokenstream_dump_main.c std_tokenizer_impl.c lucene_chars.c alloc_track.c

.PHONY: test-tokenstream-equivalence
test-tokenstream-equivalence: test_tokenstream_dump_main LuceneTokenStreamDumper.class
	python3 test_tokenstream_equivalence.py data/tokenizer_unit_corpus.txt tso

LuceneTokenStreamDumper.class: LuceneTokenStreamDumper.java
	javac -cp "lib/*" LuceneTokenStreamDumper.java
```

- [ ] **Step 5: Run — expect PASS (diff test 1)**

```bash
cd benchmarks/c-luindex && make test-tokenstream-equivalence
```

Expected: `EQUIVALENCE OK — tso: data/tokenizer_unit_corpus.txt`.

If divergence: inspect the diff, identify the failing line's body, minimise to shortest input that reproduces, narrow to which token's `(type, start, end)` differs. Most likely causes at this stage:
- Packed-table paste dropped a `\u` escape (recount lengths from Task 7 Step 3).
- A `#define ZZ_*_LENGTH` is wrong (copy from Java again).
- `zzRefill` shift bug with `zzFinalHighSurrogate`.
- `sti_yychar` / `sti_yylength` off-by-one.

- [ ] **Step 6: Commit (M2 gate)**

```bash
git add c-luindex/data/tokenizer_unit_corpus.txt c-luindex/test_tokenstream_dump_main.c c-luindex/test_tokenstream_equivalence.py c-luindex/Makefile
git commit -m "test(c-luindex): diff-1 (type+offsets) passes on unit corpus"
```

### Task 13: Integration-corpus diff test 1 (DaCapo small line-doc)

- [ ] **Step 1: Make sure the DaCapo small line-doc is staged**

```bash
cd benchmarks/c-luindex
ls data/wikipedia-linedoc-small.dat || {
    mkdir -p data
    unzip -o ../dacapo-23.11-MR2-chopin.jar dat/wikipedia-linedoc-small.dat -d data/
    mv data/dat/wikipedia-linedoc-small.dat data/
    rmdir data/dat 2>/dev/null || true
}
```

- [ ] **Step 2: Run equivalence against the DaCapo corpus**

```bash
cd benchmarks/c-luindex
python3 test_tokenstream_equivalence.py data/wikipedia-linedoc-small.dat tso
```

Expected: `EQUIVALENCE OK — tso: data/wikipedia-linedoc-small.dat`.

If divergence: the unit corpus missed a rule. Extract the failing line from the Wikipedia data, add it to the unit corpus, then fix the scanner. Re-run Step 2.

- [ ] **Step 3: Commit** (pure run, nothing to stage unless a unit-corpus entry was added — if so:

```bash
git add c-luindex/data/tokenizer_unit_corpus.txt
git commit -m "test(c-luindex): extend unit corpus to cover DaCapo small divergence"
```

Otherwise no commit needed.)

---

## Milestone 3 — Term Text Extraction

### Task 14: Wire term text via `StandardTokenizer` wrapper

**Files:**
- Create: `c-luindex/std_tokenizer.h`
- Create: `c-luindex/std_tokenizer.c`

- [ ] **Step 1: Read the Java wrapper**

```bash
sed -n '1,200p' benchmarks/c-luindex/vendor/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/analysis/standard/StandardTokenizer.java
```

Key behaviour: `incrementToken()` calls `scanner.getNextToken()`; if EOF return false; otherwise set `termAtt.copyBuffer(scanner.getArray(), scanner.yychar(), scanner.yylength())`, `offsetAtt.setOffset(correctOffset(yychar), correctOffset(yychar+yylength))`, `typeAtt.setType(TOKEN_TYPES[tokenType])`, `posIncAtt.setPositionIncrement(skippedPositions+1)`.

Note `TOKEN_TYPES` in Lucene: `{ "<ALPHANUM>", "<APOSTROPHE>", "<ACRONYM>", "<COMPANY>", "<EMAIL>", "<HOST>", "<NUM>", "<CJ>", "<ACRONYM_DEP>", "<SOUTHEAST_ASIAN>", "<IDEOGRAPHIC>", "<HIRAGANA>", "<KATAKANA>", "<HANGUL>", "<EMOJI>" }`. The indexes depend on the JFlex version — copy the Java `TOKEN_TYPES` array indices verbatim. Also there's `MAX_TOKEN_LENGTH_LIMIT = 1024 * 1024` and a default of 255 — copy defaults verbatim.

- [ ] **Step 2: Implement `std_tokenizer.h`**

```c
#ifndef STD_TOKENIZER_H
#define STD_TOKENIZER_H

#include "token_stream.h"

typedef struct StandardTokenizer {
    TokenStream base;
    struct StdTokenizerImpl *scanner;
    int32_t max_token_length;   /* default 255 */
    int32_t skipped_positions;
} StandardTokenizer;

StandardTokenizer *standard_tokenizer_new(void);
void               standard_tokenizer_free(StandardTokenizer *t);

/* Supply input before reset(); takes UTF-8, converts to UTF-16 internally. */
void               standard_tokenizer_set_utf8(StandardTokenizer *t,
                                               const char *utf8, int32_t utf8_len);

#endif
```

- [ ] **Step 3: Implement `std_tokenizer.c`**

```c
#include "std_tokenizer.h"
#include "std_tokenizer_impl.h"
#include "char_term_attr.h"
#include "offset_attr.h"
#include "type_attr.h"
#include "posinc_attr.h"
#include "lucene_chars.h"
#include "luindex.h"
#include <string.h>

/* Copy exactly from StandardTokenizer.TOKEN_TYPES (Java). */
static const char *TOKEN_TYPES[] = {
    "<ALPHANUM>",
    "<APOSTROPHE>",
    "<ACRONYM>",
    "<COMPANY>",
    "<EMAIL>",
    "<HOST>",
    "<NUM>",
    "<CJ>",
    "<ACRONYM_DEP>",
    "<SOUTHEAST_ASIAN>",
    "<IDEOGRAPHIC>",
    "<HIRAGANA>",
    "<KATAKANA>",
    "<HANGUL>",
    "<EMOJI>",
};

/* These STI_* values index into TOKEN_TYPES per Java's ordering. Verify
   against StandardTokenizerImpl.java constants. */
static const int STI_TO_TOKEN_TYPE[] = {
    [STI_ALPHANUM]        = 0,
    [STI_NUM]             = 6,
    [STI_SOUTHEAST_ASIAN] = 9,
    [STI_IDEOGRAPHIC]     = 10,
    [STI_HIRAGANA]        = 11,
    [STI_KATAKANA]        = 12,
    [STI_HANGUL]          = 13,
    [STI_EMOJI]           = 14,
};

typedef struct {
    char16_t *utf16;
    int32_t   utf16_len;
    int32_t   utf16_cap;
} InputBuffer;

/* Internal: the tokenizer keeps its own UTF-16 buffer for the current doc. */
typedef struct Impl {
    StandardTokenizer pub;
    InputBuffer in;
} Impl;

static bool st_increment(TokenStream *ts) {
    Impl *impl = (Impl *)ts;
    StandardTokenizer *t = &impl->pub;
    cta_set_empty(ts->term_attr);
    t->skipped_positions = 0;
    for (;;) {
        int tok = sti_get_next_token(t->scanner);
        if (tok == STI_YYEOF) return false;
        int32_t len = sti_yylength(t->scanner);
        if (len <= t->max_token_length) {
            pia_set(ts->posinc_attr, t->skipped_positions + 1);
            cta_resize_buffer(ts->term_attr, len);
            int32_t n = sti_copy_token(t->scanner, cta_buffer(ts->term_attr), len);
            cta_set_length(ts->term_attr, n);
            int32_t st = sti_yychar(t->scanner);
            oa_set_offset(ts->offset_attr, st, st + len);
            ta_set_type(ts->type_attr, TOKEN_TYPES[STI_TO_TOKEN_TYPE[tok]]);
            return true;
        } else {
            t->skipped_positions++;
        }
    }
}

static void st_reset(TokenStream *ts) {
    Impl *impl = (Impl *)ts;
    sti_set_reader(impl->pub.scanner, impl->in.utf16, impl->in.utf16_len);
    impl->pub.skipped_positions = 0;
}
static void st_end(TokenStream *ts) {
    Impl *impl = (Impl *)ts;
    /* Final offset = end of input in UTF-16 units */
    oa_set_offset(ts->offset_attr, impl->in.utf16_len, impl->in.utf16_len);
}
static void st_close(TokenStream *ts) {
    Impl *impl = (Impl *)ts;
    TRACKED_FREE(impl->in.utf16);
    sti_free(impl->pub.scanner);
    ts_deinit(ts);
    TRACKED_FREE(impl);
}

StandardTokenizer *standard_tokenizer_new(void) {
    Impl *impl = TRACKED_MALLOC(sizeof *impl);
    memset(impl, 0, sizeof *impl);
    ts_init(&impl->pub.base);
    impl->pub.base.increment_token = st_increment;
    impl->pub.base.reset = st_reset;
    impl->pub.base.end = st_end;
    impl->pub.base.close = st_close;
    impl->pub.scanner = sti_new();
    impl->pub.max_token_length = 255;   /* default per Java */
    return &impl->pub;
}

void standard_tokenizer_free(StandardTokenizer *t) {
    /* Normally consumers call base.close(). Kept for symmetry. */
    if (!t) return;
    t->base.close(&t->base);
}

void standard_tokenizer_set_utf8(StandardTokenizer *t, const char *utf8, int32_t utf8_len) {
    Impl *impl = (Impl *)t;
    if (impl->in.utf16_cap < utf8_len + 1) {
        impl->in.utf16 = TRACKED_REALLOC(impl->in.utf16, (size_t)(utf8_len + 1) * sizeof(char16_t));
        impl->in.utf16_cap = utf8_len + 1;
    }
    impl->in.utf16_len = lc_utf8_to_utf16(utf8, utf8_len, impl->in.utf16, impl->in.utf16_cap);
}
```

**Verify `STI_TO_TOKEN_TYPE` against the Java source.** In `StandardTokenizerImpl.java`, look for `public static final int ALPHANUM = …;` etc. Those ints are the indices into `TOKEN_TYPES`. Copy them literally.

- [ ] **Step 4: Update C dumper to use `StandardTokenizer` and emit term**

Replace in `test_tokenstream_dump_main.c` the direct-scanner loop with:

```c
#include "std_tokenizer.h"
#include "char_term_attr.h"
#include "offset_attr.h"
#include "type_attr.h"
#include "posinc_attr.h"

/* … */
StandardTokenizer *t = standard_tokenizer_new();
while ((line = getline_chomp(in)) != NULL) {
    const char *body = /* same as before */;
    int32_t body_len = (int32_t)strlen(body);
    standard_tokenizer_set_utf8(t, body, body_len);
    t->base.reset(&t->base);
    while (t->base.increment_token(&t->base)) {
        CharTermAttribute *tm = t->base.term_attr;
        OffsetAttribute *of  = t->base.offset_attr;
        TypeAttribute *ty   = t->base.type_attr;
        PosIncAttribute *pi = t->base.posinc_attr;
        char utf8_buf[1024];
        int32_t n = cta_to_utf8(tm, utf8_buf, sizeof utf8_buf - 1);
        utf8_buf[n] = 0;
        if (strcmp(fields, "tso") == 0) {
            fprintf(out, "%d\t%s\t%d\t%d\n", doc_id, ta_type(ty), oa_start(of), oa_end(of));
        } else if (strcmp(fields, "tsmf") == 0) {
            fprintf(out, "%d\t%s\t%d\t%d\t%s\n", doc_id, utf8_buf, oa_start(of), oa_end(of), ta_type(ty));
        } else {
            fprintf(out, "%d\t%s\t%d\t%d\t%s\t%d\n", doc_id, utf8_buf, oa_start(of), oa_end(of), ta_type(ty), pia_get(pi));
        }
    }
    t->base.end(&t->base);
    doc_id++;
}
t->base.close(&t->base);
```

- [ ] **Step 5: Update Makefile target for new dependencies**

```make
test_tokenstream_dump_main: test_tokenstream_dump_main.c std_tokenizer.c std_tokenizer_impl.c lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c token_stream.c alloc_track.c *.h
	$(CC) $(CFLAGS) -o $@ test_tokenstream_dump_main.c std_tokenizer.c std_tokenizer_impl.c lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c token_stream.c alloc_track.c
```

- [ ] **Step 6: Run diff test 2 — expect PASS**

```bash
cd benchmarks/c-luindex
make test_tokenstream_dump_main
python3 test_tokenstream_equivalence.py data/tokenizer_unit_corpus.txt tsmf
python3 test_tokenstream_equivalence.py data/wikipedia-linedoc-small.dat tsmf
```

Expected: both `EQUIVALENCE OK — tsmf: …`.

If divergence: likely UTF-16→UTF-8 mismatch in `cta_to_utf8`, or wrong `STI_TO_TOKEN_TYPE` index. Inspect the first divergent line to narrow.

- [ ] **Step 7: Commit (M3 gate)**

```bash
git add c-luindex/std_tokenizer.h c-luindex/std_tokenizer.c c-luindex/test_tokenstream_dump_main.c c-luindex/Makefile
git commit -m "feat(c-luindex): port StandardTokenizer wrapper; diff-2 passes"
```

---

## Milestone 4 — LowerCaseFilter

### Task 15: Implement `LowerCaseFilter`

**Files:**
- Create: `c-luindex/lowercase_filter.h`
- Create: `c-luindex/lowercase_filter.c`

- [ ] **Step 1: Read the Java implementation**

```bash
# LowerCaseFilter lives in the analysis-common module at 9.7.0
sed -n '1,120p' benchmarks/c-luindex/vendor/lucene-9.7.0/lucene/analysis/common/src/java/org/apache/lucene/analysis/core/LowerCaseFilter.java
sed -n '/toLowerCase/,/^  }$/p' \
    benchmarks/c-luindex/vendor/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/analysis/CharacterUtils.java | head -30
```

`CharacterUtils.toLowerCase(char[] buffer, int offset, int limit)` iterates the buffer, reads a code point, lowercases, writes back possibly-differing code units.

- [ ] **Step 2: Implement `lowercase_filter.h`**

```c
#ifndef LOWERCASE_FILTER_H
#define LOWERCASE_FILTER_H

#include "token_stream.h"

typedef struct LowerCaseFilter {
    TokenStream base;
    TokenStream *input;   /* upstream; we don't own its attributes, we share them */
} LowerCaseFilter;

LowerCaseFilter *lowercase_filter_new(TokenStream *upstream);

#endif
```

- [ ] **Step 3: Implement `lowercase_filter.c`**

```c
#include "lowercase_filter.h"
#include "char_term_attr.h"
#include "lucene_chars.h"
#include "luindex.h"
#include <unicode/uchar.h>
#include <string.h>

/* Port of CharacterUtils.toLowerCase(char[], int, int). */
static void to_lower_case(char16_t *buf, int32_t off, int32_t limit) {
    for (int32_t i = off; i < limit; ) {
        int32_t cp = lc_codepoint_at(buf, i, limit);
        int32_t lc = (int32_t)u_tolower((UChar32)cp);
        i += lc_code_point_to_chars(lc, buf, i);
    }
}

static bool lcf_increment(TokenStream *ts) {
    LowerCaseFilter *f = (LowerCaseFilter *)ts;
    if (!f->input->increment_token(f->input)) return false;
    to_lower_case(cta_buffer(ts->term_attr), 0, cta_length(ts->term_attr));
    return true;
}
static void lcf_reset(TokenStream *ts) { ((LowerCaseFilter *)ts)->input->reset(((LowerCaseFilter *)ts)->input); }
static void lcf_end(TokenStream *ts)   { ((LowerCaseFilter *)ts)->input->end(((LowerCaseFilter *)ts)->input); }
static void lcf_close(TokenStream *ts) {
    LowerCaseFilter *f = (LowerCaseFilter *)ts;
    f->input->close(f->input);
    /* filter does NOT own attributes — they belong to upstream */
    TRACKED_FREE(f);
}

LowerCaseFilter *lowercase_filter_new(TokenStream *upstream) {
    LowerCaseFilter *f = TRACKED_MALLOC(sizeof *f);
    f->base.increment_token = lcf_increment;
    f->base.reset = lcf_reset;
    f->base.end = lcf_end;
    f->base.close = lcf_close;
    /* SHARE attribute pointers — do not allocate new ones */
    f->base.term_attr   = upstream->term_attr;
    f->base.offset_attr = upstream->offset_attr;
    f->base.type_attr   = upstream->type_attr;
    f->base.posinc_attr = upstream->posinc_attr;
    f->base.owns_attrs  = false;
    f->input = upstream;
    return f;
}
```

- [ ] **Step 4: Update the C dumper to wrap the tokenizer in `LowerCaseFilter`**

In `test_tokenstream_dump_main.c`, replace the `StandardTokenizer` usage with a filter wrap:

```c
StandardTokenizer *st = standard_tokenizer_new();
LowerCaseFilter   *lcf = lowercase_filter_new(&st->base);
TokenStream       *ts = &lcf->base;

/* … later in loop: */
standard_tokenizer_set_utf8(st, body, body_len);
ts->reset(ts);
while (ts->increment_token(ts)) { /* unchanged: reads shared attrs from ts */ }
ts->end(ts);

/* … at end: */
ts->close(ts);   /* closes filter, which closes tokenizer */
```

Update the Makefile target to include `lowercase_filter.c`, and link `-licuuc -licui18n -licudata` (already in `LDFLAGS`).

```make
test_tokenstream_dump_main: test_tokenstream_dump_main.c std_tokenizer.c std_tokenizer_impl.c lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c token_stream.c lowercase_filter.c alloc_track.c *.h
	$(CC) $(CFLAGS) -o $@ test_tokenstream_dump_main.c std_tokenizer.c std_tokenizer_impl.c lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c token_stream.c lowercase_filter.c alloc_track.c $(LDFLAGS)
```

- [ ] **Step 5: Run diff test 3 — expect PASS**

```bash
cd benchmarks/c-luindex
make test_tokenstream_dump_main
python3 test_tokenstream_equivalence.py data/tokenizer_unit_corpus.txt tsmf
python3 test_tokenstream_equivalence.py data/wikipedia-linedoc-small.dat tsmf
```

Expected: both pass. Note `tsmf` now carries lowercased terms — previously uppercase inputs like `Hello` should match Java's `hello` byte-for-byte.

**If specific codepoints diverge** (ICU vs JDK lowercase), narrow to the codepoint, then either:
1. Pin ICU version (check `u_getVersion`) matching the JDK's Unicode data, or
2. Embed the JDK lowercase table as a fallback for the divergent ranges (hand-transliterate `Character.toLowerCase` from `java.base`'s `UnicodeData.txt` handling).

Record the decision and the divergence list in the commit message.

- [ ] **Step 6: Commit (M4 gate)**

```bash
git add c-luindex/lowercase_filter.h c-luindex/lowercase_filter.c c-luindex/test_tokenstream_dump_main.c c-luindex/Makefile
git commit -m "feat(c-luindex): port LowerCaseFilter; diff-3 passes on lowercased terms"
```

---

## Milestone 5 — StandardAnalyzer + Full Field Diff

### Task 16: Implement `StandardAnalyzer` factory

**Files:**
- Create: `c-luindex/std_analyzer.h`
- Create: `c-luindex/std_analyzer.c`

- [ ] **Step 1: Read the Java factory**

```bash
sed -n '1,150p' benchmarks/c-luindex/vendor/lucene-9.7.0/lucene/core/src/java/org/apache/lucene/analysis/standard/StandardAnalyzer.java
```

Key: `createComponents(String fieldName)` returns `new TokenStreamComponents(StandardTokenizer, LowerCaseFilter(StandardTokenizer))`. No stop words by default in Lucene 9.x (per the existing VALIDATION.md note).

- [ ] **Step 2: Implement `std_analyzer.h`**

```c
#ifndef STD_ANALYZER_H
#define STD_ANALYZER_H

#include "token_stream.h"
#include <stdint.h>

typedef struct StandardAnalyzer {
    /* Stateless in our port; placeholder for future tuning. */
    int unused;
} StandardAnalyzer;

StandardAnalyzer *std_analyzer_new(void);
void              std_analyzer_free(StandardAnalyzer *a);

/* Returns a closeable TokenStream (caller invokes base.close). */
TokenStream      *std_analyzer_token_stream(StandardAnalyzer *a,
                                            const char *utf8, int32_t utf8_len);

#endif
```

- [ ] **Step 3: Implement `std_analyzer.c`**

```c
#include "std_analyzer.h"
#include "std_tokenizer.h"
#include "lowercase_filter.h"
#include "luindex.h"

StandardAnalyzer *std_analyzer_new(void) {
    StandardAnalyzer *a = TRACKED_MALLOC(sizeof *a);
    a->unused = 0;
    return a;
}
void std_analyzer_free(StandardAnalyzer *a) { TRACKED_FREE(a); }

TokenStream *std_analyzer_token_stream(StandardAnalyzer *a, const char *utf8, int32_t len) {
    (void)a;
    StandardTokenizer *st = standard_tokenizer_new();
    standard_tokenizer_set_utf8(st, utf8, len);
    LowerCaseFilter *lcf = lowercase_filter_new(&st->base);
    return &lcf->base;
}
```

- [ ] **Step 4: Update C dumper to use analyzer; diff-4 (all 5 fields) passes**

In `test_tokenstream_dump_main.c`, replace manual chain construction with:

```c
StandardAnalyzer *an = std_analyzer_new();
while ((line = getline_chomp(in)) != NULL) {
    /* … */
    TokenStream *ts = std_analyzer_token_stream(an, body, body_len);
    ts->reset(ts);
    while (ts->increment_token(ts)) { /* emit per fields mode */ }
    ts->end(ts);
    ts->close(ts);
    doc_id++;
}
std_analyzer_free(an);
```

- [ ] **Step 5: Run full-field diff**

```bash
cd benchmarks/c-luindex
make test_tokenstream_dump_main
python3 test_tokenstream_equivalence.py data/tokenizer_unit_corpus.txt all
python3 test_tokenstream_equivalence.py data/wikipedia-linedoc-small.dat all
```

Expected: both `EQUIVALENCE OK — all: …`.

If `posinc` diverges: verify `skipped_positions` counter resets correctly per document and that the `MAX_TOKEN_LENGTH=255` skip path increments it.

- [ ] **Step 6: Commit (M5 gate)**

```bash
git add c-luindex/std_analyzer.h c-luindex/std_analyzer.c c-luindex/test_tokenstream_dump_main.c c-luindex/Makefile
git commit -m "feat(c-luindex): StandardAnalyzer factory; diff-4 (all fields) passes"
```

### Task 17: Extend `make test-tokenstream-equivalence` to run both corpora, all fields

**Files:**
- Modify: `c-luindex/Makefile`

- [ ] **Step 1: Update the Makefile target**

```make
.PHONY: test-tokenstream-equivalence
test-tokenstream-equivalence: test_tokenstream_dump_main LuceneTokenStreamDumper.class
	python3 test_tokenstream_equivalence.py data/tokenizer_unit_corpus.txt all
	python3 test_tokenstream_equivalence.py data/wikipedia-linedoc-small.dat all
```

- [ ] **Step 2: Run**

```bash
cd benchmarks/c-luindex && make test-tokenstream-equivalence
```

Expected: both pass.

- [ ] **Step 3: Commit**

```bash
git add c-luindex/Makefile
git commit -m "test(c-luindex): run tokenstream equivalence on both corpora"
```

---

## Milestone 6 — Integrate into `c-luindex`

### Task 18: Rewire `index.c::index_add_document` to consume `TokenStream`

**Files:**
- Modify: `c-luindex/luindex.h`
- Modify: `c-luindex/index.c`

- [ ] **Step 1: Add `TokenStream` forward declaration to `luindex.h`**

Edit `c-luindex/luindex.h` — remove the `TokenList` struct and `tokenize`/`token_list_free` declarations, replace with a forward declare of `TokenStream` + new signature:

```c
/* tokenizer: legacy — removed. See std_analyzer.h, token_stream.h. */

/* index.c */
struct TokenStream;   /* forward decl, see token_stream.h */
InvertedIndex *index_create(int num_buckets);
void           index_add_document_stream(InvertedIndex *idx, int doc_id,
                                         struct TokenStream *ts);
void           index_free(InvertedIndex *idx);
int            index_num_terms(const InvertedIndex *idx);
int            index_num_postings(const InvertedIndex *idx);
```

Remove the old `void index_add_document(InvertedIndex *, int, TokenList *);` line and the `TokenList` struct.

- [ ] **Step 2: Rewrite `index.c::index_add_document_stream`**

Replace the function body in `c-luindex/index.c`:

```c
#include "token_stream.h"
#include "char_term_attr.h"

void index_add_document_stream(InvertedIndex *idx, int doc_id, TokenStream *ts) {
    char utf8_buf[1024];
    ts->reset(ts);
    while (ts->increment_token(ts)) {
        int32_t n = cta_to_utf8(ts->term_attr, utf8_buf, sizeof utf8_buf - 1);
        utf8_buf[n] = 0;
        PostingList *pl = index_get_or_create(idx, utf8_buf);
        if (pl->count > 0 && pl->postings[pl->count - 1].doc_id == doc_id) {
            pl->postings[pl->count - 1].term_freq++;
        } else {
            posting_list_add(pl, doc_id, 1);
            wl_posting_entries++;
        }
        wl_tokens_generated++;
    }
    ts->end(ts);
}
```

Delete the old `index_add_document` function.

- [ ] **Step 3: Compile — expect errors in `luindex.c` and `test_index_main.c`**

```bash
cd benchmarks/c-luindex && make
```

Expected: errors reference `tokenize`, `TokenList`, `index_add_document`. That's what Task 19 fixes.

- [ ] **Step 4: Commit**

```bash
git add c-luindex/luindex.h c-luindex/index.c
git commit -m "feat(c-luindex): index_add_document_stream consumes TokenStream"
```

### Task 19: Rewire `luindex.c` call site + remove `tokenizer.c`

**Files:**
- Modify: `c-luindex/luindex.c`
- Delete: `c-luindex/tokenizer.c`
- Delete: `c-luindex/test_tokenizer_main.c`
- Modify: `c-luindex/Makefile`
- Modify: `c-luindex/CMakeLists.txt`

- [ ] **Step 1: Replace tokenize() call in `luindex.c`**

Find the existing `TokenList *tokens = tokenize(doc->body);` block (around line 173). Replace with:

```c
#include "std_analyzer.h"
#include "token_stream.h"
/* … */
/* Hoist analyzer creation out of the doc loop so it's created once per run. */
static StandardAnalyzer *g_analyzer = NULL;

/* in main(), before the iteration loop: */
g_analyzer = std_analyzer_new();

/* in the document loop, replacing tokenize/…/token_list_free: */
TokenStream *ts = std_analyzer_token_stream(g_analyzer, doc->body,
                                            (int32_t)strlen(doc->body));
index_add_document_stream(idx, doc_id, ts);
ts->close(ts);

/* after the iteration loop: */
std_analyzer_free(g_analyzer);
```

- [ ] **Step 2: Delete the old tokenizer files**

```bash
git rm c-luindex/tokenizer.c c-luindex/test_tokenizer_main.c
```

- [ ] **Step 3: Update `Makefile`**

Replace the `SRCS` and `TESTS` lines:

```make
SRCS = luindex.c index.c writer.c input.c norms.c alloc_track.c \
       lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c \
       token_stream.c std_tokenizer_impl.c std_tokenizer.c lowercase_filter.c std_analyzer.c

TESTS = test_input_main test_lucene_chars_main test_char_term_attr_main \
        test_token_stream_main test_index_main test_writer_main test_norms_main \
        test_tokenstream_dump_main
```

Drop the `test_tokenizer_main` rule. Update `test_index_main` and `test_writer_main` rules to link `std_analyzer.c` and friends instead of `tokenizer.c`:

```make
test_index_main: test_index_main.c index.c $(AT) luindex.h std_analyzer.c std_tokenizer.c std_tokenizer_impl.c lowercase_filter.c lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c token_stream.c
	$(CC) $(CFLAGS) -o $@ test_index_main.c index.c $(AT) std_analyzer.c std_tokenizer.c std_tokenizer_impl.c lowercase_filter.c lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c token_stream.c $(LDFLAGS)

test_writer_main: test_writer_main.c writer.c index.c norms.c $(AT) luindex.h std_analyzer.c std_tokenizer.c std_tokenizer_impl.c lowercase_filter.c lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c token_stream.c
	$(CC) $(CFLAGS) -o $@ test_writer_main.c writer.c index.c norms.c $(AT) std_analyzer.c std_tokenizer.c std_tokenizer_impl.c lowercase_filter.c lucene_chars.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c token_stream.c $(LDFLAGS)
```

- [ ] **Step 4: Update `test_index_main.c` and `test_writer_main.c`**

These previously used `tokenize()` + `index_add_document`. Replace with:

```c
#include "std_analyzer.h"
#include "token_stream.h"
/* … */
StandardAnalyzer *an = std_analyzer_new();
TokenStream *ts = std_analyzer_token_stream(an, body, (int32_t)strlen(body));
index_add_document_stream(idx, doc_id, ts);
ts->close(ts);
std_analyzer_free(an);
```

- [ ] **Step 5: Update `CMakeLists.txt`**

Read it first:

```bash
sed -n '1,80p' benchmarks/c-luindex/CMakeLists.txt
```

Adjust the `add_executable(luindex …)` source list the same way `Makefile`'s `SRCS` changed. Remove `tokenizer.c`. Add the ten new `.c` files.

- [ ] **Step 6: Build and run all tests**

```bash
cd benchmarks/c-luindex && make clean && make && make test
```

Expected: all tests pass (including `test_tokenstream_dump_main`, which was exercised in M1–M5).

- [ ] **Step 7: Run end-to-end luindex**

```bash
cd benchmarks/c-luindex
make setup-data 2>/dev/null || true
./luindex -s small --alloc-stats
```

Expected: runs to completion, prints allocation stats. Document count and `tokens_generated` should be similar to before (small perturbation only from different tokenization).

- [ ] **Step 8: Commit (M6 gate)**

```bash
git add -A c-luindex/
git commit -m "refactor(c-luindex): replace tokenizer.c with Lucene-transliterated chain"
```

### Task 20: Update allocation baselines in equivalence test

**Files:**
- Modify: `c-luindex/test_luindex_equivalence.py`

- [ ] **Step 1: Re-run the C allocation stats and record**

```bash
cd benchmarks/c-luindex
./luindex --linedoc data/wikipedia-linedoc-small.dat --alloc-stats --dump-terms /tmp/c_terms.tsv > /tmp/c_stats.txt
cat /tmp/c_stats.txt
```

Expected: profile shifts — fewer strdups per token, size distribution weighted more toward the mid-size buckets (term hash entries + buffer grows).

- [ ] **Step 2: Re-run Java for reference**

Use the existing `LuceneTermDumper` recipe from `VALIDATION.md` (unchanged) to confirm term counts and postings still agree.

```bash
cd benchmarks/c-luindex
java -cp ".:lib/*" LuceneTermDumper data/wikipedia-linedoc-small.dat /tmp/j_terms.tsv /tmp/j_stats.json
```

Then check the pure-alpha overlap as before — it should be 100% (was 99.9%).

```bash
tail -n +2 /tmp/c_terms.tsv | awk -F'\t' '$1 ~ /^[a-zA-Z]+$/' | cut -f1 | sort > /tmp/c_alpha.txt
tail -n +2 /tmp/j_terms.tsv | awk -F'\t' '$1 ~ /^[a-zA-Z]+$/' | cut -f1 | sort > /tmp/j_alpha.txt
wc -l /tmp/c_alpha.txt /tmp/j_alpha.txt
comm -12 /tmp/c_alpha.txt /tmp/j_alpha.txt | wc -l
```

Expected: all three counts equal — 100% alpha overlap. If not, re-check term extraction and lowercase paths.

- [ ] **Step 3: Update `test_luindex_equivalence.py` baselines**

Open `c-luindex/test_luindex_equivalence.py` and locate the assertions with numeric thresholds (alloc counts, size-distribution buckets, etc.). Update them to match the new numbers from Step 1. Keep relative tolerances (e.g. ±5%) rather than absolute equalities where the script originally did so.

Add a comment above the updated thresholds: `# Baselines updated 2026-04-22 after Lucene transliteration (see 2026-04-22-c-luindex-lucene-transliteration-design.md).`

- [ ] **Step 4: Run the equivalence test — expect PASS**

```bash
cd benchmarks/c-luindex && make test-equivalence
```

Expected: pass.

- [ ] **Step 5: Commit**

```bash
git add c-luindex/test_luindex_equivalence.py
git commit -m "test(c-luindex): update equivalence baselines for new allocation shape"
```

---

## Milestone 7 — Full-Sweep Validation + Doc Refresh

### Task 21: Default-corpus diff + perf sweep on Linux host

- [ ] **Step 1: Build DaCapo default line-doc**

```bash
cd benchmarks/c-luindex
ls data/wikipedia-linedoc-default.dat || {
    unzip -o ../dacapo-23.11-MR2-chopin.jar dat/wikipedia-linedoc-default.dat -d data/
    mv data/dat/wikipedia-linedoc-default.dat data/
}
```

- [ ] **Step 2: Run full-corpus diff (slow)**

```bash
cd benchmarks/c-luindex
python3 test_tokenstream_equivalence.py data/wikipedia-linedoc-default.dat all
```

Expected: `EQUIVALENCE OK — all: data/wikipedia-linedoc-default.dat`. Runtime minutes to tens of minutes.

If divergence at default but clean at small: the default corpus hit a scanner rule the small corpus didn't. Minimise to the offending doc, add to the unit corpus, fix.

- [ ] **Step 3: Run perf harness on Linux measurement host**

SSH into the Linux host (`reference_linux_host` memory note has details). Sync the branch. Then:

```bash
cd benchmarks
python3 -m perf_harness.run_harness --benchmarks luindex --size small,default --trials 5
```

Expected: harness produces JSONL with timing + RSS. Record:
- `first_iter_seconds`, `last_iter_seconds`, peak RSS for both sizes
- `tokens_generated` from workload stats
- alloc total bytes + size distribution

- [ ] **Step 4: No commit** (numbers captured for Task 22).

### Task 22: Rewrite `VALIDATION.md`; update scorecard + `C_BENCHMARKS.md`

**Files:**
- Modify (rewrite): `c-luindex/VALIDATION.md`
- Modify: `docs/benchmark-fidelity-scorecard.md`
- Modify: `C_BENCHMARKS.md`

- [ ] **Step 1: Rewrite `c-luindex/VALIDATION.md`**

Replace from scratch. Required sections:

- Overview (scope: Lucene 9.7.0 transliteration)
- Fidelity: byte-identical `(term, start, end, type, posinc)` on unit corpus, DaCapo small + default; 100% alpha overlap; doc_count and total_freq agreement at 100%
- Verification procedure (how to re-run `test_tokenstream_equivalence.py` and `test-equivalence`)
- Allocation profile (numbers from Task 21 Step 3)
- Performance (numbers from Task 21 Step 3)
- Known residuals: none at the tokenization layer (it's byte-identical); remaining differences are in the indexing/posting path and are residual language-level (Java object headers, vtable dispatch)

Delete the stale ASCII-tokenizer and 99.9%-overlap text wholesale.

- [ ] **Step 2: Update `docs/benchmark-fidelity-scorecard.md`**

Find the luindex row and change the mechanism column from "ICU UAX#29 tokenizer" to "Lucene 9.7.0 StandardAnalyzer transliteration (byte-identical)". Update fidelity to "100% terms (byte-identical tokens)".

- [ ] **Step 3: Update `C_BENCHMARKS.md`**

Find the luindex row in the benchmarks table and update its description from "Inverted index with chained hash table, tokenizer, stop words" to "Inverted index with chained hash table + Lucene 9.7.0 StandardAnalyzer transliteration (byte-identical tokens)". Update allocation profile numbers from Task 21.

- [ ] **Step 4: Verify builds/tests still pass**

```bash
cd benchmarks/c-luindex && make clean && make && make test && make test-equivalence && make test-tokenstream-equivalence
```

Expected: everything passes.

- [ ] **Step 5: Commit (M7 gate)**

```bash
git add c-luindex/VALIDATION.md docs/benchmark-fidelity-scorecard.md C_BENCHMARKS.md
git commit -m "docs(c-luindex): refresh fidelity docs post Lucene transliteration"
```

---

## Done

After Task 22: c-luindex uses a line-for-line C transliteration of Lucene 9.7.0's `StandardAnalyzer` tokenization stack, proven byte-identical to Java Lucene on the unit corpus and on DaCapo small + default. Allocation shape no longer strdups per token; per-token work happens in a reused `CharTermAttribute` buffer.
