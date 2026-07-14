#ifndef XALAN_H
#define XALAN_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>

/* ── DOM Node ────────────────────────────────────────────────────── */

typedef enum {
    NODE_DOCUMENT, NODE_ELEMENT, NODE_TEXT, NODE_ATTRIBUTE
} NodeType;

typedef struct DOMNode {
    NodeType         type;
    char            *name;          /* tag name or attr name */
    char            *value;         /* text content or attr value */
    struct DOMNode  *parent;
    struct DOMNode  *first_child;
    struct DOMNode  *last_child;
    struct DOMNode  *next_sibling;
    struct DOMNode  *attrs;         /* linked list of NODE_ATTRIBUTE */
    int              num_children;
    int              node_id;       /* monotonic ID for generate-id() */
} DOMNode;

/* ── ID Index (for XPath id() function) ─────────────────────────── */

#define ID_INDEX_BUCKETS 1024

typedef struct IdEntry {
    char *id;
    DOMNode *node;
    struct IdEntry *next;
} IdEntry;

typedef struct {
    IdEntry *buckets[ID_INDEX_BUCKETS];
} IdIndex;

IdIndex *id_index_create(void);
void     id_index_insert(IdIndex *idx, const char *id, DOMNode *node);
DOMNode *id_index_lookup(const IdIndex *idx, const char *id);
void     id_index_free(IdIndex *idx);
void     generate_id_str(const DOMNode *node, char *buf, int bufsize);
void     build_id_index(DOMNode *node, IdIndex *idx);

/* ── Variable/Parameter Scoping ─────────────────────────────────── */

typedef struct VarBinding {
    char *name;
    char *string_value;
    DOMNode *node_value;
    struct VarBinding *next;
} VarBinding;

typedef struct VarScope {
    VarBinding *bindings;
    struct VarScope *parent;
} VarScope;

VarScope   *var_scope_push(VarScope *parent);
void        var_scope_pop(VarScope *scope);
void        var_scope_set(VarScope *scope, const char *name, const char *value);
void        var_scope_set_node(VarScope *scope, const char *name, DOMNode *node);
const char *var_scope_get_string(const VarScope *scope, const char *name);
DOMNode    *var_scope_get_node(const VarScope *scope, const char *name);

/* ── XPath Evaluator ────────────────────────────────────────────── */

typedef struct {
    DOMNode **nodes;
    int count;
    int capacity;
} XPathNodeSet;

typedef struct {
    const DOMNode *context_node;
    int context_position;     /* 1-based */
    int context_size;         /* size of current iteration */
    const IdIndex *ids;
    const VarScope *vars;     /* variable/parameter scope chain */
} XPathContext;

/* xpath.c */
XPathNodeSet *xpath_nodeset_create(void);
XPathNodeSet *xpath_eval_nodeset(const char *expr, const XPathContext *xctx);
char         *xpath_eval_string(const char *expr, const XPathContext *xctx);
int           xpath_eval_boolean(const char *expr, const XPathContext *xctx);
double        xpath_eval_number(const char *expr, const XPathContext *xctx);
void          xpath_nodeset_free(XPathNodeSet *ns);

/* ── XSLT Instruction Types ─────────────────────────────────────── */

typedef enum {
    XSL_TEMPLATE, XSL_APPLY_TEMPLATES, XSL_VALUE_OF,
    XSL_FOR_EACH, XSL_IF, XSL_CHOOSE, XSL_WHEN,
    XSL_OTHERWISE, XSL_TEXT, XSL_ATTRIBUTE, XSL_ELEMENT,
    XSL_CALL_TEMPLATE, XSL_PARAM, XSL_WITH_PARAM,
    XSL_VARIABLE, XSL_COPY, XSL_NUMBER, XSL_MESSAGE,
    XSL_LITERAL
} XslType;

typedef struct XslNode {
    XslType          type;
    char            *name;          /* match, name, select depending on type */
    char            *value;         /* test expr, literal text, etc */
    char            *select;        /* select attribute */
    struct XslNode  *children;      /* child instructions */
    struct XslNode  *next;          /* sibling instructions */
    struct XslNode  *attrs;         /* XSL_ATTRIBUTE children for literal elements */
} XslNode;

typedef struct {
    char    *match;
    char    *name;         /* for call-template */
    char    *mode;         /* NULL = default mode */
    XslNode *body;
    XslNode *params;       /* xsl:param children */
} XslTemplate;

/* Template index: element name → list of template indices for O(1) lookup */
#define TMPL_INDEX_BUCKETS 256

typedef struct TmplIndexEntry {
    int template_idx;
    struct TmplIndexEntry *next;
} TmplIndexEntry;

typedef struct {
    TmplIndexEntry *buckets[TMPL_INDEX_BUCKETS];
} TmplIndex;

typedef struct {
    XslTemplate *templates;
    int          num_templates;
    int          capacity;
    TmplIndex    name_index;     /* element name → template indices */
    int         *wildcard_idxs;  /* template indices that match "*" */
    int          num_wildcards;
} Stylesheet;

/* ── String buffer for output ────────────────────────────────────── */

typedef struct {
    char  *data;
    int    len;
    int    cap;
} StrBuf;

/* ── Function Prototypes ─────────────────────────────────────────── */

/* xml_parser.c */
DOMNode *xml_parse(const char *text);
void     dom_free(DOMNode *node);
DOMNode *dom_create_node(NodeType type, const char *name, const char *value);
void     dom_append_child(DOMNode *parent, DOMNode *child);
const char *dom_get_attr(const DOMNode *node, const char *name);
char    *dom_text_content(const DOMNode *node);

/* xsl_parser.c */
Stylesheet *xsl_parse(const char *text);
void        xsl_free(Stylesheet *ss);

/* xsl_transform.c */
DOMNode *xsl_transform(const DOMNode *doc, const Stylesheet *ss, const IdIndex *ids);

/* xml_serialize.c */
char *xml_serialize(const DOMNode *node);

/* libxslt compatibility backend */
typedef struct LibxsltStylesheet LibxsltStylesheet;
int                xalan_libxslt_available(void);
LibxsltStylesheet *xalan_libxslt_load_stylesheet(const char *xsl_path);
char              *xalan_libxslt_transform_to_string(LibxsltStylesheet *stylesheet,
                                                     const char *xml_path,
                                                     int *out_len);
void               xalan_libxslt_free_stylesheet(LibxsltStylesheet *stylesheet);
void               xalan_libxslt_cleanup(void);

/* strbuf */
void strbuf_init(StrBuf *sb);
void strbuf_append(StrBuf *sb, const char *s);
void strbuf_appendn(StrBuf *sb, const char *s, int n);
void strbuf_append_char(StrBuf *sb, char c);
char *strbuf_finish(StrBuf *sb);

/* ── Allocation tracking ─────────────────────────────────────────── */

extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[];
int size_to_bucket(size_t sz);

/* Workload counters */
extern long wl_xml_nodes_visited;
extern long wl_templates_matched;
extern long wl_output_chars_written;

static inline void *tracked_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (track_allocs && p) { alloc_count++; alloc_bytes += (long)sz; alloc_by_bucket[size_to_bucket(sz)]++; }
    return p;
}
static inline void *tracked_calloc(size_t n, size_t sz)
{
    void *p = calloc(n, sz);
    if (track_allocs && p) { alloc_count++; alloc_bytes += (long)(n*sz); alloc_by_bucket[size_to_bucket(n*sz)]++; }
    return p;
}
static inline void *tracked_realloc(void *ptr, size_t sz)
{
    void *p = realloc(ptr, sz);
    if (track_allocs && p) { alloc_count++; alloc_bytes += (long)sz; alloc_by_bucket[size_to_bucket(sz)]++; }
    return p;
}
static inline char *tracked_strdup(const char *s)
{
    char *p = strdup(s);
    if (track_allocs && p) { size_t sz = strlen(s)+1; alloc_count++; alloc_bytes += (long)sz; alloc_by_bucket[size_to_bucket(sz)]++; }
    return p;
}
static inline void tracked_free(void *ptr)
{
    if (track_allocs && ptr) free_count++;
    free(ptr);
}

#define TRACKED_MALLOC(sz)       (track_allocs ? tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)    (track_allocs ? tracked_calloc(n, sz) : calloc(n, sz))
#define TRACKED_REALLOC(p, sz)   (track_allocs ? tracked_realloc(p, sz) : realloc(p, sz))
#define TRACKED_STRDUP(s)        (track_allocs ? tracked_strdup(s) : strdup(s))
#define TRACKED_FREE(p)          (track_allocs ? tracked_free(p) : free(p))

#endif /* XALAN_H */
