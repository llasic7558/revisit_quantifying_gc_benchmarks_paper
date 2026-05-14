#include "pmd.h"

static int violation_cmp(const void *a, const void *b)
{
    const Violation *va = (const Violation *) a;
    const Violation *vb = (const Violation *) b;
    int cmp = strcmp(va->file_path, vb->file_path);
    if (cmp != 0)
        return cmp;
    if (va->line != vb->line)
        return va->line - vb->line;
    return va->order - vb->order;
}

void violations_init(ViolationList *list)
{
    memset(list, 0, sizeof(*list));
}

int violations_add(ViolationList *list, const char *file_path, int line,
                   const char *rule_name, const char *message)
{
    Violation *tmp;
    int new_cap;

    if (list->count == list->capacity) {
        new_cap = list->capacity ? list->capacity * 2 : 32;
        tmp = TRACKED_REALLOC(list->items, (size_t) new_cap * sizeof(*tmp));
        if (!tmp)
            return 0;
        list->items = tmp;
        list->capacity = new_cap;
    }

    list->items[list->count].file_path = TRACKED_STRDUP(file_path);
    list->items[list->count].line = line;
    list->items[list->count].rule_name = TRACKED_STRDUP(rule_name);
    list->items[list->count].message = TRACKED_STRDUP(message);
    list->items[list->count].order = list->count;
    list->count++;
    return 1;
}

void violations_sort(ViolationList *list)
{
    qsort(list->items, (size_t) list->count, sizeof(list->items[0]), violation_cmp);
}

int write_text_report(const char *path, const ViolationList *violations)
{
    FILE *fp;
    int i;

    fp = fopen(path, "w");
    if (!fp)
        return 0;
    for (i = 0; i < violations->count; i++) {
        const Violation *v = &violations->items[i];
        fprintf(fp, "%s:%d:\t%s:\t%s\n", v->file_path, v->line, v->rule_name, v->message);
    }
    fclose(fp);
    return 1;
}

void violations_free(ViolationList *list)
{
    int i;
    for (i = 0; i < list->count; i++) {
        TRACKED_FREE(list->items[i].file_path);
        TRACKED_FREE(list->items[i].rule_name);
        TRACKED_FREE(list->items[i].message);
    }
    TRACKED_FREE(list->items);
    memset(list, 0, sizeof(*list));
}
