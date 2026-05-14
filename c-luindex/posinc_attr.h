#ifndef POSINC_ATTR_H
#define POSINC_ATTR_H

#include <stdint.h>

typedef struct PosIncAttribute {
    int32_t position_increment;  /* default 1 */
} PosIncAttribute;

PosIncAttribute *pia_new(void);
void             pia_free(PosIncAttribute *a);
void             pia_set(PosIncAttribute *a, int32_t n);
int32_t          pia_get(const PosIncAttribute *a);

#endif
