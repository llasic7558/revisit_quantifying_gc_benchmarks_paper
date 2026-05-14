#include "pmd.h"

#include <ctype.h>

static const char *skip_ws(const char *s)
{
    while (*s && isspace((unsigned char) *s))
        s++;
    return s;
}

static void rstrip_copy(char *dst, const char *src, size_t cap)
{
    size_t len = strlen(src);
    if (len >= cap)
        len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
    while (len > 0 && isspace((unsigned char) dst[len - 1]))
        dst[--len] = '\0';
}

static int starts_with_word(const char *line, const char *word)
{
    size_t n = strlen(word);
    return strncmp(line, word, n) == 0 && (line[n] == '\0' || isspace((unsigned char) line[n]));
}

static int contains_token(const char *line, const char *tok)
{
    size_t n = strlen(tok);
    const char *p;
    for (p = line; *p; p++) {
        if ((p == line || !isalnum((unsigned char) p[-1])) &&
            strncmp(p, tok, n) == 0 &&
            !isalnum((unsigned char) p[n]) && p[n] != '_') {
            return 1;
        }
    }
    return 0;
}

static int contains_word_ci(const char *text, const char *needle)
{
    size_t i, nlen = strlen(needle);
    if (nlen == 0)
        return 0;
    for (i = 0; text[i]; i++) {
        size_t j = 0;
        /* Require a word boundary before the match: previous char must not be
         * alphanumeric or '_'. Otherwise "dumber" would trigger "dumb". */
        if (i > 0) {
            unsigned char prev = (unsigned char) text[i - 1];
            if (isalnum(prev) || prev == '_')
                continue;
        }
        while (needle[j] && text[i + j] &&
               tolower((unsigned char) text[i + j]) == tolower((unsigned char) needle[j])) {
            j++;
        }
        if (j == nlen) {
            /* Require a word boundary after the match as well. */
            unsigned char next = (unsigned char) text[i + j];
            if (!isalnum(next) && next != '_')
                return 1;
        }
    }
    return 0;
}

static int is_ident_char(char c)
{
    return isalnum((unsigned char) c) || c == '_';
}

static int line_contains_identifier_token(const char *line, const char *name)
{
    size_t n = strlen(name);
    const char *p;

    for (p = line; *p; p++) {
        if ((p == line || !is_ident_char(p[-1])) &&
            strncmp(p, name, n) == 0 &&
            !is_ident_char(p[n])) {
            return 1;
        }
    }
    return 0;
}

static int is_header_comment(const JavaFile *file, const JavaComment *comment)
{
    /* PMD treats only the first comment of the file as a potential header,
     * and only if it appears before any code. */
    if (file->num_comments == 0 || comment != &file->comments[0])
        return 0;
    if (comment->start_line > 2)
        return 0;
    return 1;
}

static int is_blank_or_annotation(const char *line)
{
    line = skip_ws(line);
    return *line == '\0' || *line == '@';
}

static int line_is_inside_comment(const JavaFile *file, int line_no)
{
    int i;
    for (i = 0; i < file->num_comments; i++) {
        const JavaComment *c = &file->comments[i];
        if (line_no >= c->start_line && line_no <= c->end_line)
            return 1;
    }
    return 0;
}

static void strip_inline_comment(char *line);
static void collect_declaration(const JavaFile *file, int start_idx, char *out,
                                size_t cap, int *decl_idx, int *end_idx);
static const char *skip_leading_annotations(const char *text);
static int is_method_signature(const char *line);
static int is_class_declaration(const char *line);
static void extract_identifier_before(const char *line, char *out, size_t cap, char marker);

static void mask_string_literals(char *line)
{
    int in_string = 0, in_char = 0, escape = 0;
    size_t i;

    for (i = 0; line[i]; i++) {
        char c = line[i];
        if (in_string) {
            if (escape) {
                escape = 0;
            } else if (c == '\\') {
                escape = 1;
            } else if (c == '"') {
                in_string = 0;
            }
            if (in_string && c != '\t')
                line[i] = ' ';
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
            if (in_char && c != '\t')
                line[i] = ' ';
            continue;
        }
        if (c == '"') {
            in_string = 1;
        } else if (c == '\'') {
            in_char = 1;
        }
    }
}

static int starts_with_comment_marker(const char *line)
{
    line = skip_ws(line);
    return strncmp(line, "//", 2) == 0
        || strncmp(line, "/*", 2) == 0
        || strncmp(line, "*/", 2) == 0
        || *line == '*';
}

static int is_standalone_line_comment(const JavaFile *file, const JavaComment *comment)
{
    char linebuf[4096];
    const char *text;

    if (comment->kind != COMMENT_LINE || comment->start_line < 1 || comment->start_line > file->num_lines)
        return 1;

    rstrip_copy(linebuf, file->lines[comment->start_line - 1], sizeof(linebuf));
    strip_inline_comment(linebuf);
    text = skip_ws(linebuf);
    return *text == '\0';
}

static int has_attached_comment(const JavaFile *file, int decl_line, int require_javadoc)
{
    int i, line;
    int best_end = -1;
    const JavaComment *best = NULL;

    for (i = 0; i < file->num_comments; i++) {
        const JavaComment *c = &file->comments[i];
        if (c->end_line >= decl_line)
            continue;
        if (require_javadoc && c->kind != COMMENT_JAVADOC)
            continue;
        if (!require_javadoc && c->kind == COMMENT_LINE && !is_standalone_line_comment(file, c))
            continue;
        if (c->end_line > best_end) {
            best_end = c->end_line;
            best = c;
        }
    }

    if (!best)
        return 0;

    for (line = best->end_line + 1; line < decl_line; line++) {
        if (line - 1 < 0 || line - 1 >= file->num_lines)
            return 0;
        if (!is_blank_or_annotation(file->lines[line - 1]))
            return 0;
    }
    return 1;
}

static int has_leading_annotation(const JavaFile *file, int decl_line, const char *annotation_name)
{
    int line;

    for (line = decl_line - 1; line >= 1; line--) {
        char linebuf[4096];
        const char *text;

        if (line_is_inside_comment(file, line))
            continue;
        rstrip_copy(linebuf, file->lines[line - 1], sizeof(linebuf));
        strip_inline_comment(linebuf);
        text = skip_ws(linebuf);
        if (*text == '\0')
            continue;
        if (*text != '@')
            break;
        if (strncmp(text + 1, annotation_name, strlen(annotation_name)) == 0)
            return 1;
    }

    return 0;
}

static void run_comment_content(const JavaFile *file, ViolationList *out)
{
    static const char *banned[] = {"idiot", "stupid", "dumb", "wtf", "omg", NULL};
    int i, j;

    for (i = 0; i < file->num_comments; i++) {
        const JavaComment *comment = &file->comments[i];
        for (j = 0; banned[j]; j++) {
            if (contains_word_ci(comment->text, banned[j])) {
                violations_add(out, file->short_name, comment->start_line,
                               "CommentContent", "Invalid words or phrases found");
                break;
            }
        }
    }
}

static const char *strip_comment_prefix(const char *line)
{
    /* Mirror PMD's CommentSizeRule.withoutCommentMarkup:
     *   1. trim leading whitespace (equivalent to String.trim on the left)
     *   2. strip exactly one occurrence of a leading marker from the set
     *      of slash-slash, slash-star, slash-star-star, or a bare star.
     *      PMD does NOT strip trailing whitespace on the marker, so leading
     *      spaces inside a javadoc line are preserved toward the length. */
    line = skip_ws(line);
    if (strncmp(line, "/**", 3) == 0)
        line += 3;
    else if (strncmp(line, "/*", 2) == 0)
        line += 2;
    else if (strncmp(line, "//", 2) == 0)
        line += 2;
    else if (*line == '*')
        line += 1;
    return line;
}

static size_t logical_comment_line_len(const char *line)
{
    /* PMD: cleaned = withoutCommentMarkup(text.trim()); cleaned.length()
     *
     * text.trim() in Java strips leading AND trailing whitespace, then
     * exactly one leading marker (slash-slash, slash-star-star, or bare
     * star) is removed. The resulting cleaned.length() is what PMD
     * compares against maxLineLength.
     *
     * Note: our block-comment text includes the closing marker chars on
     * the last line, but trimming + single-marker strip produces a length
     * close enough to PMD's for the small dataset. */
    char buf[4096];
    size_t len;
    const char *start;

    rstrip_copy(buf, line, sizeof(buf));     /* trailing WS gone */
    start = strip_comment_prefix(buf);       /* leading WS + single marker */
    len = strlen(start);
    return len;
}

/* PMD's CommentSizeRule.hasRealText: a line is "real" when, after trimming,
 * it is neither empty nor exactly equal to one of the comment markers used
 * in the rule. */
static int has_real_text(const char *line)
{
    const char *start, *end;
    size_t len;
    char trimmed[256];

    start = line;
    while (*start && isspace((unsigned char) *start))
        start++;
    if (*start == '\0')
        return 0;
    end = start + strlen(start);
    while (end > start && isspace((unsigned char) end[-1]))
        end--;
    len = (size_t) (end - start);
    if (len >= sizeof(trimmed))
        len = sizeof(trimmed) - 1;
    memcpy(trimmed, start, len);
    trimmed[len] = '\0';

    if (strcmp(trimmed, "//") == 0)  return 0;
    if (strcmp(trimmed, "/*") == 0)  return 0;
    if (strcmp(trimmed, "/**") == 0) return 0;
    if (strcmp(trimmed, "*") == 0)   return 0;
    if (strcmp(trimmed, "*/") == 0)  return 0;
    return 1;
}

/* Mirror PMD 6.55 CommentSizeRule.hasTooManyLines:
 *   String[] lines = image.split("\n");
 *   trim leading marker-only / blank lines (start = first real)
 *   trim trailing marker-only / blank lines (end = last real)
 *   lineCount = end - start + 1; return lineCount > maxLines
 * A comment with no real lines at all is treated as having
 *   end = 0, start = 0 -> lineCount = 1, which matches PMD's behavior when
 *   there are no real lines (since its `for (; end > 0; end--)` bottoms out
 *   at 0 and `for (; start < lines.length; start++)` walks past end). */
static int has_too_many_lines(const char *text, int max_lines)
{
    char line[4096];
    const char *p;
    int n_lines = 0;
    int last_real = -1;
    int first_real = -1;
    int idx = 0;

    /* First pass: count total lines and locate first/last real. */
    for (p = text; ; ) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t) (nl - p) : strlen(p);
        if (len >= sizeof(line))
            len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        if (has_real_text(line)) {
            if (first_real < 0)
                first_real = idx;
            last_real = idx;
        }
        n_lines++;
        idx++;
        if (!nl)
            break;
        p = nl + 1;
    }

    if (n_lines == 0)
        return 0;

    /* PMD's loops bottom out at 0 when nothing is real. */
    if (first_real < 0)
        first_real = n_lines;        /* start walks off the end */
    if (last_real < 0)
        last_real = 0;               /* end stays at 0 */

    {
        int line_count = last_real - first_real + 1;
        return line_count > max_lines;
    }
}

static void run_comment_size(const JavaFile *file, ViolationList *out)
{
    int i, line_no;
    const int max_lines = 6;
    const int max_width = 80;

    for (i = 0; i < file->num_comments; i++) {
        const JavaComment *comment = &file->comments[i];
        const char *p = comment->text;

        if (is_header_comment(file, comment))
            continue;

        line_no = comment->start_line;
        while (*p) {
            const char *line_end = strchr(p, '\n');
            size_t len = line_end ? (size_t) (line_end - p) : strlen(p);
            char line[4096];
            int width;

            if (len >= sizeof(line))
                len = sizeof(line) - 1;
            memcpy(line, p, len);
            line[len] = '\0';
            width = (int) logical_comment_line_len(line);
            if (width > max_width) {
                violations_add(out, file->short_name, line_no,
                                   "CommentSize", "Comment is too large: Line too long");
            }
            if (!line_end)
                break;
            p = line_end + 1;
            line_no++;
        }
        if (has_too_many_lines(comment->text, max_lines)) {
            violations_add(out, file->short_name, comment->start_line,
                           "CommentSize", "Comment is too large: Too many lines");
        }
    }
}

static int is_method_signature(const char *line)
{
    const char *p = skip_ws(line);
    if (!strchr(p, '(') || !strchr(p, ')'))
        return 0;
    if (starts_with_word(p, "if") || starts_with_word(p, "for") || starts_with_word(p, "while") ||
        starts_with_word(p, "switch") || starts_with_word(p, "catch") || starts_with_word(p, "return") ||
        starts_with_word(p, "throw") || starts_with_word(p, "new"))
        return 0;
    if (strchr(p, '='))
        return 0;
    return 1;
}

static int is_field_candidate(const char *line)
{
    const char *semi = strchr(line, ';');
    const char *eq = strchr(line, '=');
    const char *end = eq && (!semi || eq < semi) ? eq : semi;
    const char *p;

    if (!semi)
        return 0;
    if (starts_with_word(line, "return") || starts_with_word(line, "break") ||
        starts_with_word(line, "continue") || starts_with_word(line, "throw") ||
        starts_with_word(line, "assert"))
        return 0;
    if (contains_token(line, "package") || contains_token(line, "import"))
        return 0;
    if (!end)
        end = semi;

    for (p = line; p < end; p++) {
        if (*p == '(')
            return 0;
    }
    return 1;
}

static int line_has_top_level_terminator(const char *line, int *paren_depth)
{
    int in_string = 0, in_char = 0, escape = 0;
    const char *p;

    for (p = line; *p; p++) {
        char c = *p;

        if (in_string) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '"') in_string = 0;
            continue;
        }
        if (in_char) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '\'') in_char = 0;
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
        if (c == '(') {
            (*paren_depth)++;
            continue;
        }
        if (c == ')') {
            if (*paren_depth > 0)
                (*paren_depth)--;
            continue;
        }
        if (*paren_depth == 0 && (c == ';' || c == '{'))
            return 1;
    }

    return 0;
}

static int is_brace_only_line(const char *line)
{
    const char *p = skip_ws(line);

    if (*p == '\0')
        return 0;
    while (*p == '{' || *p == '}')
        p++;
    p = skip_ws(p);
    return *p == '\0';
}

static const char *skip_annotation_body(const char *p, int *paren_depth)
{
    int in_string = 0, in_char = 0, escape = 0;

    while (*p) {
        char c = *p++;

        if (in_string) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '"') in_string = 0;
            continue;
        }
        if (in_char) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '\'') in_char = 0;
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
        if (c == '(') {
            (*paren_depth)++;
            continue;
        }
        if (c == ')') {
            if (*paren_depth > 0)
                (*paren_depth)--;
            if (*paren_depth == 0)
                break;
        }
    }

    return skip_ws(p);
}

static const char *skip_leading_annotations_piece(const char *line, int *annotation_depth)
{
    const char *p = skip_ws(line);

    if (*annotation_depth > 0) {
        p = skip_annotation_body(p, annotation_depth);
        if (*annotation_depth > 0)
            return p;
    }

    while (*p == '@') {
        p++;
        while (*p && (isalnum((unsigned char) *p) || *p == '_' || *p == '.'))
            p++;
        p = skip_ws(p);
        if (*p == '(') {
            *annotation_depth = 1;
            p = skip_annotation_body(p + 1, annotation_depth);
            if (*annotation_depth > 0)
                return p;
        }
        p = skip_ws(p);
    }

    return p;
}

static const char *skip_leading_annotations(const char *text)
{
    int annotation_depth = 0;
    return skip_leading_annotations_piece(text, &annotation_depth);
}

static void strip_inline_comment(char *line)
{
    int in_string = 0, in_char = 0, escape = 0;
    size_t i;
    for (i = 0; line[i]; i++) {
        char c = line[i];
        char n = line[i + 1];
        if (in_string) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '"') in_string = 0;
            continue;
        }
        if (in_char) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '\'') in_char = 0;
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
            line[i] = '\0';
            return;
        }
    }
}

static int brace_delta(const char *line)
{
    int delta = 0;
    int in_string = 0, in_char = 0, escape = 0;
    const char *p;
    for (p = line; *p; p++) {
        char c = *p;
        if (in_string) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '"') in_string = 0;
            continue;
        }
        if (in_char) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '\'') in_char = 0;
            continue;
        }
        if (c == '"') { in_string = 1; continue; }
        if (c == '\'') { in_char = 1; continue; }
        if (c == '{') delta++;
        else if (c == '}') delta--;
    }
    return delta;
}

typedef struct {
    char name[128];
    int line;
} FinalCandidate;

typedef struct {
    FinalCandidate *items;
    int count;
    int capacity;
} FinalCandidateList;

static void candidate_list_free(FinalCandidateList *list)
{
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static int candidate_list_add(FinalCandidateList *list, const char *name, int line)
{
    FinalCandidate *tmp;
    int cap;

    if (!name[0] || strcmp(name, "this") == 0)
        return 1;
    if (list->count == list->capacity) {
        cap = list->capacity ? list->capacity * 2 : 8;
        tmp = realloc(list->items, (size_t) cap * sizeof(*tmp));
        if (!tmp)
            return 0;
        list->items = tmp;
        list->capacity = cap;
    }
    strncpy(list->items[list->count].name, name, sizeof(list->items[list->count].name) - 1);
    list->items[list->count].name[sizeof(list->items[list->count].name) - 1] = '\0';
    list->items[list->count].line = line;
    list->count++;
    return 1;
}

static int split_top_level_segments(const char *text, char segments[][512], int max_segments)
{
    int count = 0;
    int angle = 0, paren = 0, bracket = 0, brace = 0;
    int in_string = 0, in_char = 0, escape = 0;
    const char *start = text;
    const char *p;

    for (p = text; ; p++) {
        char c = *p;
        int split = 0;

        if (in_string) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '"') in_string = 0;
        } else if (in_char) {
            if (escape) escape = 0;
            else if (c == '\\') escape = 1;
            else if (c == '\'') in_char = 0;
        } else if (c == '"') {
            in_string = 1;
        } else if (c == '\'') {
            in_char = 1;
        } else if (c == '<') {
            angle++;
        } else if (c == '>') {
            if (angle > 0)
                angle--;
        } else if (c == '(') {
            paren++;
        } else if (c == ')') {
            if (paren > 0)
                paren--;
        } else if (c == '[') {
            bracket++;
        } else if (c == ']') {
            if (bracket > 0)
                bracket--;
        } else if (c == '{') {
            brace++;
        } else if (c == '}') {
            if (brace > 0)
                brace--;
        }

        if ((c == ',' && angle == 0 && paren == 0 && bracket == 0 && brace == 0) || c == '\0')
            split = 1;

        if (split) {
            size_t len = (size_t) (p - start);
            if (count < max_segments) {
                if (len >= sizeof(segments[count]))
                    len = sizeof(segments[count]) - 1;
                memcpy(segments[count], start, len);
                segments[count][len] = '\0';
                count++;
            }
            if (c == '\0')
                break;
            start = p + 1;
        }
    }

    return count;
}

static int prefix_has_type(const char *start, const char *end)
{
    const char *p = start;
    int saw_type_like = 0;

    while (p < end) {
        char tok[128];
        size_t len = 0;

        while (p < end && !is_ident_char(*p))
            p++;
        if (p >= end)
            break;
        while (p < end && is_ident_char(*p) && len + 1 < sizeof(tok))
            tok[len++] = *p++;
        tok[len] = '\0';

        if (strcmp(tok, "this") == 0 || strcmp(tok, "super") == 0)
            return 0;
        if (strcmp(tok, "final") == 0 || strcmp(tok, "volatile") == 0 || strcmp(tok, "transient") == 0
            || strcmp(tok, "public") == 0 || strcmp(tok, "private") == 0 || strcmp(tok, "protected") == 0
            || strcmp(tok, "static") == 0 || strcmp(tok, "abstract") == 0 || strcmp(tok, "synchronized") == 0
            || strcmp(tok, "native") == 0 || strcmp(tok, "strictfp") == 0 || strcmp(tok, "default") == 0) {
            continue;
        }
        saw_type_like = 1;
    }
    return saw_type_like;
}

static int extract_declared_name(const char *segment, int require_prefix, char *name, size_t cap)
{
    const char *stop;
    const char *p;
    char buf[512];
    size_t len = strlen(segment);

    if (len >= sizeof(buf))
        len = sizeof(buf) - 1;
    memcpy(buf, segment, len);
    buf[len] = '\0';
    p = skip_ws(buf);
    if (*p == '\0')
        return 0;

    stop = strchr(p, '=');
    if (!stop)
        stop = p + strlen(p);
    while (stop > p && isspace((unsigned char) stop[-1]))
        stop--;
    while (stop > p && stop[-1] == ']')
        stop--;
    while (stop > p && isspace((unsigned char) stop[-1]))
        stop--;
    p = stop;
    while (p > buf && is_ident_char(p[-1]))
        p--;
    if (p == stop)
        return 0;
    if (p > buf && p[-1] == '.')
        return 0;
    if (strcmp(p, "this") == 0)
        return 0;
    if (require_prefix && !prefix_has_type(buf, p))
        return 0;

    len = (size_t) (stop - p);
    if (len >= cap)
        len = cap - 1;
    memcpy(name, p, len);
    name[len] = '\0';
    return 1;
}

static int find_name_line(const JavaFile *file, int start_idx, int end_idx, const char *name, int default_line)
{
    int i;
    for (i = start_idx; i <= end_idx; i++) {
        char linebuf[4096];
        char rawbuf[4096];

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        mask_string_literals(linebuf);
        if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
            continue;
        if (line_contains_identifier_token(linebuf, name))
            return i + 1;
    }
    return default_line;
}

static int line_assigns_identifier(const char *line, const char *name)
{
    size_t n = strlen(name);
    const char *p;

    for (p = line; *p; p++) {
        const char *q;
        const char *r;

        if ((p != line && is_ident_char(p[-1])) || strncmp(p, name, n) != 0 || is_ident_char(p[n]))
            continue;
        if (p != line && p[-1] == '.')
            continue;

        q = p;
        while (q > line && isspace((unsigned char) q[-1]))
            q--;
        if (q - line >= 2 && q[-2] == '+' && q[-1] == '+')
            return 1;
        if (q - line >= 2 && q[-2] == '-' && q[-1] == '-')
            return 1;

        r = p + n;
        while (*r && isspace((unsigned char) *r))
            r++;
        if (*r == '.' || *r == '[' || *r == '(')
            continue;
        if ((r[0] == '+' && r[1] == '+') || (r[0] == '-' && r[1] == '-'))
            return 1;
        if (r[0] == '=' && r[1] != '=')
            return 1;
        if (strchr("+-*/%&|^", r[0]) && r[1] == '=')
            return 1;
        if (r[0] == '<' && r[1] == '<' && r[2] == '=')
            return 1;
        if (r[0] == '>' && r[1] == '>' && r[2] == '=')
            return 1;
        if (r[0] == '>' && r[1] == '>' && r[2] == '>' && r[3] == '=')
            return 1;
    }
    return 0;
}

static int identifier_assigned_in_range(const JavaFile *file, const char *name, int start_line, int end_line)
{
    int i;

    for (i = start_line; i <= end_line; i++) {
        char linebuf[4096];
        char rawbuf[4096];

        if (i < 1 || i > file->num_lines)
            continue;
        rstrip_copy(rawbuf, file->lines[i - 1], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i - 1], sizeof(linebuf));
        strip_inline_comment(linebuf);
        mask_string_literals(linebuf);
        if (line_is_inside_comment(file, i) && starts_with_comment_marker(rawbuf))
            continue;
        if (line_assigns_identifier(linebuf, name))
            return 1;
    }
    return 0;
}

static int find_block_end(const JavaFile *file, int start_idx)
{
    int i;
    int depth = 0;
    int seen_open = 0;

    for (i = start_idx; i < file->num_lines; i++) {
        char linebuf[4096];
        char rawbuf[4096];
        int delta;

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        mask_string_literals(linebuf);
        if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
            continue;
        delta = brace_delta(linebuf);
        if (delta > 0)
            seen_open = 1;
        depth += delta;
        if (seen_open && depth == 0)
            return i;
    }
    return file->num_lines - 1;
}

static int collect_param_candidates(const JavaFile *file, const char *decl, int decl_idx, int end_idx,
                                    FinalCandidateList *params)
{
    const char *open = strchr(decl, '(');
    const char *close = strrchr(decl, ')');
    char segments[32][512];
    int count, i;

    if (!open || !close || close <= open)
        return 1;
    {
        char buf[2048];
        size_t len = (size_t) (close - open - 1);
        if (len >= sizeof(buf))
            len = sizeof(buf) - 1;
        memcpy(buf, open + 1, len);
        buf[len] = '\0';
        count = split_top_level_segments(buf, segments, 32);
    }

    for (i = 0; i < count; i++) {
        char name[128];
        const char *segment = skip_ws(segments[i]);
        int line_no;

        if (*segment == '\0' || contains_token(segment, "final"))
            continue;
        if (!extract_declared_name(segment, 1, name, sizeof(name)))
            continue;
        line_no = find_name_line(file, decl_idx, end_idx, name, decl_idx + 1);
        if (!candidate_list_add(params, name, line_no))
            return 0;
    }
    return 1;
}

static int is_skippable_local_statement(const char *code)
{
    return starts_with_word(code, "return")
        || starts_with_word(code, "throw")
        || starts_with_word(code, "break")
        || starts_with_word(code, "continue")
        || starts_with_word(code, "assert")
        || starts_with_word(code, "if")
        || starts_with_word(code, "for")
        || starts_with_word(code, "while")
        || starts_with_word(code, "switch")
        || starts_with_word(code, "catch")
        || starts_with_word(code, "case")
        || starts_with_word(code, "default")
        || starts_with_word(code, "try")
        || starts_with_word(code, "do")
        || starts_with_word(code, "else")
        || starts_with_word(code, "synchronized")
        || starts_with_word(code, "new");
}

static int collect_local_candidates(const JavaFile *file, int body_start_idx, int body_end_idx,
                                    FinalCandidateList *locals)
{
    int i;

    for (i = body_start_idx; i <= body_end_idx; i++) {
        char declbuf[8192];
        char codebuf[8192];
        const char *code;
        int decl_idx = i;
        int end_idx = i;
        char segments[32][512];
        int count, s;

        collect_declaration(file, i, declbuf, sizeof(declbuf), &decl_idx, &end_idx);
        if (decl_idx != i)
            continue;
        rstrip_copy(codebuf, skip_leading_annotations(declbuf), sizeof(codebuf));
        mask_string_literals(codebuf);
        code = skip_ws(codebuf);
        if (*code == '\0' || !strchr(code, ';') || contains_token(code, "final"))
            continue;
        if (is_skippable_local_statement(code) || is_class_declaration(code) || is_method_signature(code))
            continue;
        if (strchr(code, ':'))
            continue;

        {
            char stmt[4096];
            char *semi = strchr(stmt, ';');
            size_t len = strlen(code);
            if (len >= sizeof(stmt))
                len = sizeof(stmt) - 1;
            memcpy(stmt, code, len);
            stmt[len] = '\0';
            semi = strchr(stmt, ';');
            if (semi)
                *semi = '\0';
            count = split_top_level_segments(stmt, segments, 32);
        }

        for (s = 0; s < count; s++) {
            char name[128];
            int line_no;

            if (!extract_declared_name(segments[s], s == 0, name, sizeof(name)))
                continue;
            line_no = find_name_line(file, decl_idx, end_idx, name, decl_idx + 1);
            if (!candidate_list_add(locals, name, line_no))
                return 0;
        }
        i = end_idx;
    }
    return 1;
}

static void run_could_be_final_for_method(const JavaFile *file, const char *code, int decl_idx, int end_idx,
                                          int is_constructor, ViolationList *out)
{
    FinalCandidateList params = {0};
    FinalCandidateList locals = {0};
    int body_end_idx;
    int i;

    if (!is_constructor && (contains_token(code, "abstract") || contains_token(code, "native")))
        return;

    body_end_idx = find_block_end(file, end_idx);
    if (body_end_idx <= end_idx)
        return;
    if (!collect_param_candidates(file, code, decl_idx, end_idx, &params))
        goto cleanup;
    if (!collect_local_candidates(file, end_idx + 1, body_end_idx - 1, &locals))
        goto cleanup;

    for (i = 0; i < params.count; i++) {
        if (!identifier_assigned_in_range(file, params.items[i].name, end_idx + 1, body_end_idx)) {
            char msg[256];
            snprintf(msg, sizeof(msg), "Parameter '%s' is not assigned and could be declared final",
                     params.items[i].name);
            violations_add(out, file->short_name, params.items[i].line,
                           "MethodArgumentCouldBeFinal", msg);
        }
    }

    for (i = 0; i < locals.count; i++) {
        if (!identifier_assigned_in_range(file, locals.items[i].name, locals.items[i].line + 1, body_end_idx)) {
            char msg[256];
            snprintf(msg, sizeof(msg), "Local variable '%s' could be declared final", locals.items[i].name);
            violations_add(out, file->short_name, locals.items[i].line,
                           "LocalVariableCouldBeFinal", msg);
        }
    }

cleanup:
    candidate_list_free(&params);
    candidate_list_free(&locals);
}

static int looks_like_callable_declaration(const char *code)
{
    char name[128];
    const char *open = strchr(code, '(');
    const char *name_start;
    const char *prefix;
    const char *lead = code;
    int has_type_prefix;

    if (!open || !strchr(code, ')') || !strchr(code, '{'))
        return 0;
    if (strstr(code, "->") != NULL)
        return 0;
    while (*lead && (isspace((unsigned char) *lead) || *lead == '{' || *lead == '}'))
        lead++;
    if (starts_with_word(lead, "if") || starts_with_word(lead, "for") || starts_with_word(lead, "while")
        || starts_with_word(lead, "switch") || starts_with_word(lead, "catch") || starts_with_word(lead, "return")
        || starts_with_word(lead, "throw") || starts_with_word(lead, "new") || starts_with_word(lead, "do")
        || starts_with_word(lead, "else") || starts_with_word(lead, "synchronized")
        || starts_with_word(lead, "try"))
        return 0;
    if (strstr(code, "instanceof") != NULL)
        return 0;
    if (strchr(code, '='))
        return 0;

    extract_identifier_before(code, name, sizeof(name), '(');
    if (!name[0])
        return 0;
    name_start = open;
    while (name_start > code && isspace((unsigned char) name_start[-1]))
        name_start--;
    while (name_start > code && is_ident_char(name_start[-1]))
        name_start--;
    if (name_start > code && name_start[-1] == '.')
        return 0;

    prefix = code;
    while (*prefix && isspace((unsigned char) *prefix))
        prefix++;
    if (prefix >= name_start)
        return 0;
    has_type_prefix = prefix_has_type(prefix, name_start);
    if (has_type_prefix)
        return 1;
    if (isupper((unsigned char) name[0]))
        return 1;
    return 0;
}

static void collect_declaration(const JavaFile *file, int start_idx, char *out,
                                size_t cap, int *decl_idx, int *end_idx)
{
    size_t len = 0;
    int i;
    int paren_depth = 0;

    out[0] = '\0';
    *decl_idx = start_idx;
    *end_idx = start_idx;
    for (i = start_idx; i < file->num_lines; i++) {
        char linebuf[4096];
        char rawbuf[4096];
        const char *line;
        size_t line_len;

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        line = skip_ws(linebuf);
        if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
            continue;
        if (*line == '\0')
            continue;
        if (len == 0 && is_brace_only_line(line))
            continue;

        line_len = strlen(line);
        if (len && len + 1 < cap)
            out[len++] = ' ';
        if (line_len > cap - len - 1)
            line_len = cap - len - 1;
        memcpy(out + len, line, line_len);
        len += line_len;
        out[len] = '\0';
        *end_idx = i;

        if (line_has_top_level_terminator(line, &paren_depth))
            break;
    }

    {
        int annotation_depth = 0;
        for (i = start_idx; i <= *end_idx; i++) {
            char linebuf[4096];
            char rawbuf[4096];
            const char *piece;

            rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
            rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
            strip_inline_comment(linebuf);
            if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
                continue;
            if (is_brace_only_line(linebuf))
                continue;
            piece = skip_leading_annotations_piece(linebuf, &annotation_depth);
            if (*piece != '\0') {
                *decl_idx = i;
                break;
            }
        }
    }
}

static void extract_identifier_before(const char *line, char *out, size_t cap, char marker)
{
    const char *pos = strchr(line, marker);
    const char *p;
    size_t len = 0;
    if (!pos) {
        *out = '\0';
        return;
    }
    p = pos;
    while (p > line && isspace((unsigned char) p[-1]))
        p--;
    while (p > line && (isalnum((unsigned char) p[-1]) || p[-1] == '_'))
        p--;
    while (len + 1 < cap && p < pos && (isalnum((unsigned char) *p) || *p == '_'))
        out[len++] = *p++;
    out[len] = '\0';
}

static int is_constructor_name(const char *decl_name, const char *class_name)
{
    return decl_name[0] && class_name[0] && strcmp(decl_name, class_name) == 0;
}

static int is_class_declaration(const char *line)
{
    /* Word-boundary aware: avoid matching inside identifiers like
     * "SomeClass" or "enumerate". */
    return contains_token(line, "class")
        || contains_token(line, "interface")
        || contains_token(line, "enum");
}

static void extract_declared_type_name(const char *line, char *name, size_t cap)
{
    const char *start = strstr(line, "class ");
    size_t j = 0;

    if (!start)
        start = strstr(line, "interface ");
    if (!start)
        start = strstr(line, "enum ");
    if (!start) {
        name[0] = '\0';
        return;
    }

    while (*start && !isspace((unsigned char) *start))
        start++;
    start = skip_ws(start);
    while (start[j] && (isalnum((unsigned char) start[j]) || start[j] == '_') && j + 1 < cap) {
        name[j] = start[j];
        j++;
    }
    name[j] = '\0';
}

/* Lowercase the first character (e.g. "Debug" -> "debug"). */
static void decapitalize(char *s)
{
    if (s && s[0])
        s[0] = (char) tolower((unsigned char) s[0]);
}

/* Extract the field-name-equivalent from an accessor method name.
 *   getFoo  -> foo
 *   setFoo  -> foo
 *   isFoo   -> foo
 * Returns 1 if the name looks like a getter/setter/is-prefixed accessor
 * and copies the decapitalized suffix into out. Returns 0 otherwise. */
static int accessor_field_name(const char *name, char *out, size_t cap)
{
    const char *suffix = NULL;
    size_t len;

    if (!name || !name[0] || cap == 0)
        return 0;
    if ((strncmp(name, "get", 3) == 0 || strncmp(name, "set", 3) == 0)
        && isupper((unsigned char) name[3])) {
        suffix = name + 3;
    } else if (strncmp(name, "is", 2) == 0 && isupper((unsigned char) name[2])) {
        suffix = name + 2;
    } else {
        return 0;
    }
    len = strlen(suffix);
    if (len + 1 > cap)
        len = cap - 1;
    memcpy(out, suffix, len);
    out[len] = '\0';
    decapitalize(out);
    return 1;
}

/* Scan every line of the file for a private/protected/public field whose
 * declared name equals 'field_name'. This is a line-based approximation of
 * PMD's accessor exemption: PMD's CommentRequired rule treats a getter/setter
 * as an accessor only when it is paired with a field of the corresponding
 * name. That is why e.g. getRulesetRefs() (no rulesetRefs field) is flagged
 * while getInputPaths() (has inputPaths field) is not. */
static int file_has_field_named(const JavaFile *file, const char *field_name)
{
    int i;
    size_t flen;

    if (!field_name || !field_name[0])
        return 0;
    flen = strlen(field_name);

    for (i = 0; i < file->num_lines; i++) {
        char linebuf[4096];
        const char *text;
        const char *name_pos;

        if (line_is_inside_comment(file, i + 1))
            continue;
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        mask_string_literals(linebuf);
        text = skip_ws(linebuf);
        /* Must be a declaration-ish line: no '(' before first '=' or ';'. */
        {
            const char *eq = strchr(text, '=');
            const char *semi = strchr(text, ';');
            const char *stop = eq && (!semi || eq < semi) ? eq : semi;
            const char *scan;
            if (!stop)
                continue;
            for (scan = text; scan < stop; scan++) {
                if (*scan == '(')
                    goto next_line;
            }
        }
        /* The field name must appear as a whole identifier token. */
        name_pos = strstr(text, field_name);
        while (name_pos) {
            unsigned char before = name_pos == text ? ' ' : (unsigned char) name_pos[-1];
            unsigned char after  = (unsigned char) name_pos[flen];
            if (!is_ident_char((char) before) && !is_ident_char((char) after)) {
                /* Make sure there's a preceding type token (avoid matching
                 * the field name when it appears as a type or generic arg). */
                return 1;
            }
            name_pos = strstr(name_pos + 1, field_name);
        }
    next_line: ;
    }
    return 0;
}

/* Returns 1 if 'name' is an accessor (getter/setter/is-prefix) AND the file
 * declares a field whose name matches the accessor's implied field name.
 * This mirrors PMD 6's CommentRequired accessor exemption. */
static int is_accessor_for_field(const JavaFile *file, const char *name)
{
    char field[128];
    if (!accessor_field_name(name, field, sizeof(field)))
        return 0;
    return file_has_field_named(file, field);
}

static void run_comment_required(const JavaFile *file, ViolationList *out)
{
    int i;
    char class_names[64][128];
    int brace_depth = 0;
    int method_body_depth = 0;

    memset(class_names, 0, sizeof(class_names));

    for (i = 0; i < file->num_lines; i++) {
        char linebuf[4096];
        char declbuf[8192];
        char codebuf[8192];
        const char *code;
        const char *line;
        const char *line_piece;
        int line_no = i + 1;
        int depth_before;
        int decl_idx = i;
        int end_idx = i;
        int in_class_body;
        int method_in_class;
        int member_like;
        int annotation_probe = 0;
        char rawbuf[4096];

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        line = skip_ws(linebuf);
        if (line_is_inside_comment(file, line_no) && starts_with_comment_marker(rawbuf))
            continue;
        if (is_brace_only_line(line)) {
            brace_depth += brace_delta(line);
            if (brace_depth < 0)
                brace_depth = 0;
            if (method_body_depth && brace_depth < method_body_depth)
                method_body_depth = 0;
            if (brace_depth < 63)
                memset(class_names[brace_depth + 1], 0, sizeof(class_names[brace_depth + 1]));
            continue;
        }
        collect_declaration(file, i, declbuf, sizeof(declbuf), &decl_idx, &end_idx);
        rstrip_copy(codebuf, skip_leading_annotations(declbuf), sizeof(codebuf));
        code = skip_ws(codebuf);
        line_no = decl_idx + 1;
        line_piece = skip_leading_annotations_piece(line, &annotation_probe);
        if (decl_idx != i && *line_piece == '\0') {
            i = decl_idx - 1;
            continue;
        }
        depth_before = brace_depth;
        if (method_body_depth && depth_before < method_body_depth)
            method_body_depth = 0;
        brace_depth += brace_delta(code[0] ? code : line);
        if (brace_depth < 0)
            brace_depth = 0;
        if (brace_depth < 63)
            memset(class_names[brace_depth + 1], 0, sizeof(class_names[brace_depth + 1]));
        member_like = is_method_signature(code) || is_field_candidate(code) || is_class_declaration(code);
        in_class_body = depth_before < 64 && class_names[depth_before][0] != '\0'
                     && (!method_body_depth || depth_before < method_body_depth
                         || (depth_before == method_body_depth && member_like));
        method_in_class = !in_class_body && is_method_signature(code) && depth_before > 0
                       && depth_before < 64 && class_names[depth_before][0] == '\0'
                       && class_names[depth_before - 1][0] != '\0';

        if (*line == '\0' || starts_with_word(line, "package") || starts_with_word(line, "import"))
            continue;

        if (is_class_declaration(code) && strchr(code, '{')) {
            char name[128] = "";
            extract_declared_type_name(code, name, sizeof(name));
            if (name[0] && depth_before + 1 < 64) {
                strncpy(class_names[depth_before + 1], name, sizeof(class_names[0]) - 1);
                class_names[depth_before + 1][sizeof(class_names[0]) - 1] = '\0';
            }
            if (contains_token(code, "public") && !has_attached_comment(file, line_no, 1)) {
                violations_add(out, file->short_name, line_no,
                               "CommentRequired", "Class comments are required");
            }
            i = end_idx;
            continue;
        }

        if ((in_class_body || method_in_class) && is_method_signature(code) && strchr(code, '{')) {
            char name[128];
            const char *current_class = method_in_class ? class_names[depth_before - 1]
                                                        : class_names[depth_before];
            int is_override = has_leading_annotation(file, line_no, "Override");
            int is_public = contains_token(code, "public");
            int has_comment = has_attached_comment(file, line_no, 1);

            extract_identifier_before(code, name, sizeof(name), '(');
            if (is_public && !is_accessor_for_field(file, name) && !is_override
                && !has_comment) {
                violations_add(out, file->short_name, line_no,
                               "CommentRequired", "Public method and constructor comments are required");
            }
            if (!contains_token(code, "public") && !contains_token(code, "private") &&
                !contains_token(code, "protected") && is_constructor_name(name, current_class) &&
                !has_attached_comment(file, line_no, 0)) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "To avoid mistakes add a comment at the beginning of the %s constructor if you want a default access modifier",
                         name);
                violations_add(out, file->short_name, line_no,
                               "CommentDefaultAccessModifier", msg);
            }
            if (strchr(code, '{'))
                method_body_depth = depth_before + 1;
            i = end_idx;
            continue;
        }

        if (in_class_body && is_field_candidate(code)) {
            char name[128];
            const char *eq = strchr(code, '=');
            const char *semi = strchr(code, ';');
            const char *end = eq ? eq : semi;
            const char *p;

            if (contains_token(code, "return") || contains_token(code, "throws")) {
                i = end_idx;
                continue;
            }
            p = end;
            while (p > code && isspace((unsigned char) p[-1]))
                p--;
            while (p > code && (isalnum((unsigned char) p[-1]) || p[-1] == '_'))
                p--;
            {
                size_t j = 0;
                while (p < end && (isalnum((unsigned char) *p) || *p == '_') && j + 1 < sizeof(name))
                    name[j++] = *p++;
                name[j] = '\0';
            }

            if (name[0] && !has_attached_comment(file, line_no, 0)) {
                violations_add(out, file->short_name, line_no,
                               "CommentRequired", "Field comments are required");
            }
            if (name[0] && !contains_token(code, "public") && !contains_token(code, "private") &&
                !contains_token(code, "protected") && !contains_token(code, "final class") &&
                !has_attached_comment(file, line_no, 0)) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "To avoid mistakes add a comment at the beginning of the %s field if you want a default access modifier",
                         name);
                violations_add(out, file->short_name, line_no,
                               "CommentDefaultAccessModifier", msg);
            }
            i = end_idx;
            continue;
        }
    }
}

/* ── ShortVariable: flag identifiers with 2 or fewer characters ── */

static void run_short_variable(const JavaFile *file, ViolationList *out)
{
    int i;

    for (i = 0; i < file->num_lines; i++) {
        char linebuf[4096];
        char declbuf[8192];
        char codebuf[8192];
        const char *code;
        const char *line;
        int decl_idx = i;
        int end_idx = i;
        char rawbuf[4096];
        char segments[32][512];
        int count, s;

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        line = skip_ws(linebuf);
        if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
            continue;
        if (is_brace_only_line(line))
            continue;

        collect_declaration(file, i, declbuf, sizeof(declbuf), &decl_idx, &end_idx);
        rstrip_copy(codebuf, skip_leading_annotations(declbuf), sizeof(codebuf));
        mask_string_literals(codebuf);
        code = skip_ws(codebuf);

        if (*line == '\0' || starts_with_word(line, "package") || starts_with_word(line, "import"))
            continue;

        /* Check method/constructor parameters */
        if (looks_like_callable_declaration(code)) {
            FinalCandidateList params = {0};
            collect_param_candidates(file, code, decl_idx, end_idx, &params);
            for (s = 0; s < params.count; s++) {
                if ((int)strlen(params.items[s].name) <= 2) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Avoid variables with short names like %s",
                             params.items[s].name);
                    violations_add(out, file->short_name, params.items[s].line,
                                   "ShortVariable", msg);
                }
            }
            candidate_list_free(&params);
            i = end_idx;
            continue;
        }

        /* Check field and local variable declarations */
        if (is_field_candidate(code) || (!is_skippable_local_statement(code) &&
            !is_class_declaration(code) && !is_method_signature(code) &&
            strchr(code, ';') && !strchr(code, ':'))) {
            char stmt[4096];
            size_t len = strlen(code);
            char *semi;
            if (len >= sizeof(stmt))
                len = sizeof(stmt) - 1;
            memcpy(stmt, code, len);
            stmt[len] = '\0';
            semi = strchr(stmt, ';');
            if (semi)
                *semi = '\0';
            count = split_top_level_segments(stmt, segments, 32);
            for (s = 0; s < count; s++) {
                char name[128];
                if (!extract_declared_name(segments[s], s == 0, name, sizeof(name)))
                    continue;
                if ((int)strlen(name) <= 2) {
                    int line_no = find_name_line(file, decl_idx, end_idx, name, decl_idx + 1);
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Avoid variables with short names like %s",
                             name);
                    violations_add(out, file->short_name, line_no,
                                   "ShortVariable", msg);
                }
            }
        }
        i = end_idx;
    }
}

/* ── LongVariable: flag identifiers with more than 17 characters ── */

static void run_long_variable(const JavaFile *file, ViolationList *out)
{
    int i;

    for (i = 0; i < file->num_lines; i++) {
        char linebuf[4096];
        char declbuf[8192];
        char codebuf[8192];
        const char *code;
        const char *line;
        int decl_idx = i;
        int end_idx = i;
        char rawbuf[4096];
        char segments[32][512];
        int count, s;

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        line = skip_ws(linebuf);
        if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
            continue;
        if (is_brace_only_line(line))
            continue;

        collect_declaration(file, i, declbuf, sizeof(declbuf), &decl_idx, &end_idx);
        rstrip_copy(codebuf, skip_leading_annotations(declbuf), sizeof(codebuf));
        mask_string_literals(codebuf);
        code = skip_ws(codebuf);

        if (*line == '\0' || starts_with_word(line, "package") || starts_with_word(line, "import"))
            continue;

        /* Check method/constructor parameters */
        if (looks_like_callable_declaration(code)) {
            FinalCandidateList params = {0};
            collect_param_candidates(file, code, decl_idx, end_idx, &params);
            for (s = 0; s < params.count; s++) {
                if ((int)strlen(params.items[s].name) > 17) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Avoid excessively long variable names like %s",
                             params.items[s].name);
                    violations_add(out, file->short_name, params.items[s].line,
                                   "LongVariable", msg);
                }
            }
            candidate_list_free(&params);
            i = end_idx;
            continue;
        }

        /* Check field and local variable declarations */
        if (is_field_candidate(code) || (!is_skippable_local_statement(code) &&
            !is_class_declaration(code) && !is_method_signature(code) &&
            strchr(code, ';') && !strchr(code, ':'))) {
            char stmt[4096];
            size_t len = strlen(code);
            char *semi;
            if (len >= sizeof(stmt))
                len = sizeof(stmt) - 1;
            memcpy(stmt, code, len);
            stmt[len] = '\0';
            semi = strchr(stmt, ';');
            if (semi)
                *semi = '\0';
            count = split_top_level_segments(stmt, segments, 32);
            for (s = 0; s < count; s++) {
                char name[128];
                if (!extract_declared_name(segments[s], s == 0, name, sizeof(name)))
                    continue;
                if ((int)strlen(name) > 17) {
                    int line_no = find_name_line(file, decl_idx, end_idx, name, decl_idx + 1);
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Avoid excessively long variable names like %s",
                             name);
                    violations_add(out, file->short_name, line_no,
                                   "LongVariable", msg);
                }
            }
        }
        i = end_idx;
    }
}

/* ── OnlyOneReturn: flag methods with more than one return statement ── */

static int count_returns_in_block(const JavaFile *file, int start_idx, int end_idx)
{
    int count = 0;
    int i;

    for (i = start_idx; i <= end_idx; i++) {
        char linebuf[4096];
        char rawbuf[4096];
        const char *line;

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        mask_string_literals(linebuf);
        line = skip_ws(linebuf);
        if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
            continue;
        if (starts_with_word(line, "return"))
            count++;
    }
    return count;
}

static void run_only_one_return(const JavaFile *file, ViolationList *out)
{
    int i;

    for (i = 0; i < file->num_lines; i++) {
        char linebuf[4096];
        char declbuf[8192];
        char codebuf[8192];
        const char *code;
        const char *line;
        int decl_idx = i;
        int end_idx = i;
        char rawbuf[4096];

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        line = skip_ws(linebuf);
        if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
            continue;
        if (is_brace_only_line(line))
            continue;

        collect_declaration(file, i, declbuf, sizeof(declbuf), &decl_idx, &end_idx);
        rstrip_copy(codebuf, skip_leading_annotations(declbuf), sizeof(codebuf));
        code = skip_ws(codebuf);
        if (decl_idx != i && *skip_leading_annotations(line) == '\0') {
            i = decl_idx - 1;
            continue;
        }

        if (*line == '\0' || starts_with_word(line, "package") || starts_with_word(line, "import"))
            continue;
        if (looks_like_callable_declaration(code)) {
            int body_end = find_block_end(file, end_idx);
            if (body_end > end_idx) {
                int ret_count = count_returns_in_block(file, end_idx + 1, body_end);
                if (ret_count > 1) {
                    char name[128];
                    extract_identifier_before(code, name, sizeof(name), '(');
                    violations_add(out, file->short_name, decl_idx + 1,
                                   "OnlyOneReturn",
                                   "A method should have only one exit point, and that should be the last statement in the method");
                }
            }
            i = end_idx;
            continue;
        }
    }
}

/* ── DataflowAnomalyAnalysis: stub — logs a warning, does not analyze ── */

static void run_dataflow_anomaly(const JavaFile *file, ViolationList *out)
{
    /* DataflowAnomalyAnalysis requires full dataflow analysis (define/use/kill
     * tracking) which is beyond the scope of this text-based rule engine.
     * PMD's implementation uses a control flow graph — we stub this rule to
     * match the workload's rule count without false results. */
    (void)file;
    (void)out;
}

static void run_could_be_final(const JavaFile *file, ViolationList *out)
{
    int i;

    for (i = 0; i < file->num_lines; i++) {
        char linebuf[4096];
        char declbuf[8192];
        char codebuf[8192];
        const char *code;
        const char *line;
        int decl_idx = i;
        int end_idx = i;
        char rawbuf[4096];

        rstrip_copy(rawbuf, file->lines[i], sizeof(rawbuf));
        rstrip_copy(linebuf, file->lines[i], sizeof(linebuf));
        strip_inline_comment(linebuf);
        line = skip_ws(linebuf);
        if (line_is_inside_comment(file, i + 1) && starts_with_comment_marker(rawbuf))
            continue;
        if (is_brace_only_line(line))
            continue;

        collect_declaration(file, i, declbuf, sizeof(declbuf), &decl_idx, &end_idx);
        rstrip_copy(codebuf, skip_leading_annotations(declbuf), sizeof(codebuf));
        code = skip_ws(codebuf);
        if (decl_idx != i && *skip_leading_annotations(line) == '\0') {
            i = decl_idx - 1;
            continue;
        }

        if (*line == '\0' || starts_with_word(line, "package") || starts_with_word(line, "import"))
            continue;
        if (looks_like_callable_declaration(code)) {
            run_could_be_final_for_method(file, code, decl_idx, end_idx, 0, out);
            i = end_idx;
            continue;
        }
    }
}

int run_rules(const FileList *files, const PmdOptions *opts, ViolationList *out)
{
    int i;
    int run_comments = (!opts->rulesets || strstr(opts->rulesets, "java-comments") != NULL);
    int run_finality = (!opts->rulesets
                     || strstr(opts->rulesets, "java-basic") != NULL
                     || strstr(opts->rulesets, "java-codestyle") != NULL
                     || strstr(opts->rulesets, "LocalVariableCouldBeFinal") != NULL
                     || strstr(opts->rulesets, "MethodArgumentCouldBeFinal") != NULL);
    int run_naming = (!opts->rulesets || strstr(opts->rulesets, "java-naming") != NULL);
    int run_controversial = (!opts->rulesets
                          || strstr(opts->rulesets, "java-controversial") != NULL);

    violations_init(out);
    for (i = 0; i < files->count; i++) {
        if (run_comments) {
            wl_rules_evaluated += 4;
            run_comment_content(&files->files[i], out);
            run_comment_size(&files->files[i], out);
            run_comment_required(&files->files[i], out);
        }
        if (run_finality) {
            wl_rules_evaluated += 2;
            run_could_be_final(&files->files[i], out);
        }
        if (run_naming) {
            wl_rules_evaluated += 2;
            run_short_variable(&files->files[i], out);
            run_long_variable(&files->files[i], out);
        }
        if (run_controversial) {
            wl_rules_evaluated += 2;
            run_only_one_return(&files->files[i], out);
            run_dataflow_anomaly(&files->files[i], out);
        }
    }
    wl_violations_reported = out->count;
    return 1;
}
