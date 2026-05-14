/* layout_page.c — Phase 1: single-A4-page layout.
 * Walks the FO tree, lays out each block onto a single body region.
 * No page breaking, no static content, no multiple page-sequences. */

#include "layout_page.h"
#include <stdlib.h>

#define A4_WIDTH_MPT  595275  /* 21.0 cm in millipoints (1pt = 1/72 in, 1 cm ≈ 28.3465 pt) */
#define A4_HEIGHT_MPT 841890  /* 29.7 cm */
#define DEFAULT_MARGIN_MPT 56693  /* 2 cm */

/* Walk down to find the first FO_FLOW. */
static const fo_node_t *find_first(const fo_node_t *n, fo_node_type_t t) {
    if (!n) return NULL;
    if (n->type == t) return n;
    for (const fo_node_t *c = n->first_child; c; c = c->next_sibling) {
        const fo_node_t *r = find_first(c, t);
        if (r) return r;
    }
    return NULL;
}

area_t *layout_page_sequence(const fo_node_t *root, font_registry_t *fonts) {
    area_t *page = area_new(AREA_PAGE);
    if (!page) return NULL;
    page->w = A4_WIDTH_MPT;
    page->h = A4_HEIGHT_MPT;

    area_t *region = area_new(AREA_REGION);
    if (!region) { area_free_recursive(page); return NULL; }
    region->x = DEFAULT_MARGIN_MPT;
    region->y = DEFAULT_MARGIN_MPT;
    region->w = A4_WIDTH_MPT - 2 * DEFAULT_MARGIN_MPT;
    region->h = A4_HEIGHT_MPT - 2 * DEFAULT_MARGIN_MPT;
    area_append_child(page, region);

    const fo_node_t *flow = find_first(root, FO_FLOW);
    if (!flow) return page;

    int32_t pen_y = 0;  /* relative to region top */
    for (const fo_node_t *child = flow->first_child; child; child = child->next_sibling) {
        if (child->type != FO_BLOCK) continue;
        area_t *ba = layout_block(child, fonts, region->w);
        if (!ba) continue;
        ba->y = pen_y;
        ba->x = 0;
        pen_y += ba->h + 2000;  /* 2pt gap between blocks (placeholder) */
        area_append_child(region, ba);
    }
    return page;
}
