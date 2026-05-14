#include "type_attr.h"
#include "luindex.h"

TypeAttribute *ta_new(void) {
    TypeAttribute *a = TRACKED_MALLOC(sizeof *a);
    a->type = "word";
    return a;
}
void ta_free(TypeAttribute *a) { TRACKED_FREE(a); }
void ta_set_type(TypeAttribute *a, const char *t) { a->type = t; }
const char *ta_type(const TypeAttribute *a) { return a->type; }
