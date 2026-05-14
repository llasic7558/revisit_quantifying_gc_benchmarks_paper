#include "offset_attr.h"
#include "luindex.h"

OffsetAttribute *oa_new(void) {
    OffsetAttribute *a = TRACKED_MALLOC(sizeof *a);
    a->start_offset = 0;
    a->end_offset = 0;
    return a;
}
void oa_free(OffsetAttribute *a) { TRACKED_FREE(a); }
void oa_set_offset(OffsetAttribute *a, int32_t s, int32_t e) {
    a->start_offset = s; a->end_offset = e;
}
int32_t oa_start(const OffsetAttribute *a) { return a->start_offset; }
int32_t oa_end(const OffsetAttribute *a) { return a->end_offset; }
