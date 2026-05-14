#ifndef CFOP_LAYOUT_PAGE_H
#define CFOP_LAYOUT_PAGE_H

#include "layout_block.h"

/* Build a complete area tree from an FO root. Phase 1: one A4 page,
 * blocks stacked top-down inside the body region. */
area_t *layout_page_sequence(const fo_node_t *root, font_registry_t *fonts);

#endif /* CFOP_LAYOUT_PAGE_H */
