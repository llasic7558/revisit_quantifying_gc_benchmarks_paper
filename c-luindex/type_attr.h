#ifndef TYPE_ATTR_H
#define TYPE_ATTR_H

/* Default: "word" (TypeAttribute.DEFAULT_TYPE in Lucene). */
typedef struct TypeAttribute {
    const char *type;   /* not owned — points to an interned C literal */
} TypeAttribute;

TypeAttribute *ta_new(void);
void           ta_free(TypeAttribute *a);
void           ta_set_type(TypeAttribute *a, const char *type);
const char    *ta_type(const TypeAttribute *a);

#endif
