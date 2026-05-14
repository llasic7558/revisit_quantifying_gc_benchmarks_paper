#ifndef CFOP_FO_TREE_H
#define CFOP_FO_TREE_H

#include "fop.h"
#include "xml_parser.h"

/* Phase 1 supports a subset of FO element types sufficient for helloworld.fo
 * and the eventual full corpus. Phase 2+ may add more.
 */
typedef enum {
    FO_UNKNOWN = 0,
    FO_ROOT,
    FO_LAYOUT_MASTER_SET,
    FO_SIMPLE_PAGE_MASTER,
    FO_REGION_BODY,
    FO_REGION_BEFORE,
    FO_REGION_AFTER,
    FO_REGION_START,
    FO_REGION_END,
    FO_PAGE_SEQUENCE,
    FO_FLOW,
    FO_STATIC_CONTENT,
    FO_BLOCK,
    FO_BLOCK_CONTAINER,
    FO_INLINE,
    FO_CHARACTER,
    FO_EXTERNAL_GRAPHIC,
    FO_INSTREAM_FOREIGN_OBJECT,
    FO_LEADER,
    FO_TABLE,
    FO_TABLE_HEADER,
    FO_TABLE_BODY,
    FO_TABLE_FOOTER,
    FO_TABLE_ROW,
    FO_TABLE_CELL,
    FO_TABLE_COLUMN,
    FO_LIST_BLOCK,
    FO_LIST_ITEM,
    FO_LIST_ITEM_LABEL,
    FO_LIST_ITEM_BODY,
    FO_BASIC_LINK,
    FO_PAGE_NUMBER,
    FO_TEXT_NODE,    /* internal: represents a #PCDATA run */
    FO_FOREIGN_NODE, /* internal: SVG subtree placeholder */
    FO__COUNT
} fo_node_type_t;

typedef struct fo_property_set fo_property_set_t;  /* opaque, defined in fo_properties.h */

typedef struct fo_node {
    fo_node_type_t  type;
    struct fo_node *parent;
    struct fo_node *first_child;
    struct fo_node *last_child;
    struct fo_node *next_sibling;
    fo_property_set_t *props;
    char           *text;     /* only used by FO_TEXT_NODE */
    size_t          text_len;
    int             line, col;
} fo_node_t;

/* Map an FO local-name (interned) to its enum, or FO_UNKNOWN. */
fo_node_type_t fo_type_from_name(const char *local_name);

/* Build an FO tree from a parsed `.fo` file. Returns the root.
 * On error, *out is NULL and `ec` is populated. */
fop_status_t fo_tree_build_from_file(const char *path, fo_node_t **out, error_context_t *ec);

/* Free a tree recursively. NULL-safe. */
void fo_node_free_recursive(fo_node_t *root);

/* Allocate a new node (zero-initialized). */
fo_node_t *fo_node_new(fo_node_type_t type);

/* Append a child to the end of parent's child list. */
void fo_node_append_child(fo_node_t *parent, fo_node_t *child);

#endif /* CFOP_FO_TREE_H */
