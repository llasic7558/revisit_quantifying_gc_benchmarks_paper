/* xml_parser.c — namespace-aware SAX-style XML parser.
 *
 * Forked structurally from c-xalan/xml_parser.c but extended with:
 *   - namespace stack with prefix→URI resolution
 *   - canonical NS_URI interning so downstream code can compare by pointer
 *   - entity decoding for &amp; &lt; &gt; &quot; &apos; &#NN; &#xNN;
 */

#include "xml_parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

/* String arena: bump-allocated, freed at parser teardown. */
typedef struct str_arena {
    char  *buf;
    size_t len;
    size_t cap;
} str_arena_t;

/* Namespace binding stack frame. */
typedef struct ns_binding {
    const char *prefix;   /* interned, "" for default */
    const char *uri;      /* interned canonical */
} ns_binding_t;

typedef struct ns_frame {
    size_t base;   /* index into bindings[] of first binding for this element */
    size_t count;  /* number of bindings introduced by this element */
} ns_frame_t;

typedef struct parser {
    const char *src;
    size_t      src_len;
    size_t      pos;
    int         line, col;

    /* Output handler */
    xml_handler_fn handler;
    void          *handler_ctx;

    /* Interned strings (linked list of arenas, never moved) */
    str_arena_t *arenas;
    size_t       n_arenas;
    size_t       cap_arenas;

    /* Namespace stack */
    ns_binding_t *bindings;
    size_t        n_bindings;
    size_t        cap_bindings;
    ns_frame_t   *frames;
    size_t        n_frames;
    size_t        cap_frames;

    /* Attribute scratch buffer for the current START_ELEM */
    xml_attr_t  *attrs;
    size_t       n_attrs;
    size_t       cap_attrs;

    /* Text accumulator for whitespace/CDATA runs */
    char        *text_buf;
    size_t       text_len;
    size_t       text_cap;

    /* Error reporting */
    error_context_t *ec;
} parser_t;

/* Forward decls */
static const char *intern(parser_t *p, const char *s, size_t len);
static const char *canonical_ns(parser_t *p, const char *uri);
static void parser_free(parser_t *p);

/* ---- Implementation begins below in subsequent sub-steps. ---- */

/* ====================================================================== */
/* String arena                                                            */
/* ====================================================================== */

#define ARENA_DEFAULT_CAP 4096

static int arena_grow(parser_t *p) {
    if (p->n_arenas == p->cap_arenas) {
        size_t new_cap = p->cap_arenas ? p->cap_arenas * 2 : 4;
        str_arena_t *na = TRACKED_REALLOC(p->arenas, new_cap * sizeof(*na));
        if (!na) return -1;
        p->arenas = na;
        p->cap_arenas = new_cap;
    }
    str_arena_t *a = &p->arenas[p->n_arenas++];
    a->cap = ARENA_DEFAULT_CAP;
    a->len = 0;
    a->buf = TRACKED_MALLOC(a->cap);
    if (!a->buf) return -1;
    return 0;
}

/* Allocate `n` bytes from the most recent arena, growing if needed. */
static char *arena_alloc(parser_t *p, size_t n) {
    if (n == 0) n = 1;
    if (p->n_arenas == 0 || p->arenas[p->n_arenas - 1].len + n > p->arenas[p->n_arenas - 1].cap) {
        size_t need = n > ARENA_DEFAULT_CAP ? n : ARENA_DEFAULT_CAP;
        if (p->n_arenas == p->cap_arenas) {
            size_t new_cap = p->cap_arenas ? p->cap_arenas * 2 : 4;
            str_arena_t *na = TRACKED_REALLOC(p->arenas, new_cap * sizeof(*na));
            if (!na) return NULL;
            p->arenas = na;
            p->cap_arenas = new_cap;
        }
        str_arena_t *a = &p->arenas[p->n_arenas++];
        a->cap = need;
        a->len = 0;
        a->buf = TRACKED_MALLOC(a->cap);
        if (!a->buf) return NULL;
    }
    str_arena_t *a = &p->arenas[p->n_arenas - 1];
    char *out = a->buf + a->len;
    a->len += n;
    return out;
}

/* Linear-search intern. For Phase 1 the input scale is small enough that
 * O(n) lookup is fine; if profiling shows this dominates we'll add a hash
 * table in Phase 2. */
static const char *intern(parser_t *p, const char *s, size_t len) {
    /* Walk every arena slot for an existing copy. */
    for (size_t i = 0; i < p->n_arenas; i++) {
        const str_arena_t *a = &p->arenas[i];
        size_t off = 0;
        while (off < a->len) {
            const char *cand = a->buf + off;
            size_t clen = strlen(cand);
            if (clen == len && memcmp(cand, s, len) == 0) return cand;
            off += clen + 1;
        }
    }
    char *dst = arena_alloc(p, len + 1);
    if (!dst) return NULL;
    memcpy(dst, s, len);
    dst[len] = '\0';
    return dst;
}

static const char *canonical_ns(parser_t *p, const char *uri) {
    if (!uri || !*uri) return intern(p, "", 0);
    if (strcmp(uri, XML_NS_FO) == 0)  return intern(p, XML_NS_FO,  strlen(XML_NS_FO));
    if (strcmp(uri, XML_NS_SVG) == 0) return intern(p, XML_NS_SVG, strlen(XML_NS_SVG));
    if (strcmp(uri, XML_NS_XML) == 0) return intern(p, XML_NS_XML, strlen(XML_NS_XML));
    return intern(p, uri, strlen(uri));
}

/* ====================================================================== */
/* Namespace stack                                                         */
/* ====================================================================== */

static int ns_push_frame(parser_t *p) {
    if (p->n_frames == p->cap_frames) {
        size_t nc = p->cap_frames ? p->cap_frames * 2 : 16;
        ns_frame_t *nf = TRACKED_REALLOC(p->frames, nc * sizeof(*nf));
        if (!nf) return -1;
        p->frames = nf;
        p->cap_frames = nc;
    }
    p->frames[p->n_frames].base = p->n_bindings;
    p->frames[p->n_frames].count = 0;
    p->n_frames++;
    return 0;
}

static void ns_pop_frame(parser_t *p) {
    if (p->n_frames == 0) return;
    p->n_frames--;
    p->n_bindings = p->frames[p->n_frames].base;
}

static int ns_bind(parser_t *p, const char *prefix, const char *uri) {
    if (p->n_bindings == p->cap_bindings) {
        size_t nc = p->cap_bindings ? p->cap_bindings * 2 : 32;
        ns_binding_t *nb = TRACKED_REALLOC(p->bindings, nc * sizeof(*nb));
        if (!nb) return -1;
        p->bindings = nb;
        p->cap_bindings = nc;
    }
    p->bindings[p->n_bindings].prefix = prefix;
    p->bindings[p->n_bindings].uri = uri;
    p->n_bindings++;
    if (p->n_frames > 0) p->frames[p->n_frames - 1].count++;
    return 0;
}

/* Lookup the URI for a given prefix by walking the binding stack from the
 * top. Returns interned "" if no binding is found. */
static const char *ns_lookup(parser_t *p, const char *prefix) {
    for (size_t i = p->n_bindings; i-- > 0; ) {
        if (strcmp(p->bindings[i].prefix, prefix) == 0) {
            return p->bindings[i].uri;
        }
    }
    return intern(p, "", 0);
}

/* ====================================================================== */
/* Character helpers and entity decoding                                  */
/* ====================================================================== */

static int peek(parser_t *p)        { return p->pos < p->src_len ? (unsigned char)p->src[p->pos] : -1; }
static int peek_at(parser_t *p, size_t off) { return p->pos + off < p->src_len ? (unsigned char)p->src[p->pos + off] : -1; }

static int advance(parser_t *p) {
    if (p->pos >= p->src_len) return -1;
    int c = (unsigned char)p->src[p->pos++];
    if (c == '\n') { p->line++; p->col = 1; } else { p->col++; }
    return c;
}

static int starts_with(parser_t *p, const char *s) {
    size_t n = strlen(s);
    if (p->pos + n > p->src_len) return 0;
    return memcmp(p->src + p->pos, s, n) == 0;
}

static void skip_ws(parser_t *p) {
    while (p->pos < p->src_len) {
        int c = peek(p);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') advance(p);
        else break;
    }
}

/* Decode a single XML entity starting at `&`. Returns the decoded codepoint
 * via *out_cp and advances p->pos past the entity. Returns -1 on error. */
static int decode_entity(parser_t *p, uint32_t *out_cp) {
    if (advance(p) != '&') return -1;  /* consume & */
    if (peek(p) == '#') {
        advance(p);
        int base = 10;
        if (peek(p) == 'x' || peek(p) == 'X') { base = 16; advance(p); }
        uint32_t v = 0;
        int any = 0;
        while (p->pos < p->src_len) {
            int c = peek(p);
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (base == 16 && c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (base == 16 && c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else break;
            v = v * (uint32_t)base + (uint32_t)d;
            any = 1;
            advance(p);
        }
        if (!any || advance(p) != ';') return -1;
        *out_cp = v;
        return 0;
    }
    /* Named entity: amp lt gt quot apos */
    char name[8];
    size_t n = 0;
    while (p->pos < p->src_len && n < sizeof(name) - 1) {
        int c = peek(p);
        if (c == ';') break;
        if (c < 0) return -1;
        if (!isalpha((unsigned char)c)) return -1;
        name[n++] = (char)c;
        advance(p);
    }
    name[n] = '\0';
    if (advance(p) != ';') return -1;
    if (!strcmp(name, "amp"))  { *out_cp = '&'; return 0; }
    if (!strcmp(name, "lt"))   { *out_cp = '<'; return 0; }
    if (!strcmp(name, "gt"))   { *out_cp = '>'; return 0; }
    if (!strcmp(name, "quot")) { *out_cp = '"'; return 0; }
    if (!strcmp(name, "apos")) { *out_cp = '\''; return 0; }
    return -1;  /* unknown named entity */
}

/* Append a Unicode codepoint as UTF-8 to a growable buffer. */
static int buf_append_cp(char **buf, size_t *len, size_t *cap, uint32_t cp) {
    if (*len + 4 >= *cap) {
        size_t nc = *cap ? *cap * 2 : 64;
        while (*len + 4 >= nc) nc *= 2;
        char *nb = TRACKED_REALLOC(*buf, nc);
        if (!nb) return -1;
        *buf = nb;
        *cap = nc;
    }
    if (cp < 0x80) {
        (*buf)[(*len)++] = (char)cp;
    } else if (cp < 0x800) {
        (*buf)[(*len)++] = (char)(0xC0 | (cp >> 6));
        (*buf)[(*len)++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        (*buf)[(*len)++] = (char)(0xE0 | (cp >> 12));
        (*buf)[(*len)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        (*buf)[(*len)++] = (char)(0x80 | (cp & 0x3F));
    } else {
        (*buf)[(*len)++] = (char)(0xF0 | (cp >> 18));
        (*buf)[(*len)++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        (*buf)[(*len)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        (*buf)[(*len)++] = (char)(0x80 | (cp & 0x3F));
    }
    return 0;
}

static int buf_append_byte(char **buf, size_t *len, size_t *cap, char c) {
    if (*len + 1 >= *cap) {
        size_t nc = *cap ? *cap * 2 : 64;
        char *nb = TRACKED_REALLOC(*buf, nc);
        if (!nb) return -1;
        *buf = nb;
        *cap = nc;
    }
    (*buf)[(*len)++] = c;
    return 0;
}

/* ====================================================================== */
/* Name and attribute parsing                                             */
/* ====================================================================== */

/* Read a Name (production [5]) into a freshly interned string and return
 * it. Sets *prefix and *local to the colon-split halves; both are interned
 * pointers, prefix is "" if no colon. */
static const char *read_qname(parser_t *p, const char **prefix, const char **local) {
    size_t start = p->pos;
    int colon_at = -1;
    while (p->pos < p->src_len) {
        int c = peek(p);
        if (c == ':') { if (colon_at < 0) colon_at = (int)p->pos; advance(p); continue; }
        if (isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.') { advance(p); continue; }
        break;
    }
    size_t end = p->pos;
    const char *full = intern(p, p->src + start, end - start);
    if (colon_at >= 0) {
        size_t plen = (size_t)colon_at - start;
        *prefix = intern(p, p->src + start, plen);
        size_t llen = end - (size_t)colon_at - 1;
        *local = intern(p, p->src + colon_at + 1, llen);
    } else {
        *prefix = intern(p, "", 0);
        *local = full;
    }
    return full;
}

/* Read an attribute value (quoted string with entities). Returns an
 * interned string. */
static const char *read_attr_value(parser_t *p) {
    int q = peek(p);
    if (q != '"' && q != '\'') return NULL;
    advance(p);
    char  *buf = NULL;
    size_t len = 0, cap = 0;
    int closed = 0;
    while (p->pos < p->src_len) {
        int c = peek(p);
        if (c == q) { advance(p); closed = 1; break; }
        if (c == '&') {
            uint32_t cp;
            if (decode_entity(p, &cp) < 0) { TRACKED_FREE(buf); return NULL; }
            if (buf_append_cp(&buf, &len, &cap, cp) < 0) { TRACKED_FREE(buf); return NULL; }
        } else {
            if (buf_append_byte(&buf, &len, &cap, (char)c) < 0) { TRACKED_FREE(buf); return NULL; }
            advance(p);
        }
    }
    if (!closed) { TRACKED_FREE(buf); return NULL; }
    const char *interned = intern(p, buf ? buf : "", len);
    TRACKED_FREE(buf);
    return interned;
}

/* ====================================================================== */
/* Element / text / comment / driver                                       */
/* ====================================================================== */

static void emit(parser_t *p, const xml_event_t *ev) {
    if (p->handler) p->handler(p->handler_ctx, ev);
}

static void flush_text(parser_t *p) {
    if (p->text_len == 0) return;
    /* Intern the accumulated text so the pointer is arena-stable and
     * null-terminated.  This lets callers safely use ev->text as a C string
     * for the lifetime of the parse call (same guarantee as all other
     * interned strings). */
    const char *interned = intern(p, p->text_buf, p->text_len);
    if (!interned) { p->text_len = 0; return; }
    xml_event_t ev = {0};
    ev.kind = XML_EV_TEXT;
    ev.text = interned;
    ev.text_len = p->text_len;
    ev.line = p->line;
    ev.col = p->col;
    emit(p, &ev);
    p->text_len = 0;
}

static int parse_start_or_empty(parser_t *p) {
    /* p->pos points just after '<'. */
    const char *prefix, *local;
    read_qname(p, &prefix, &local);

    /* Two-pass attribute parse: first collect xmlns declarations, then resolve
     * the element name and remaining attributes against the new bindings. */
    if (ns_push_frame(p) < 0) return -1;
    p->n_attrs = 0;

    /* Temporary scratch for non-ns attributes (resolved after ns bindings collected). */
    typedef struct { const char *raw_prefix, *raw_local, *raw_value; } pending_t;
    pending_t *pend = NULL;
    size_t n_pend = 0, cap_pend = 0;

    int empty = 0;
    for (;;) {
        skip_ws(p);
        int c = peek(p);
        if (c == '/') { advance(p); if (peek(p) != '>') { TRACKED_FREE(pend); return -1; } advance(p); empty = 1; break; }
        if (c == '>') { advance(p); break; }
        if (c < 0)    { TRACKED_FREE(pend); return -1; }

        const char *aprefix, *alocal;
        read_qname(p, &aprefix, &alocal);
        skip_ws(p);
        if (peek(p) != '=') { TRACKED_FREE(pend); return -1; }
        advance(p);
        skip_ws(p);
        const char *avalue = read_attr_value(p);
        if (!avalue) { TRACKED_FREE(pend); return -1; }

        /* xmlns declarations: "xmlns" → default, "xmlns:foo" → prefix foo */
        if (strcmp(aprefix, "") == 0 && strcmp(alocal, "xmlns") == 0) {
            if (ns_bind(p, intern(p, "", 0), canonical_ns(p, avalue)) < 0) { TRACKED_FREE(pend); return -1; }
        } else if (strcmp(aprefix, "xmlns") == 0) {
            if (ns_bind(p, alocal, canonical_ns(p, avalue)) < 0) { TRACKED_FREE(pend); return -1; }
        } else {
            if (n_pend == cap_pend) {
                size_t nc = cap_pend ? cap_pend * 2 : 8;
                pending_t *np = TRACKED_REALLOC(pend, nc * sizeof(*np));
                if (!np) { TRACKED_FREE(pend); return -1; }
                pend = np; cap_pend = nc;
            }
            pend[n_pend].raw_prefix = aprefix;
            pend[n_pend].raw_local = alocal;
            pend[n_pend].raw_value = avalue;
            n_pend++;
        }
    }

    /* Resolve element NS. */
    const char *elem_ns = ns_lookup(p, prefix);

    /* Resolve pending attribute namespaces. */
    if (n_pend > p->cap_attrs) {
        xml_attr_t *na = TRACKED_REALLOC(p->attrs, n_pend * sizeof(*na));
        if (!na) { TRACKED_FREE(pend); return -1; }
        p->attrs = na;
        p->cap_attrs = n_pend;
    }
    for (size_t i = 0; i < n_pend; i++) {
        p->attrs[i].ns_uri = pend[i].raw_prefix[0] ? ns_lookup(p, pend[i].raw_prefix) : intern(p, "", 0);
        p->attrs[i].local_name = pend[i].raw_local;
        p->attrs[i].value = pend[i].raw_value;
    }
    p->n_attrs = n_pend;
    TRACKED_FREE(pend);

    /* Emit START_ELEM */
    flush_text(p);
    xml_event_t ev = {0};
    ev.kind = XML_EV_START_ELEM;
    ev.ns_uri = elem_ns;
    ev.local_name = local;
    ev.attrs = p->attrs;
    ev.n_attrs = p->n_attrs;
    ev.line = p->line;
    ev.col = p->col;
    emit(p, &ev);

    if (empty) {
        xml_event_t ev2 = {0};
        ev2.kind = XML_EV_END_ELEM;
        ev2.ns_uri = elem_ns;
        ev2.local_name = local;
        ev2.line = p->line;
        ev2.col = p->col;
        emit(p, &ev2);
        ns_pop_frame(p);
    }
    return 0;
}

static int parse_end(parser_t *p) {
    /* p->pos points just after "</". */
    const char *prefix, *local;
    read_qname(p, &prefix, &local);
    skip_ws(p);
    if (peek(p) != '>') return -1;
    advance(p);

    flush_text(p);
    const char *uri = ns_lookup(p, prefix);
    xml_event_t ev = {0};
    ev.kind = XML_EV_END_ELEM;
    ev.ns_uri = uri;
    ev.local_name = local;
    ev.line = p->line;
    ev.col = p->col;
    emit(p, &ev);

    ns_pop_frame(p);
    return 0;
}

static int parse_comment(parser_t *p) {
    /* Already past "<!--". */
    while (p->pos + 2 < p->src_len) {
        if (p->src[p->pos] == '-' && p->src[p->pos + 1] == '-' && p->src[p->pos + 2] == '>') {
            p->pos += 3; p->col += 3;
            return 0;
        }
        advance(p);
    }
    return -1;
}

static int parse_pi(parser_t *p) {
    /* Already past "<?". Just skip until "?>". */
    while (p->pos + 1 < p->src_len) {
        if (p->src[p->pos] == '?' && p->src[p->pos + 1] == '>') {
            p->pos += 2; p->col += 2;
            return 0;
        }
        advance(p);
    }
    return -1;
}

static int parse_doctype(parser_t *p) {
    /* Skip until matching '>'. Does not handle internal subsets in Phase 1. */
    int depth = 1;
    while (p->pos < p->src_len && depth > 0) {
        int c = advance(p);
        if (c == '<') depth++;
        else if (c == '>') depth--;
    }
    return depth == 0 ? 0 : -1;
}

static int parse_cdata(parser_t *p) {
    /* Already past "<![CDATA[". */
    while (p->pos + 2 < p->src_len) {
        if (p->src[p->pos] == ']' && p->src[p->pos + 1] == ']' && p->src[p->pos + 2] == '>') {
            p->pos += 3; p->col += 3;
            return 0;
        }
        if (buf_append_byte(&p->text_buf, &p->text_len, &p->text_cap, p->src[p->pos]) < 0) return -1;
        advance(p);
    }
    return -1;
}

static int parse_text_run(parser_t *p) {
    while (p->pos < p->src_len) {
        int c = peek(p);
        if (c == '<') break;
        if (c == '&') {
            uint32_t cp;
            if (decode_entity(p, &cp) < 0) return -1;
            if (buf_append_cp(&p->text_buf, &p->text_len, &p->text_cap, cp) < 0) return -1;
        } else {
            if (buf_append_byte(&p->text_buf, &p->text_len, &p->text_cap, (char)c) < 0) return -1;
            advance(p);
        }
    }
    return 0;
}

static fop_status_t parse_document(parser_t *p) {
    /* Pre-bind the implicit `xml` prefix per XML Namespaces 1.0. This binding
     * lives in a root frame that is never popped; it applies to every element. */
    if (ns_push_frame(p) < 0) {
        fop_set_error(p->ec, FOP_ERR_OOM, "xml_parse", p->line, p->col, "ns frame alloc");
        return FOP_ERR_OOM;
    }
    if (ns_bind(p, intern(p, "xml", 3), intern(p, XML_NS_XML, strlen(XML_NS_XML))) < 0) {
        fop_set_error(p->ec, FOP_ERR_OOM, "xml_parse", p->line, p->col, "ns bind alloc");
        return FOP_ERR_OOM;
    }

    /* Optional XML declaration */
    if (starts_with(p, "<?xml")) {
        if (parse_pi(p) < 0) {
            fop_set_error(p->ec, FOP_ERR_XML_SYNTAX, "xml_parse", p->line, p->col, "bad XML decl");
            return FOP_ERR_XML_SYNTAX;
        }
    }

    while (p->pos < p->src_len) {
        if (peek(p) == '<') {
            if (starts_with(p, "<!--")) {
                p->pos += 4; p->col += 4;
                if (parse_comment(p) < 0) {
                    fop_set_error(p->ec, FOP_ERR_XML_SYNTAX, "xml_parse", p->line, p->col, "unterminated comment");
                    return FOP_ERR_XML_SYNTAX;
                }
            } else if (starts_with(p, "<![CDATA[")) {
                p->pos += 9; p->col += 9;
                if (parse_cdata(p) < 0) {
                    fop_set_error(p->ec, FOP_ERR_XML_SYNTAX, "xml_parse", p->line, p->col, "unterminated CDATA");
                    return FOP_ERR_XML_SYNTAX;
                }
            } else if (starts_with(p, "<!DOCTYPE")) {
                p->pos += 9; p->col += 9;
                if (parse_doctype(p) < 0) {
                    fop_set_error(p->ec, FOP_ERR_XML_SYNTAX, "xml_parse", p->line, p->col, "bad DOCTYPE");
                    return FOP_ERR_XML_SYNTAX;
                }
            } else if (starts_with(p, "<?")) {
                p->pos += 2; p->col += 2;
                if (parse_pi(p) < 0) {
                    fop_set_error(p->ec, FOP_ERR_XML_SYNTAX, "xml_parse", p->line, p->col, "unterminated PI");
                    return FOP_ERR_XML_SYNTAX;
                }
            } else if (starts_with(p, "</")) {
                p->pos += 2; p->col += 2;
                if (parse_end(p) < 0) {
                    fop_set_error(p->ec, FOP_ERR_XML_SYNTAX, "xml_parse", p->line, p->col, "bad end-element");
                    return FOP_ERR_XML_SYNTAX;
                }
            } else {
                advance(p); /* consume '<' */
                if (parse_start_or_empty(p) < 0) {
                    fop_set_error(p->ec, FOP_ERR_XML_SYNTAX, "xml_parse", p->line, p->col, "bad start-element");
                    return FOP_ERR_XML_SYNTAX;
                }
            }
        } else {
            if (parse_text_run(p) < 0) {
                fop_set_error(p->ec, FOP_ERR_XML_SYNTAX, "xml_parse", p->line, p->col, "bad text");
                return FOP_ERR_XML_SYNTAX;
            }
        }
    }
    flush_text(p);
    return FOP_OK;
}

/* ====================================================================== */
/* Public API                                                              */
/* ====================================================================== */

static void parser_init(parser_t *p, const char *buf, size_t len,
                        xml_handler_fn h, void *ctx, error_context_t *ec) {
    memset(p, 0, sizeof(*p));
    p->src = buf;
    p->src_len = len;
    p->line = 1;
    p->col = 1;
    p->handler = h;
    p->handler_ctx = ctx;
    p->ec = ec;
}

static void parser_free(parser_t *p) {
    for (size_t i = 0; i < p->n_arenas; i++) TRACKED_FREE(p->arenas[i].buf);
    TRACKED_FREE(p->arenas);
    TRACKED_FREE(p->bindings);
    TRACKED_FREE(p->frames);
    TRACKED_FREE(p->attrs);
    TRACKED_FREE(p->text_buf);
}

fop_status_t xml_parse_buffer(const char *buf, size_t len,
                              xml_handler_fn handler, void *ctx,
                              error_context_t *ec) {
    parser_t p;
    parser_init(&p, buf, len, handler, ctx, ec);
    fop_status_t st = parse_document(&p);
    parser_free(&p);
    return st;
}

fop_status_t xml_parse_file(const char *path,
                            xml_handler_fn handler, void *ctx,
                            error_context_t *ec) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fop_set_error(ec, FOP_ERR_IO, "xml_parse", 0, 0, "fopen %s: %s", path, strerror(errno));
        return FOP_ERR_IO;
    }
    if (fseek(f, 0, SEEK_END) < 0) { fclose(f); return FOP_ERR_IO; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return FOP_ERR_IO; }
    rewind(f);
    char *buf = TRACKED_MALLOC((size_t)sz + 1);
    if (!buf) { fclose(f); return FOP_ERR_OOM; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { TRACKED_FREE(buf); return FOP_ERR_IO; }
    buf[sz] = '\0';
    fop_status_t st = xml_parse_buffer(buf, (size_t)sz, handler, ctx, ec);
    TRACKED_FREE(buf);
    return st;
}
