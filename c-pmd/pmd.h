#ifndef PMD_H
#define PMD_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>

/* Allocation tracking */
extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[8];

/* Workload counters */
extern long wl_files_scanned, wl_lines_read, wl_comments_extracted;
extern long wl_rules_evaluated, wl_violations_reported;

int size_to_bucket(size_t sz);

static inline void *tracked_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long) sz;
        alloc_by_bucket[size_to_bucket(sz)]++;
    }
    return p;
}

static inline void *tracked_calloc(size_t n, size_t sz)
{
    void *p = calloc(n, sz);
    if (track_allocs && p) {
        size_t total = n * sz;
        alloc_count++;
        alloc_bytes += (long) total;
        alloc_by_bucket[size_to_bucket(total)]++;
    }
    return p;
}

static inline void *tracked_realloc(void *ptr, size_t sz)
{
    void *p = realloc(ptr, sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long) sz;
        alloc_by_bucket[size_to_bucket(sz)]++;
    }
    return p;
}

static inline char *tracked_strdup(const char *s)
{
    size_t len;
    char *p;

    if (!s)
        return NULL;
    len = strlen(s) + 1;
    p = tracked_malloc(len);
    if (p)
        memcpy(p, s, len);
    return p;
}

static inline void tracked_free(void *ptr)
{
    if (track_allocs && ptr)
        free_count++;
    free(ptr);
}

#define TRACKED_MALLOC(sz)     (track_allocs ? tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)  (track_allocs ? tracked_calloc((n), (sz)) : calloc((n), (sz)))
#define TRACKED_REALLOC(p, sz) (track_allocs ? tracked_realloc((p), (sz)) : realloc((p), (sz)))
#define TRACKED_STRDUP(s)      tracked_strdup((s))
#define TRACKED_FREE(p)        (track_allocs ? tracked_free((p)) : free((p)))

typedef enum {
    COMMENT_LINE,
    COMMENT_BLOCK,
    COMMENT_JAVADOC
} CommentKind;

typedef struct {
    CommentKind kind;
    char       *text;
    char       *file_path;
    int         start_line;
    int         end_line;
} JavaComment;

typedef struct {
    char        *path;
    char        *short_name;
    char       **lines;
    int          num_lines;
    int          cap_lines;
    JavaComment *comments;
    int          num_comments;
    int          cap_comments;
} JavaFile;

typedef struct {
    JavaFile *files;
    int       count;
    int       capacity;
} FileList;

typedef struct {
    char *file_path;
    int   line;
    char *rule_name;
    char *message;
    int   order;
} Violation;

typedef struct {
    Violation *items;
    int        count;
    int        capacity;
} ViolationList;

typedef struct {
    const char *input_dir;
    const char *report_path;
    const char *rulesets;
    int         threads;
    int         shortnames;
    int         fail_on_violation;
    int         write_report;
} PmdOptions;

int  file_list_add(FileList *list, JavaFile *file);
void file_list_free(FileList *list);
int  scan_java_files(const char *root_dir, FileList *out);

int  java_file_load(const char *path, const char *display_path, int shortnames, JavaFile *out);
void java_file_free(JavaFile *file);

void violations_init(ViolationList *list);
int  violations_add(ViolationList *list, const char *file_path, int line,
                    const char *rule_name, const char *message);
void violations_sort(ViolationList *list);
void violations_free(ViolationList *list);

int  run_rules(const FileList *files, const PmdOptions *opts, ViolationList *out);
int  write_text_report(const char *path, const ViolationList *violations);

#endif
