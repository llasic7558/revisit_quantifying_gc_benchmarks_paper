/* fo_tree.c — SAX handler that builds the FO tree. */

#include "fo_tree.h"
#include "fo_properties.h"
#include <stdio.h>
#include <string.h>

/* ---- Element-name → type table ---- */

typedef struct { const char *name; fo_node_type_t type; } name_entry_t;

static const name_entry_t NAMES[] = {
    {"root",                       FO_ROOT},
    {"layout-master-set",          FO_LAYOUT_MASTER_SET},
    {"simple-page-master",         FO_SIMPLE_PAGE_MASTER},
    {"region-body",                FO_REGION_BODY},
    {"region-before",              FO_REGION_BEFORE},
    {"region-after",               FO_REGION_AFTER},
    {"region-start",               FO_REGION_START},
    {"region-end",                 FO_REGION_END},
    {"page-sequence",              FO_PAGE_SEQUENCE},
    {"flow",                       FO_FLOW},
    {"static-content",             FO_STATIC_CONTENT},
    {"block",                      FO_BLOCK},
    {"block-container",            FO_BLOCK_CONTAINER},
    {"inline",                     FO_INLINE},
    {"character",                  FO_CHARACTER},
    {"external-graphic",           FO_EXTERNAL_GRAPHIC},
    {"instream-foreign-object",    FO_INSTREAM_FOREIGN_OBJECT},
    {"leader",                     FO_LEADER},
    {"table",                      FO_TABLE},
    {"table-header",               FO_TABLE_HEADER},
    {"table-body",                 FO_TABLE_BODY},
    {"table-footer",               FO_TABLE_FOOTER},
    {"table-row",                  FO_TABLE_ROW},
    {"table-cell",                 FO_TABLE_CELL},
    {"table-column",               FO_TABLE_COLUMN},
    {"list-block",                 FO_LIST_BLOCK},
    {"list-item",                  FO_LIST_ITEM},
    {"list-item-label",            FO_LIST_ITEM_LABEL},
    {"list-item-body",             FO_LIST_ITEM_BODY},
    {"basic-link",                 FO_BASIC_LINK},
    {"page-number",                FO_PAGE_NUMBER},
};

fo_node_type_t fo_type_from_name(const char *local_name) {
    if (!local_name) return FO_UNKNOWN;
    for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
        if (strcmp(local_name, NAMES[i].name) == 0) return NAMES[i].type;
    }
    return FO_UNKNOWN;
}

/* ---- Node allocation/free ---- */

fo_node_t *fo_node_new(fo_node_type_t type) {
    fo_node_t *n = STAGE_CALLOC(FOP_STAGE_FO_TREE, 1, sizeof(*n));
    if (!n) return NULL;
    n->type = type;
    return n;
}

void fo_node_append_child(fo_node_t *parent, fo_node_t *child) {
    child->parent = parent;
    if (parent->last_child) {
        parent->last_child->next_sibling = child;
        parent->last_child = child;
    } else {
        parent->first_child = parent->last_child = child;
    }
}

void fo_node_free_recursive(fo_node_t *node) {
    if (!node) return;
    fo_node_t *c = node->first_child;
    while (c) {
        fo_node_t *next = c->next_sibling;
        fo_node_free_recursive(c);
        c = next;
    }
    fo_props_free(node->props);
    TRACKED_FREE(node->text);
    TRACKED_FREE(node);
}

/* ---- SAX builder ---- */

typedef struct fo_builder {
    fo_node_t *root;
    fo_node_t *current;
    int        in_unknown_depth;  /* >0 means inside an unknown element subtree */
    error_context_t *ec;
} fo_builder_t;

static void on_event(void *ctx, const xml_event_t *ev) {
    fo_builder_t *b = ctx;

    switch (ev->kind) {
        case XML_EV_START_ELEM: {
            /* Reject anything not in the FO namespace at the top level for Phase 1.
             * SVG handoff comes in Phase 6. */
            if (ev->ns_uri && strcmp(ev->ns_uri, XML_NS_FO) != 0) {
                /* Skip unknown-namespace subtree (e.g. SVG inside instream-foreign-object). */
                b->in_unknown_depth++;
                return;
            }
            if (b->in_unknown_depth > 0) { b->in_unknown_depth++; return; }

            fo_node_type_t t = fo_type_from_name(ev->local_name);
            if (t == FO_UNKNOWN) {
                fprintf(stderr, "[fo_tree] warn: unknown FO element '%s' at line %d\n",
                        ev->local_name ? ev->local_name : "?", ev->line);
                b->in_unknown_depth = 1;
                return;
            }

            fo_node_t *n = fo_node_new(t);
            if (!n) { fop_set_error(b->ec, FOP_ERR_OOM, "fo_tree", ev->line, ev->col, "alloc"); return; }
            n->line = ev->line;
            n->col = ev->col;

            n->props = fo_props_new();
            for (size_t i = 0; i < ev->n_attrs; i++) {
                fo_props_set_from_attr(n->props, ev->attrs[i].local_name, ev->attrs[i].value);
            }

            if (b->current) fo_node_append_child(b->current, n);
            else            b->root = n;
            b->current = n;
            break;
        }
        case XML_EV_END_ELEM: {
            if (b->in_unknown_depth > 0) { b->in_unknown_depth--; return; }
            if (b->current) b->current = b->current->parent;
            break;
        }
        case XML_EV_TEXT: {
            if (b->in_unknown_depth > 0) return;
            if (!b->current) return;
            /* Skip whitespace-only text between block elements. */
            int all_ws = 1;
            for (size_t i = 0; i < ev->text_len; i++) {
                char c = ev->text[i];
                if (c != ' ' && c != '\t' && c != '\n' && c != '\r') { all_ws = 0; break; }
            }
            if (all_ws) return;

            fo_node_t *t = fo_node_new(FO_TEXT_NODE);
            if (!t) return;
            t->text = STAGE_MALLOC(FOP_STAGE_FO_TREE, ev->text_len + 1);
            if (!t->text) { TRACKED_FREE(t); return; }
            memcpy(t->text, ev->text, ev->text_len);
            t->text[ev->text_len] = '\0';
            t->text_len = ev->text_len;
            fo_node_append_child(b->current, t);
            break;
        }
        default:
            break;
    }
}

fop_status_t fo_tree_build_from_file(const char *path, fo_node_t **out, error_context_t *ec) {
    *out = NULL;
    fo_builder_t b = {0};
    b.ec = ec;
    fop_status_t st = xml_parse_file(path, on_event, &b, ec);
    if (st != FOP_OK) {
        fo_node_free_recursive(b.root);
        return st;
    }
    *out = b.root;
    return FOP_OK;
}
