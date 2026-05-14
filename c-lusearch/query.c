#include "lusearch.h"
#include <dirent.h>
#include <errno.h>
#include <unicode/ustring.h>
#include <unicode/utypes.h>

/* Lowercase a term in-place using ICU (Unicode-aware, matches Lucene) */
static void icu_lowercase(char *term)
{
    int32_t len = (int32_t)strlen(term);
    UChar u16[256];
    UErrorCode status = U_ZERO_ERROR;
    int32_t u16_len = 0;
    u_strFromUTF8(u16, 256, &u16_len, term, len, &status);
    if (U_FAILURE(status)) return;

    UChar lc[256];
    int32_t lc_len = u_strToLower(lc, 256, u16, u16_len, "en_US", &status);
    if (U_FAILURE(status)) return;

    int32_t utf8_len = 0;
    u_strToUTF8(term, 256, &utf8_len, lc, lc_len, &status);
    if (U_SUCCESS(status)) {
        term[utf8_len] = '\0';
    }
}

QuerySet *query_load_file(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return NULL;

    QuerySet *qs = TRACKED_MALLOC(sizeof(QuerySet));
    qs->count = 0;
    int capacity = 256;
    qs->terms = TRACKED_MALLOC((size_t)capacity * sizeof(char *));

    char *line = NULL;
    size_t line_cap = 0;
    ssize_t len;

    while ((len = getline(&line, &line_cap, f)) > 0) {
        /* Strip trailing newline/carriage return */
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            len--;
        if (len == 0) continue;
        line[len] = '\0';

        if (qs->count == capacity) {
            capacity *= 2;
            qs->terms = TRACKED_REALLOC(qs->terms, (size_t)capacity * sizeof(char *));
        }
        qs->terms[qs->count] = TRACKED_STRDUP(line);
        icu_lowercase(qs->terms[qs->count]);
        qs->count++;
    }

    free(line);
    fclose(f);
    return qs;
}

void query_set_free(QuerySet *qs)
{
    if (!qs) return;
    for (int i = 0; i < qs->count; i++)
        TRACKED_FREE(qs->terms[i]);
    TRACKED_FREE(qs->terms);
    TRACKED_FREE(qs->filename);
    TRACKED_FREE(qs);
}

static int cmp_strings(const void *a, const void *b)
{
    return strcmp(*(const char **)a, *(const char **)b);
}

QuerySet *query_load_sets(const char *query_dir, int max_sets, int *out_count)
{
    DIR *d = opendir(query_dir);
    if (!d) {
        fprintf(stderr, "ERROR: cannot open query directory '%s': %s\n",
                query_dir, strerror(errno));
        *out_count = 0;
        return NULL;
    }

    /* Collect filenames matching query*.txt, sort them */
    char **filenames = NULL;
    int file_count = 0;
    int file_cap = 0;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        size_t nlen = strlen(ent->d_name);
        if (strncmp(ent->d_name, "query", 5) == 0 &&
            nlen > 4 && strcmp(ent->d_name + nlen - 4, ".txt") == 0) {
            if (file_count == file_cap) {
                file_cap = file_cap == 0 ? 64 : file_cap * 2;
                filenames = realloc(filenames, (size_t)file_cap * sizeof(char *));
            }
            filenames[file_count++] = strdup(ent->d_name);
        }
    }
    closedir(d);

    if (file_count == 0) {
        free(filenames);
        *out_count = 0;
        return NULL;
    }

    qsort(filenames, (size_t)file_count, sizeof(char *), cmp_strings);

    int load_count = file_count < max_sets ? file_count : max_sets;
    QuerySet *sets = TRACKED_MALLOC((size_t)load_count * sizeof(QuerySet));

    char path[1024];
    for (int i = 0; i < load_count; i++) {
        snprintf(path, sizeof(path), "%s/%s", query_dir, filenames[i]);
        QuerySet *loaded = query_load_file(path);
        sets[i] = *loaded;
        sets[i].filename = TRACKED_STRDUP(filenames[i]);
        /* Free the wrapper only, not its contents — they're now in sets[i] */
        free(loaded);
    }

    /* Free filename strings */
    for (int i = 0; i < file_count; i++)
        free(filenames[i]);
    free(filenames);

    *out_count = load_count;
    return sets;
}

void query_sets_free(QuerySet *sets, int count)
{
    if (!sets) return;
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < sets[i].count; j++)
            TRACKED_FREE(sets[i].terms[j]);
        TRACKED_FREE(sets[i].terms);
        TRACKED_FREE(sets[i].filename);
    }
    TRACKED_FREE(sets);
}
