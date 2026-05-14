#ifndef CFOP_XML_PARSER_H
#define CFOP_XML_PARSER_H

#include "fop.h"

/* SAX event kinds. */
typedef enum {
    XML_EV_START_ELEM,
    XML_EV_END_ELEM,
    XML_EV_TEXT,
    XML_EV_PI,
    XML_EV_COMMENT,
    XML_EV_EOF,
    XML_EV_ERROR
} xml_event_kind_t;

typedef struct {
    const char *ns_uri;     /* canonical, may be "" for unprefixed */
    const char *local_name;
    const char *value;
} xml_attr_t;

typedef struct {
    xml_event_kind_t kind;
    const char *ns_uri;     /* for START/END_ELEM */
    const char *local_name; /* for START/END_ELEM */
    const xml_attr_t *attrs;
    size_t n_attrs;
    const char *text;       /* for TEXT/COMMENT/PI */
    size_t      text_len;
    int line, col;
} xml_event_t;

typedef void (*xml_handler_fn)(void *ctx, const xml_event_t *ev);

/* Parse a file. The parser owns all interned strings; pointers in events
 * are valid for the lifetime of the parser context (which is internal). */
fop_status_t xml_parse_file(const char *path,
                            xml_handler_fn handler,
                            void *ctx,
                            error_context_t *ec);

/* Parse from an in-memory buffer (used in unit tests and for SVG handoff). */
fop_status_t xml_parse_buffer(const char *buf, size_t len,
                              xml_handler_fn handler,
                              void *ctx,
                              error_context_t *ec);

/* Canonical namespace URIs (interned at startup). */
#define XML_NS_FO  "http://www.w3.org/1999/XSL/Format"
#define XML_NS_SVG "http://www.w3.org/2000/svg"
#define XML_NS_XML "http://www.w3.org/XML/1998/namespace"

#endif /* CFOP_XML_PARSER_H */
