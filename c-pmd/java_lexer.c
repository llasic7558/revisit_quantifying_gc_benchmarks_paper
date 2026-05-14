#define _POSIX_C_SOURCE 200809L

#include "pmd.h"

#include <ctype.h>

static int add_line(JavaFile *file, const char *line, size_t len)
{
    char **tmp;
    char *copy;
    int new_cap;

    if (file->num_lines == file->cap_lines) {
        new_cap = file->cap_lines ? file->cap_lines * 2 : 64;
        tmp = TRACKED_REALLOC(file->lines, (size_t) new_cap * sizeof(*tmp));
        if (!tmp)
            return 0;
        file->lines = tmp;
        file->cap_lines = new_cap;
    }

    copy = TRACKED_MALLOC(len + 1);
    if (!copy)
        return 0;
    memcpy(copy, line, len);
    copy[len] = '\0';
    file->lines[file->num_lines++] = copy;
    wl_lines_read++;
    return 1;
}

static int add_comment(JavaFile *file, CommentKind kind, const char *text, size_t len,
                       int start_line, int end_line)
{
    JavaComment *tmp;
    char *copy;
    int new_cap;

    if (file->num_comments == file->cap_comments) {
        new_cap = file->cap_comments ? file->cap_comments * 2 : 16;
        tmp = TRACKED_REALLOC(file->comments, (size_t) new_cap * sizeof(*tmp));
        if (!tmp)
            return 0;
        file->comments = tmp;
        file->cap_comments = new_cap;
    }

    copy = TRACKED_MALLOC(len + 1);
    if (!copy)
        return 0;
    memcpy(copy, text, len);
    copy[len] = '\0';

    file->comments[file->num_comments].kind = kind;
    file->comments[file->num_comments].text = copy;
    file->comments[file->num_comments].file_path = TRACKED_STRDUP(file->path);
    file->comments[file->num_comments].start_line = start_line;
    file->comments[file->num_comments].end_line = end_line;
    file->num_comments++;
    wl_comments_extracted++;
    return 1;
}

static const char *base_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static int load_lines(FILE *fp, JavaFile *file)
{
    char *line = NULL;
    size_t cap = 0;
    ssize_t nread;

    while ((nread = getline(&line, &cap, fp)) != -1) {
        size_t len = (size_t) nread;
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            len--;
        if (!add_line(file, line, len)) {
            free(line);
            return 0;
        }
    }

    free(line);
    return 1;
}

static int extract_comments(JavaFile *file)
{
    int line_no, start_line = 1;
    int in_block = 0, in_string = 0, in_char = 0, escape = 0;
    CommentKind block_kind = COMMENT_BLOCK;
    char *buf = NULL;
    size_t len = 0, cap = 0;

    #define APPEND_CH(ch) do { \
        if (len + 1 >= cap) { \
            size_t new_cap = cap ? cap * 2 : 128; \
            char *tmp = TRACKED_REALLOC(buf, new_cap); \
            if (!tmp) { TRACKED_FREE(buf); return 0; } \
            buf = tmp; cap = new_cap; \
        } \
        buf[len++] = (char) (ch); \
    } while (0)

    for (line_no = 0; line_no < file->num_lines; line_no++) {
        const char *s = file->lines[line_no];
        size_t j, slen = strlen(s);

        /* Java strings/chars cannot span physical lines; any pending
         * string/char/escape state is a sign of source being chopped at a
         * line boundary (e.g. by our line reader). Reset per line so a
         * stray state never leaks across. */
        if (!in_block) {
            in_string = 0;
            in_char = 0;
            escape = 0;
        }

        for (j = 0; j < slen; j++) {
            char c = s[j];
            char n = (j + 1 < slen) ? s[j + 1] : '\0';

            if (in_block) {
                if (c == '*' && n == '/') {
                    APPEND_CH(c);
                    APPEND_CH(n);
                    if (!add_comment(file, block_kind, buf, len, start_line, line_no + 1)) {
                        TRACKED_FREE(buf);
                        return 0;
                    }
                    len = 0;
                    in_block = 0;
                    j++;
                    continue;
                }
                APPEND_CH(c);
                continue;
            }

            if (in_string) {
                if (escape) {
                    escape = 0;
                } else if (c == '\\') {
                    escape = 1;
                } else if (c == '"') {
                    in_string = 0;
                }
                continue;
            }

            if (in_char) {
                if (escape) {
                    escape = 0;
                } else if (c == '\\') {
                    escape = 1;
                } else if (c == '\'') {
                    in_char = 0;
                }
                continue;
            }

            if (c == '"') {
                in_string = 1;
                continue;
            }
            if (c == '\'') {
                in_char = 1;
                continue;
            }
            if (c == '/' && n == '/') {
                if (!add_comment(file, COMMENT_LINE, s + j, slen - j, line_no + 1, line_no + 1)) {
                    TRACKED_FREE(buf);
                    return 0;
                }
                break;
            }
            if (c == '/' && n == '*') {
                int is_javadoc = (j + 2 < slen && s[j + 2] == '*'
                                  && !(j + 3 < slen && s[j + 3] == '/'));
                in_block = 1;
                block_kind = is_javadoc ? COMMENT_JAVADOC : COMMENT_BLOCK;
                start_line = line_no + 1;
                len = 0;
                APPEND_CH(c);
                APPEND_CH(n);
                j++;
                continue;
            }
        }

        if (in_block)
            APPEND_CH('\n');
    }

    TRACKED_FREE(buf);
    return 1;
}

int java_file_load(const char *path, const char *display_path, int shortnames, JavaFile *out)
{
    FILE *fp;
    memset(out, 0, sizeof(*out));
    out->path = TRACKED_STRDUP(path);
    out->short_name = TRACKED_STRDUP(shortnames
                                     ? (display_path ? display_path : base_name(path))
                                     : path);
    if (!out->path || !out->short_name)
        return 0;

    fp = fopen(path, "r");
    if (!fp)
        return 0;
    if (!load_lines(fp, out)) {
        fclose(fp);
        return 0;
    }
    fclose(fp);
    return extract_comments(out);
}

void java_file_free(JavaFile *file)
{
    int i;
    if (!file)
        return;
    for (i = 0; i < file->num_lines; i++)
        TRACKED_FREE(file->lines[i]);
    for (i = 0; i < file->num_comments; i++) {
        TRACKED_FREE(file->comments[i].text);
        TRACKED_FREE(file->comments[i].file_path);
    }
    TRACKED_FREE(file->lines);
    TRACKED_FREE(file->comments);
    TRACKED_FREE(file->path);
    TRACKED_FREE(file->short_name);
    memset(file, 0, sizeof(*file));
}
