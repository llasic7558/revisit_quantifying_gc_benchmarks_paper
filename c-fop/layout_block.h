#ifndef CFOP_LAYOUT_BLOCK_H
#define CFOP_LAYOUT_BLOCK_H

#include "fop.h"
#include "fo_tree.h"
#include "fonts_afm.h"

typedef enum {
    AREA_PAGE, AREA_REGION, AREA_BLOCK, AREA_LINE, AREA_INLINE,
    AREA_TEXT, AREA_SPACE, AREA_IMAGE, AREA_FOREIGN, AREA_LEADER, AREA_VIEWPORT
} area_type_t;

typedef struct area {
    area_type_t       type;
    int32_t           x, y, w, h;     /* millipoints */
    struct area      *parent;
    struct area      *first_child;
    struct area      *last_child;
    struct area      *next_sibling;
    /* Only used by AREA_TEXT */
    char             *text;
    size_t            text_len;
    font_t           *font;
    int32_t           font_size_mpt;  /* millipoints */
} area_t;

area_t *area_new(area_type_t t);
void    area_append_child(area_t *parent, area_t *child);
void    area_free_recursive(area_t *root);

/* Lay out a single block FO node into a parent area. Returns the block area
 * created. Phase 1: trivial single-line greedy text layout. */
area_t *layout_block(const fo_node_t *block, font_registry_t *fonts,
                     int32_t available_width_mpt);

#endif /* CFOP_LAYOUT_BLOCK_H */
