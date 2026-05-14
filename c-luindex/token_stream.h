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
