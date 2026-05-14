#include "posinc_attr.h"
#include "luindex.h"

PosIncAttribute *pia_new(void) {
    PosIncAttribute *a = TRACKED_MALLOC(sizeof *a);
    a->position_increment = 1;
    return a;
}
void pia_free(PosIncAttribute *a) { TRACKED_FREE(a); }
void pia_set(PosIncAttribute *a, int32_t n) { a->position_increment = n; }
int32_t pia_get(const PosIncAttribute *a) { return a->position_increment; }
