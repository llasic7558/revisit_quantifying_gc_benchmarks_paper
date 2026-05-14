#ifndef OFFSET_ATTR_H
#define OFFSET_ATTR_H

#include <stdint.h>

typedef struct OffsetAttribute {
    int32_t start_offset;
    int32_t end_offset;
} OffsetAttribute;

OffsetAttribute *oa_new(void);
void             oa_free(OffsetAttribute *a);
void             oa_set_offset(OffsetAttribute *a, int32_t start, int32_t end);
int32_t          oa_start(const OffsetAttribute *a);
int32_t          oa_end(const OffsetAttribute *a);

#endif
