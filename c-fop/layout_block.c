/* layout_block.c — Phase 1 placeholder block layout.
 * Produces a single LineArea per text run, no wrapping, fixed font size.
 * Phase 3 replaces this with the real Knuth-Plass-driven implementation. */

#include "layout_block.h"
#include <string.h>

area_t *area_new(area_type_t t) {
    area_t *a = STAGE_CALLOC(FOP_STAGE_LAYOUT, 1, sizeof(*a));
    if (!a) return NULL;
    a->type = t;
    return a;
}

void area_append_child(area_t *parent, area_t *child) {
    child->parent = parent;
    if (parent->last_child) {
        parent->last_child->next_sibling = child;
        parent->last_child = child;
    } else {
        parent->first_child = parent->last_child = child;
    }
}

void area_free_recursive(area_t *root) {
    if (!root) return;
    area_t *c = root->first_child;
    while (c) {
        area_t *next = c->next_sibling;
        area_free_recursive(c);
        c = next;
    }
    TRACKED_FREE(root->text);
    TRACKED_FREE(root);
}

/* Walk the FO subtree, concatenating text content. */
static void collect_text(const fo_node_t *n, char **out, size_t *out_len, size_t *out_cap) {
    if (!n) return;
    if (n->type == FO_TEXT_NODE && n->text) {
        if (*out_len + n->text_len + 1 > *out_cap) {
            size_t nc = (*out_cap ? *out_cap : 64);
            while (nc < *out_len + n->text_len + 1) nc *= 2;
            char *nb = TRACKED_REALLOC(*out, nc);
            if (!nb) return;
            *out = nb;
            *out_cap = nc;
        }
        memcpy(*out + *out_len, n->text, n->text_len);
        *out_len += n->text_len;
        (*out)[*out_len] = '\0';
    }
    for (const fo_node_t *c = n->first_child; c; c = c->next_sibling) {
        collect_text(c, out, out_len, out_cap);
    }
}

area_t *layout_block(const fo_node_t *block, font_registry_t *fonts, int32_t available_width_mpt) {
    (void)available_width_mpt; /* Phase 1 doesn't wrap */
    area_t *block_area = area_new(AREA_BLOCK);
    if (!block_area) return NULL;

    char  *text = NULL;
    size_t len = 0, cap = 0;
    collect_text(block, &text, &len, &cap);
    if (len == 0) { TRACKED_FREE(text); return block_area; }

    font_t *font = font_lookup(fonts, "Helvetica", false, false);
    int32_t font_size_mpt = 12 * 1000;  /* 12pt default */

    /* One LineArea containing one TextArea. */
    area_t *line = area_new(AREA_LINE);
    area_t *txt  = area_new(AREA_TEXT);
    if (!line || !txt) { area_free_recursive(line); area_free_recursive(txt); area_free_recursive(block_area); TRACKED_FREE(text); return NULL; }

    txt->text = text; /* transfer ownership */
    txt->text_len = len;
    txt->font = font;
    txt->font_size_mpt = font_size_mpt;
    txt->h = font_size_mpt;

    /* Compute width by summing glyph widths (font width is per-1000 em). */
    int32_t pen = 0;
    for (size_t i = 0; i < len; i++) {
        pen += font_char_width(font, (uint8_t)text[i]) * font_size_mpt / 1000;
    }
    txt->w = pen;

    line->h = font_size_mpt;
    line->w = pen;
    area_append_child(line, txt);
    area_append_child(block_area, line);
    block_area->h = font_size_mpt;
    block_area->w = pen;
    return block_area;
}
