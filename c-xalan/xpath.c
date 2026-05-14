#include "xalan.h"

/* ── XPath 1.0 Evaluator ───────────────────────────────────────────
 *
 * Recursive-descent evaluator supporting axes, predicates, functions,
 * unions, and multi-step paths used by the xmlspec.xsl stylesheet.
 * ─────────────────────────────────────────────────────────────────── */

/* ── Node-set helpers ──────────────────────────────────────────────── */

XPathNodeSet *xpath_nodeset_create(void)
{
    XPathNodeSet *ns = TRACKED_MALLOC(sizeof(XPathNodeSet));
    ns->count = 0;
    ns->capacity = 8;
    ns->nodes = TRACKED_MALLOC((size_t)ns->capacity * sizeof(DOMNode *));
    return ns;
}

void xpath_nodeset_free(XPathNodeSet *ns)
{
    if (!ns) return;
    TRACKED_FREE(ns->nodes);
    TRACKED_FREE(ns);
}

static void ns_push(XPathNodeSet *ns, DOMNode *node)
{
    if (!node) return;
    if (ns->count == ns->capacity) {
        ns->capacity *= 2;
        ns->nodes = TRACKED_REALLOC(ns->nodes,
                                    (size_t)ns->capacity * sizeof(DOMNode *));
    }
    ns->nodes[ns->count++] = node;
}

/* Append all nodes from src into dst (no duplicate check). */
static void ns_append(XPathNodeSet *dst, const XPathNodeSet *src)
{
    for (int i = 0; i < src->count; i++)
        ns_push(dst, src->nodes[i]);
}

/* ── Tiny string utilities ─────────────────────────────────────────── */

/* Skip whitespace in-place. */
static const char *skip_ws(const char *p)
{
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

/* Return 1 if p starts with prefix. */
static int str_starts(const char *p, const char *prefix)
{
    return strncmp(p, prefix, strlen(prefix)) == 0;
}

/* ── Forward declarations ──────────────────────────────────────────── */

static XPathNodeSet *eval_expr_nodeset(const char *expr, int len,
                                       const XPathContext *xctx);
static char *eval_expr_string(const char *expr, int len,
                              const XPathContext *xctx);
static int eval_expr_boolean(const char *expr, int len,
                             const XPathContext *xctx);

/* ── Bracket-depth aware scanning ──────────────────────────────────── */

/* Find character c at top level (outside brackets/parens/quotes).
 * Returns pointer to the character or NULL. Scans up to expr+len. */
static const char *find_top_level(const char *expr, int len, char c)
{
    int bracket = 0, paren = 0;
    char in_quote = 0;
    for (int i = 0; i < len; i++) {
        char ch = expr[i];
        if (in_quote) {
            if (ch == in_quote) in_quote = 0;
            continue;
        }
        if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
        if (ch == '[') bracket++;
        else if (ch == ']') bracket--;
        else if (ch == '(') paren++;
        else if (ch == ')') paren--;
        if (bracket == 0 && paren == 0 && ch == c)
            return expr + i;
    }
    return NULL;
}

/* Find the pipe '|' union operator at top level. */
static const char *find_union(const char *expr, int len)
{
    return find_top_level(expr, len, '|');
}

/* Find the first top-level '/' that is NOT inside brackets/parens/quotes. */
static const char *find_step_slash(const char *expr, int len)
{
    int bracket = 0, paren = 0;
    char in_quote = 0;
    for (int i = 0; i < len; i++) {
        char ch = expr[i];
        if (in_quote) {
            if (ch == in_quote) in_quote = 0;
            continue;
        }
        if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
        if (ch == '[') bracket++;
        else if (ch == ']') bracket--;
        else if (ch == '(') paren++;
        else if (ch == ')') paren--;
        if (bracket == 0 && paren == 0 && ch == '/')
            return expr + i;
    }
    return NULL;
}

/* ── Variable reference helper ────────────────────────────────────── */

/* Extract variable name from "$varname" at the start of expr.
 * Returns the length of the variable reference (including $),
 * or 0 if expr does not start with '$'. */
static int parse_var_ref(const char *expr, int len, char *name_buf, int buf_size)
{
    if (len <= 1 || expr[0] != '$') return 0;
    int i = 1;
    /* Variable name: NCName characters (letters, digits, hyphens, underscores, dots) */
    while (i < len && (isalnum((unsigned char)expr[i]) || expr[i] == '_' ||
                       expr[i] == '-' || expr[i] == '.'))
        i++;
    if (i <= 1) return 0;  /* empty name */
    int name_len = i - 1;
    if (name_len >= buf_size) name_len = buf_size - 1;
    memcpy(name_buf, expr + 1, (size_t)name_len);
    name_buf[name_len] = '\0';
    return i;
}

/* ── Axis + node-test evaluation ───────────────────────────────────── */

/* Evaluate a single location step (axis::nodetest) against a context node.
 * step/step_len is the step text WITHOUT predicates. */
static XPathNodeSet *eval_step(const char *step, int step_len,
                               const XPathContext *xctx)
{
    XPathNodeSet *result = xpath_nodeset_create();
    const DOMNode *ctx = xctx->context_node;
    if (!ctx) return result;

    /* Work with a NUL-terminated copy for easier string ops */
    char *s = TRACKED_MALLOC((size_t)step_len + 1);
    memcpy(s, step, (size_t)step_len);
    s[step_len] = '\0';
    const char *p = skip_ws(s);

    /* ── Self axis ── */
    if (strcmp(p, ".") == 0) {
        ns_push(result, (DOMNode *)ctx);
        TRACKED_FREE(s);
        return result;
    }

    /* ── Parent axis ── */
    if (strcmp(p, "..") == 0) {
        if (ctx->parent) ns_push(result, ctx->parent);
        TRACKED_FREE(s);
        return result;
    }

    /* ── Attribute axis (@attr) ── */
    if (p[0] == '@') {
        const char *aname = p + 1;
        if (strcmp(aname, "*") == 0) {
            /* All attributes */
            for (DOMNode *a = ctx->attrs; a; a = a->next_sibling)
                ns_push(result, a);
        } else {
            for (DOMNode *a = ctx->attrs; a; a = a->next_sibling) {
                if (strcmp(a->name, aname) == 0) {
                    ns_push(result, a);
                    break;
                }
            }
        }
        TRACKED_FREE(s);
        return result;
    }

    /* ── Descendant-or-self axis (//name) ── */
    if (p[0] == '/' && p[1] == '/') {
        /* "//foo" is shorthand for descendant-or-self::node()/child::foo.
         * We evaluate it here as a convenience: collect all descendants
         * matching the node test. */
        const char *test = p + 2;
        /* Stack-based DFS */
        int stack_cap = 64;
        int stack_top = 0;
        DOMNode **stack = TRACKED_MALLOC((size_t)stack_cap * sizeof(DOMNode *));
        /* Temp buffer for collecting children (avoids VLA) */
        int tmp_cap = 32;
        DOMNode **tmp_children = TRACKED_MALLOC((size_t)tmp_cap * sizeof(DOMNode *));

        stack[stack_top++] = (DOMNode *)ctx;
        while (stack_top > 0) {
            DOMNode *cur = stack[--stack_top];
            /* Check match */
            if (cur->type == NODE_ELEMENT) {
                if (strcmp(test, "*") == 0 ||
                    (cur->name && strcmp(cur->name, test) == 0)) {
                    ns_push(result, cur);
                }
            }
            /* Push children in reverse order so first child is processed first */
            int nch = 0;
            for (DOMNode *c = cur->first_child; c; c = c->next_sibling) nch++;
            if (nch > 0) {
                if (stack_top + nch > stack_cap) {
                    while (stack_top + nch > stack_cap) stack_cap *= 2;
                    stack = TRACKED_REALLOC(stack,
                                           (size_t)stack_cap * sizeof(DOMNode *));
                }
                /* Grow temp buffer if needed */
                if (nch > tmp_cap) {
                    while (nch > tmp_cap) tmp_cap *= 2;
                    tmp_children = TRACKED_REALLOC(tmp_children,
                                                   (size_t)tmp_cap * sizeof(DOMNode *));
                }
                /* Collect children, then push in reverse */
                int ci = 0;
                for (DOMNode *c = cur->first_child; c; c = c->next_sibling)
                    tmp_children[ci++] = c;
                for (int i = nch - 1; i >= 0; i--)
                    stack[stack_top++] = tmp_children[i];
            }
        }
        TRACKED_FREE(tmp_children);
        TRACKED_FREE(stack);
        TRACKED_FREE(s);
        return result;
    }

    /* ── self:: axis ── */
    if (str_starts(p, "self::")) {
        const char *test = p + 6;
        if (ctx->type == NODE_ELEMENT &&
            (strcmp(test, "*") == 0 ||
             (ctx->name && strcmp(ctx->name, test) == 0))) {
            ns_push(result, (DOMNode *)ctx);
        }
        TRACKED_FREE(s);
        return result;
    }

    /* ── ancestor:: axis ── */
    if (str_starts(p, "ancestor::")) {
        const char *test = p + 10;
        for (DOMNode *anc = ctx->parent; anc; anc = anc->parent) {
            if (anc->type == NODE_ELEMENT) {
                if (strcmp(test, "*") == 0 ||
                    (anc->name && strcmp(anc->name, test) == 0)) {
                    ns_push(result, anc);
                }
            }
        }
        TRACKED_FREE(s);
        return result;
    }

    /* ── ancestor-or-self:: axis ── */
    if (str_starts(p, "ancestor-or-self::")) {
        const char *test = p + 18;
        for (DOMNode *anc = (DOMNode *)ctx; anc; anc = anc->parent) {
            if (anc->type == NODE_ELEMENT) {
                if (strcmp(test, "*") == 0 ||
                    (anc->name && strcmp(anc->name, test) == 0)) {
                    ns_push(result, anc);
                }
            }
        }
        TRACKED_FREE(s);
        return result;
    }

    /* ── preceding-sibling:: axis ── */
    if (str_starts(p, "preceding-sibling::")) {
        const char *test = p + 19;
        if (ctx->parent) {
            /* Collect preceding siblings (in reverse document order) */
            int tmp_cap2 = 16, tmp_count = 0;
            DOMNode **tmp = TRACKED_MALLOC((size_t)tmp_cap2 * sizeof(DOMNode *));
            for (DOMNode *sib = ctx->parent->first_child;
                 sib && sib != ctx; sib = sib->next_sibling) {
                if (sib->type == NODE_ELEMENT) {
                    if (strcmp(test, "*") == 0 ||
                        (sib->name && strcmp(sib->name, test) == 0)) {
                        if (tmp_count == tmp_cap2) {
                            tmp_cap2 *= 2;
                            tmp = TRACKED_REALLOC(tmp,
                                (size_t)tmp_cap2 * sizeof(DOMNode *));
                        }
                        tmp[tmp_count++] = sib;
                    }
                }
            }
            /* XPath preceding-sibling axis is in reverse document order */
            for (int i = tmp_count - 1; i >= 0; i--)
                ns_push(result, tmp[i]);
            TRACKED_FREE(tmp);
        }
        TRACKED_FREE(s);
        return result;
    }

    /* ── following-sibling:: axis ── */
    if (str_starts(p, "following-sibling::")) {
        const char *test = p + 19;
        for (DOMNode *sib = ctx->next_sibling; sib; sib = sib->next_sibling) {
            if (sib->type == NODE_ELEMENT) {
                if (strcmp(test, "*") == 0 ||
                    (sib->name && strcmp(sib->name, test) == 0)) {
                    ns_push(result, sib);
                }
            }
        }
        TRACKED_FREE(s);
        return result;
    }

    /* ── child::text() ── */
    if (strcmp(p, "text()") == 0) {
        for (DOMNode *c = ctx->first_child; c; c = c->next_sibling)
            if (c->type == NODE_TEXT)
                ns_push(result, c);
        TRACKED_FREE(s);
        return result;
    }

    /* ── child::* ── */
    if (strcmp(p, "*") == 0) {
        for (DOMNode *c = ctx->first_child; c; c = c->next_sibling)
            if (c->type == NODE_ELEMENT)
                ns_push(result, c);
        TRACKED_FREE(s);
        return result;
    }

    /* ── child::name (simple element name) ── */
    for (DOMNode *c = ctx->first_child; c; c = c->next_sibling) {
        if (c->type == NODE_ELEMENT && c->name && strcmp(c->name, p) == 0)
            ns_push(result, c);
    }

    TRACKED_FREE(s);
    return result;
}

/* ── Predicate evaluation ──────────────────────────────────────────── */

/* Parse and apply predicates from the expression string.
 * expr points to the first '['; remaining_len is the available length.
 * Returns a filtered copy of the input node set. */
static XPathNodeSet *apply_predicates(XPathNodeSet *input,
                                      const char *expr, int len,
                                      const XPathContext *xctx)
{
    const char *p = expr;
    const char *end = expr + len;
    XPathNodeSet *cur = input;

    while (p < end) {
        p = skip_ws(p);
        if (p >= end || *p != '[') break;
        p++; /* skip '[' */

        /* Find matching ']' */
        int depth = 1;
        const char *pred_start = p;
        char in_quote = 0;
        while (p < end && depth > 0) {
            char ch = *p;
            if (in_quote) {
                if (ch == in_quote) in_quote = 0;
            } else {
                if (ch == '\'' || ch == '"') in_quote = ch;
                else if (ch == '[') depth++;
                else if (ch == ']') depth--;
            }
            if (depth > 0) p++;
        }
        int pred_len = (int)(p - pred_start);
        if (p < end && *p == ']') p++; /* skip ']' */

        /* Evaluate predicate for each node */
        XPathNodeSet *filtered = xpath_nodeset_create();
        int context_size = cur->count;

        for (int i = 0; i < cur->count; i++) {
            XPathContext sub_ctx = *xctx;
            sub_ctx.context_node = cur->nodes[i];
            sub_ctx.context_position = i + 1;
            sub_ctx.context_size = context_size;

            /* Check if predicate is a pure number (positional) */
            const char *pp = skip_ws(pred_start);
            int pend_off = pred_len;
            /* trim trailing ws */
            while (pend_off > 0 &&
                   isspace((unsigned char)pred_start[pend_off - 1]))
                pend_off--;

            int is_number = 1;
            for (int j = (int)(pp - pred_start); j < pend_off; j++) {
                if (!isdigit((unsigned char)pred_start[j])) {
                    is_number = 0;
                    break;
                }
            }

            if (is_number && pend_off > (int)(pp - pred_start)) {
                /* Positional predicate: [N] */
                int pos = atoi(pp);
                if (i + 1 == pos)
                    ns_push(filtered, cur->nodes[i]);
            } else {
                /* Boolean predicate */
                if (eval_expr_boolean(pred_start, pred_len, &sub_ctx))
                    ns_push(filtered, cur->nodes[i]);
            }
        }

        if (cur != input) xpath_nodeset_free(cur);
        cur = filtered;
    }

    if (cur == input) {
        /* No predicates applied -- clone */
        XPathNodeSet *clone = xpath_nodeset_create();
        ns_append(clone, input);
        return clone;
    }
    return cur;
}

/* ── Location path evaluation ──────────────────────────────────────── */

/* Split a step into the step-expression and predicate portions.
 * Sets *step_end to the length of the step before the first '['.
 * Returns the number of predicate characters (including brackets). */
static int split_step_predicates(const char *expr, int len, int *step_end)
{
    /* Find first '[' at top level */
    int depth_paren = 0;
    char in_quote = 0;
    for (int i = 0; i < len; i++) {
        char ch = expr[i];
        if (in_quote) {
            if (ch == in_quote) in_quote = 0;
            continue;
        }
        if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
        if (ch == '(') depth_paren++;
        else if (ch == ')') depth_paren--;
        if (depth_paren == 0 && ch == '[') {
            *step_end = i;
            return len - i;
        }
    }
    *step_end = len;
    return 0;
}

/* Evaluate a full location path (possibly multi-step: a/b/c).
 * Handles leading '//' as descendant-or-self. */
static XPathNodeSet *eval_path(const char *expr, int len,
                               const XPathContext *xctx)
{
    if (len <= 0) return xpath_nodeset_create();

    /* Find the first top-level '/' to split steps */
    const char *slash = find_step_slash(expr, len);

    if (!slash) {
        /* Single step: axis::nodetest[predicates] */
        int step_end = 0;
        int pred_chars = split_step_predicates(expr, len, &step_end);

        XPathNodeSet *raw = eval_step(expr, step_end, xctx);

        if (pred_chars > 0) {
            XPathNodeSet *filtered = apply_predicates(
                raw, expr + step_end, pred_chars, xctx);
            xpath_nodeset_free(raw);
            return filtered;
        }
        return raw;
    }

    /* Multi-step: first_step / rest */
    int first_len = (int)(slash - expr);

    /* Handle '//' at the split point: the rest starts with '//...' */
    const char *rest;
    int rest_len;
    if (slash[1] == '/') {
        /* "first//rest" — split as "first" then "//rest" */
        rest = slash + 1;
        rest_len = len - first_len - 1;
    } else {
        rest = slash + 1;
        rest_len = len - first_len - 1;
    }

    /* Evaluate first step */
    int step_end = 0;
    int pred_chars = split_step_predicates(expr, first_len, &step_end);
    XPathNodeSet *first_raw = eval_step(expr, step_end, xctx);
    XPathNodeSet *first_set;
    if (pred_chars > 0) {
        first_set = apply_predicates(first_raw, expr + step_end,
                                     pred_chars, xctx);
        xpath_nodeset_free(first_raw);
    } else {
        first_set = first_raw;
    }

    /* For each node in first_set, evaluate the rest */
    XPathNodeSet *result = xpath_nodeset_create();
    for (int i = 0; i < first_set->count; i++) {
        XPathContext sub = *xctx;
        sub.context_node = first_set->nodes[i];
        sub.context_position = i + 1;
        sub.context_size = first_set->count;
        XPathNodeSet *sub_result = eval_path(rest, rest_len, &sub);
        ns_append(result, sub_result);
        xpath_nodeset_free(sub_result);
    }
    xpath_nodeset_free(first_set);
    return result;
}

/* ── Function evaluation ───────────────────────────────────────────── */

/* Extract the argument string from "func_name(arg)".
 * Uses stack_buf if it fits, otherwise malloc. Caller must call
 * extract_func_arg_free() with the same stack_buf pointer. */
static char *extract_func_arg_buf(const char *expr, int len, int name_len,
                                   char *stack_buf, int stack_cap)
{
    const char *start = expr + name_len + 1;
    int remaining = len - name_len - 1;
    int depth = 1;
    int i;
    char in_quote = 0;
    for (i = 0; i < remaining; i++) {
        char ch = start[i];
        if (in_quote) {
            if (ch == in_quote) in_quote = 0;
            continue;
        }
        if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
        if (ch == '(') depth++;
        else if (ch == ')') { depth--; if (depth == 0) break; }
    }
    int arg_len = i;
    char *arg;
    if (arg_len < stack_cap) {
        arg = stack_buf;
    } else {
        arg = TRACKED_MALLOC((size_t)arg_len + 1);
    }
    memcpy(arg, start, (size_t)arg_len);
    arg[arg_len] = '\0';
    return arg;
}

static inline void extract_func_arg_free(char *arg, char *stack_buf)
{
    if (arg != stack_buf) TRACKED_FREE(arg);
}

/* Convenience wrapper that always mallocs (for callers that don't want stack buf) */
static char *extract_func_arg(const char *expr, int len, int name_len)
{
    return extract_func_arg_buf(expr, len, name_len, NULL, 0);
}

/* Parse a string literal 'value' or "value". Returns malloc'd string.
 * If not a string literal, returns NULL. */
static char *parse_string_literal(const char *expr, int len)
{
    const char *p = skip_ws(expr);
    int remain = len - (int)(p - expr);
    if (remain < 2) return NULL;
    char q = *p;
    if (q != '\'' && q != '"') return NULL;
    p++;
    const char *end = memchr(p, q, (size_t)(remain - 1));
    if (!end) return NULL;
    int slen = (int)(end - p);
    char *s = TRACKED_MALLOC((size_t)slen + 1);
    memcpy(s, p, (size_t)slen);
    s[slen] = '\0';
    return s;
}

/* Find the comma separating two function arguments at top level */
static const char *find_func_comma(const char *expr, int len)
{
    return find_top_level(expr, len, ',');
}

/* ── Core expression evaluators ────────────────────────────────────── */

static XPathNodeSet *eval_expr_nodeset(const char *expr, int len,
                                       const XPathContext *xctx)
{
    if (len <= 0 || !expr) return xpath_nodeset_create();

    /* Trim whitespace */
    while (len > 0 && isspace((unsigned char)expr[0])) { expr++; len--; }
    while (len > 0 && isspace((unsigned char)expr[len - 1])) len--;
    if (len <= 0) return xpath_nodeset_create();

    /* ── $variable reference (node value) ── */
    if (expr[0] == '$') {
        char var_name[256];
        int ref_len = parse_var_ref(expr, len, var_name, sizeof(var_name));
        if (ref_len > 0 && xctx->vars) {
            if (ref_len == len) {
                /* Standalone $var */
                DOMNode *node = var_scope_get_node(xctx->vars, var_name);
                XPathNodeSet *result = xpath_nodeset_create();
                if (node) ns_push(result, node);
                return result;
            }
            /* $var/rest — resolve variable to node, evaluate rest path */
            if (ref_len < len && expr[ref_len] == '/') {
                DOMNode *node = var_scope_get_node(xctx->vars, var_name);
                if (node) {
                    const char *rest = expr + ref_len + 1;
                    int rest_len = len - ref_len - 1;
                    XPathContext sub = *xctx;
                    sub.context_node = node;
                    return eval_path(rest, rest_len, &sub);
                }
                /* Variable not a node — return empty set */
                return xpath_nodeset_create();
            }
        }
    }

    /* ── Union: expr | expr ── */
    const char *pipe = find_union(expr, len);
    if (pipe) {
        int left_len = (int)(pipe - expr);
        int right_len = len - left_len - 1;
        XPathNodeSet *left = eval_expr_nodeset(expr, left_len, xctx);
        XPathNodeSet *right = eval_expr_nodeset(pipe + 1, right_len, xctx);
        ns_append(left, right);
        xpath_nodeset_free(right);
        return left;
    }

    /* ── id() function ── */
    if (len >= 4 && str_starts(expr, "id(")) {
        char *arg = extract_func_arg(expr, len, 2);
        /* Evaluate argument to get the ID string */
        int arg_len = (int)strlen(arg);
        char *id_val = eval_expr_string(arg, arg_len, xctx);
        TRACKED_FREE(arg);

        XPathNodeSet *result = xpath_nodeset_create();
        if (id_val && *id_val && xctx->ids) {
            DOMNode *target = id_index_lookup(xctx->ids, id_val);
            if (target) ns_push(result, target);
        }
        TRACKED_FREE(id_val);

        /* Check for path continuation: id(@ref)/head */
        const char *after_paren = expr + 3;
        /* Find closing ')' */
        int depth = 1;
        char iq = 0;
        while (after_paren < expr + len && depth > 0) {
            char ch = *after_paren;
            if (iq) { if (ch == iq) iq = 0; }
            else {
                if (ch == '\'' || ch == '"') iq = ch;
                else if (ch == '(') depth++;
                else if (ch == ')') depth--;
            }
            if (depth > 0) after_paren++;
        }
        if (after_paren < expr + len) after_paren++; /* skip ')' */

        if (after_paren < expr + len && *after_paren == '/') {
            after_paren++;
            int rest_len = (int)((expr + len) - after_paren);
            if (rest_len > 0 && result->count > 0) {
                XPathNodeSet *final_result = xpath_nodeset_create();
                for (int i = 0; i < result->count; i++) {
                    XPathContext sub = *xctx;
                    sub.context_node = result->nodes[i];
                    XPathNodeSet *sub_result = eval_path(after_paren,
                                                         rest_len, &sub);
                    ns_append(final_result, sub_result);
                    xpath_nodeset_free(sub_result);
                }
                xpath_nodeset_free(result);
                return final_result;
            }
        }
        return result;
    }

    /* ── Location path ── */
    return eval_path(expr, len, xctx);
}

static char *eval_expr_string(const char *expr, int len,
                              const XPathContext *xctx)
{
    if (len <= 0 || !expr) return TRACKED_STRDUP("");

    /* Trim whitespace */
    while (len > 0 && isspace((unsigned char)expr[0])) { expr++; len--; }
    while (len > 0 && isspace((unsigned char)expr[len - 1])) len--;
    if (len <= 0) return TRACKED_STRDUP("");

    /* ── $variable reference ── */
    if (expr[0] == '$') {
        char var_name[256];
        int ref_len = parse_var_ref(expr, len, var_name, sizeof(var_name));
        if (ref_len > 0 && ref_len == len) {
            /* Standalone $var — try string value first, then node */
            if (xctx->vars) {
                const char *val = var_scope_get_string(xctx->vars, var_name);
                if (val) return TRACKED_STRDUP(val);
                /* Try node value — return its text content */
                DOMNode *node = var_scope_get_node(xctx->vars, var_name);
                if (node) return dom_text_content(node);
            }
            return TRACKED_STRDUP("");
        }
        /* $var/rest — evaluate as nodeset path, return string value of first */
        if (ref_len > 0 && ref_len < len && expr[ref_len] == '/') {
            XPathNodeSet *ns = eval_expr_nodeset(expr, len, xctx);
            char *text = NULL;
            if (ns->count > 0) {
                DOMNode *node = ns->nodes[0];
                if (node->type == NODE_ATTRIBUTE) {
                    text = TRACKED_STRDUP(node->value ? node->value : "");
                } else {
                    text = dom_text_content(node);
                }
            }
            xpath_nodeset_free(ns);
            return text ? text : TRACKED_STRDUP("");
        }
        /* $var is part of a larger expression -- fall through */
    }

    /* ── String literal ── */
    {
        char *lit = parse_string_literal(expr, len);
        if (lit) return lit;
    }


    /* ── Numeric literal (e.g. "1", "42", "3.14") ── */
    {
        const char *np = expr;
        int nlen = len;
        int is_num = (nlen > 0);
        int has_dot = 0;
        int has_digit = 0;
        for (int j = 0; j < nlen && is_num; j++) {
            char c = np[j];
            if (c == '.' && !has_dot) has_dot = 1;
            else if (isdigit((unsigned char)c)) has_digit = 1;
            else is_num = 0;
        }
        if (is_num && has_digit) {
            char *s = TRACKED_MALLOC((size_t)nlen + 1);
            memcpy(s, np, (size_t)nlen);
            s[nlen] = '\0';
            return s;
        }
    }

    /* ── position() — string value of context position ── */
    if (len == 10 && strncmp(expr, "position()", 10) == 0) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", xctx->context_position);
        return TRACKED_STRDUP(buf);
    }

    /* ── last() — string value of context size ── */
    if (len == 6 && strncmp(expr, "last()", 6) == 0) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", xctx->context_size);
        return TRACKED_STRDUP(buf);
    }

    /* ── generate-id() ── */
    if (len >= 13 && str_starts(expr, "generate-id(")) {
        char *arg = extract_func_arg(expr, len, 11);
        if (arg[0]) {
            int arg_len = (int)strlen(arg);
            XPathNodeSet *ns = eval_expr_nodeset(arg, arg_len, xctx);
            if (ns->count > 0) {
                const DOMNode *target = ns->nodes[0];
                xpath_nodeset_free(ns);
                TRACKED_FREE(arg);
                char buf[32];
                generate_id_str(target, buf, sizeof(buf));
                return TRACKED_STRDUP(buf);
            }
            xpath_nodeset_free(ns);
            TRACKED_FREE(arg);
            /* Argument evaluated to empty nodeset — return empty string */
            return TRACKED_STRDUP("");
        }
        TRACKED_FREE(arg);
        /* No argument — generate-id of context node */
        char buf[32];
        generate_id_str(xctx->context_node, buf, sizeof(buf));
        return TRACKED_STRDUP(buf);
    }

    /* ── local-name() / name() ── */
    if ((len >= 12 && str_starts(expr, "local-name(")) ||
        (len >= 6 && str_starts(expr, "name("))) {
        int fname_len = str_starts(expr, "local-name(") ? 10 : 4;
        char *arg = extract_func_arg(expr, len, fname_len);
        const DOMNode *target = xctx->context_node;
        if (arg[0]) {
            int arg_len = (int)strlen(arg);
            XPathNodeSet *ns = eval_expr_nodeset(arg, arg_len, xctx);
            if (ns->count > 0) target = ns->nodes[0];
            xpath_nodeset_free(ns);
        }
        TRACKED_FREE(arg);
        if (target && target->type == NODE_ELEMENT && target->name) {
            /* Strip namespace prefix for local-name() */
            const char *name = target->name;
            if (fname_len == 10) { /* local-name */
                const char *colon = strchr(name, ':');
                if (colon) name = colon + 1;
            }
            return TRACKED_STRDUP(name);
        }
        return TRACKED_STRDUP("");
    }

    /* ── concat() ── */
    if (len >= 8 && str_starts(expr, "concat(")) {
        char *args = extract_func_arg(expr, len, 6);
        StrBuf sb;
        strbuf_init(&sb);
        /* Split on top-level commas and evaluate each part */
        const char *ap = args;
        int remaining = (int)strlen(args);
        while (remaining > 0) {
            const char *comma = find_func_comma(ap, remaining);
            int part_len = comma ? (int)(comma - ap) : remaining;
            char *part = eval_expr_string(ap, part_len, xctx);
            strbuf_append(&sb, part);
            TRACKED_FREE(part);
            if (comma) {
                ap = comma + 1;
                remaining -= part_len + 1;
            } else {
                break;
            }
        }
        TRACKED_FREE(args);
        return strbuf_finish(&sb);
    }

    /* ── normalize-space() ── */
    if (len >= 17 && str_starts(expr, "normalize-space(")) {
        char *arg = extract_func_arg(expr, len, 15);
        char *val;
        if (arg[0]) {
            val = eval_expr_string(arg, (int)strlen(arg), xctx);
        } else {
            val = dom_text_content(xctx->context_node);
        }
        TRACKED_FREE(arg);
        /* Strip leading/trailing ws, collapse internal ws to single space */
        StrBuf sb;
        strbuf_init(&sb);
        const char *r = val;
        while (*r && isspace((unsigned char)*r)) r++;
        int in_ws = 0;
        while (*r) {
            if (isspace((unsigned char)*r)) {
                in_ws = 1;
            } else {
                if (in_ws && sb.len > 0) strbuf_append_char(&sb, ' ');
                in_ws = 0;
                strbuf_append_char(&sb, *r);
            }
            r++;
        }
        TRACKED_FREE(val);
        return strbuf_finish(&sb);
    }

    /* ── string() ── */
    if (len >= 8 && str_starts(expr, "string(")) {
        char *arg = extract_func_arg(expr, len, 6);
        char *val;
        if (arg[0]) {
            val = eval_expr_string(arg, (int)strlen(arg), xctx);
        } else {
            val = dom_text_content(xctx->context_node);
        }
        TRACKED_FREE(arg);
        return val;
    }

    /* ── count() — return count as string ── */
    if (len >= 7 && str_starts(expr, "count(")) {
        char *arg = extract_func_arg(expr, len, 5);
        XPathNodeSet *ns = eval_expr_nodeset(arg, (int)strlen(arg), xctx);
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", ns->count);
        xpath_nodeset_free(ns);
        TRACKED_FREE(arg);
        return TRACKED_STRDUP(buf);
    }

    /* ── @attr — attribute value ── */
    if (expr[0] == '@') {
        char aname[256];
        int alen = len - 1;
        if (alen >= 255) alen = 255;
        memcpy(aname, expr + 1, (size_t)alen);
        aname[alen] = '\0';
        const char *v = dom_get_attr(xctx->context_node, aname);
        return TRACKED_STRDUP(v ? v : "");
    }

    /* ── "." — text content of context node ── */
    if (len == 1 && expr[0] == '.')
        return dom_text_content(xctx->context_node);

    /* ── ".." — text content of parent ── */
    if (len == 2 && expr[0] == '.' && expr[1] == '.') {
        if (xctx->context_node->parent)
            return dom_text_content(xctx->context_node->parent);
        return TRACKED_STRDUP("");
    }

    /* ── text() — concatenate text children ── */
    if (len == 6 && strncmp(expr, "text()", 6) == 0) {
        StrBuf sb;
        strbuf_init(&sb);
        for (DOMNode *c = xctx->context_node->first_child; c;
             c = c->next_sibling)
            if (c->type == NODE_TEXT && c->value)
                strbuf_append(&sb, c->value);
        return strbuf_finish(&sb);
    }

    /* ── General: evaluate as nodeset, return string value of first node ── */
    XPathNodeSet *ns = eval_expr_nodeset(expr, len, xctx);
    char *text = NULL;
    if (ns->count > 0) {
        DOMNode *node = ns->nodes[0];
        if (node->type == NODE_ATTRIBUTE) {
            text = TRACKED_STRDUP(node->value ? node->value : "");
        } else {
            text = dom_text_content(node);
        }
    }
    xpath_nodeset_free(ns);
    return text ? text : TRACKED_STRDUP("");
}

static int eval_expr_boolean(const char *expr, int len,
                             const XPathContext *xctx)
{
    if (len <= 0 || !expr) return 0;

    /* Trim whitespace */
    while (len > 0 && isspace((unsigned char)expr[0])) { expr++; len--; }
    while (len > 0 && isspace((unsigned char)expr[len - 1])) len--;
    if (len <= 0) return 0;

    /* ── $variable reference (standalone $varname: non-empty string = true) ── */
    if (expr[0] == '$') {
        char var_name[256];
        int ref_len = parse_var_ref(expr, len, var_name, sizeof(var_name));
        if (ref_len > 0 && ref_len == len) {
            if (xctx->vars) {
                const char *val = var_scope_get_string(xctx->vars, var_name);
                if (val && val[0]) return 1;
                /* Check node value too */
                DOMNode *node = var_scope_get_node(xctx->vars, var_name);
                if (node) return 1;
            }
            return 0;
        }
        /* $var is part of a larger expression -- fall through */
    }

    /* ── not() ── */
    if (len >= 5 && str_starts(expr, "not(")) {
        char *arg = extract_func_arg(expr, len, 3);
        int arg_len = (int)strlen(arg);
        int result = !eval_expr_boolean(arg, arg_len, xctx);
        TRACKED_FREE(arg);
        return result;
    }

    /* ── starts-with(str, prefix) ── */
    if (len >= 13 && str_starts(expr, "starts-with(")) {
        char *args = extract_func_arg(expr, len, 11);
        int args_len = (int)strlen(args);
        const char *comma = find_func_comma(args, args_len);
        if (comma) {
            int left_len = (int)(comma - args);
            int right_len = args_len - left_len - 1;
            char *str1 = eval_expr_string(args, left_len, xctx);
            char *str2 = eval_expr_string(comma + 1, right_len, xctx);
            int result = str_starts(str1, str2);
            TRACKED_FREE(str1);
            TRACKED_FREE(str2);
            TRACKED_FREE(args);
            return result;
        }
        TRACKED_FREE(args);
        return 0;
    }

    /* ── contains(str, substr) ── */
    if (len >= 10 && str_starts(expr, "contains(")) {
        char *args = extract_func_arg(expr, len, 8);
        int args_len = (int)strlen(args);
        const char *comma = find_func_comma(args, args_len);
        if (comma) {
            int left_len = (int)(comma - args);
            int right_len = args_len - left_len - 1;
            char *str1 = eval_expr_string(args, left_len, xctx);
            char *str2 = eval_expr_string(comma + 1, right_len, xctx);
            int result = (strstr(str1, str2) != NULL);
            TRACKED_FREE(str1);
            TRACKED_FREE(str2);
            TRACKED_FREE(args);
            return result;
        }
        TRACKED_FREE(args);
        return 0;
    }

    /* ── boolean() ── */
    if (len >= 9 && str_starts(expr, "boolean(")) {
        char *arg = extract_func_arg(expr, len, 7);
        int result = eval_expr_boolean(arg, (int)strlen(arg), xctx);
        TRACKED_FREE(arg);
        return result;
    }

    /* ── true() / false() ── */
    if (len == 6 && strncmp(expr, "true()", 6) == 0) return 1;
    if (len == 7 && strncmp(expr, "false()", 7) == 0) return 0;

    /* ── self::name — element name test ── */
    if (len >= 7 && str_starts(expr, "self::")) {
        const char *test = expr + 6;
        int test_len = len - 6;
        char tname[256];
        if (test_len > 255) test_len = 255;
        memcpy(tname, test, (size_t)test_len);
        tname[test_len] = '\0';
        return xctx->context_node &&
               xctx->context_node->type == NODE_ELEMENT &&
               xctx->context_node->name &&
               strcmp(xctx->context_node->name, tname) == 0;
    }

    /* ── Comparison operators: =, !=, <, >, <=, >= ── */
    /* Scan for comparison operators at top level */
    {
        int bracket = 0, paren = 0;
        char in_quote = 0;
        for (int i = 0; i < len; i++) {
            char ch = expr[i];
            if (in_quote) {
                if (ch == in_quote) in_quote = 0;
                continue;
            }
            if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
            if (ch == '[') bracket++;
            else if (ch == ']') bracket--;
            else if (ch == '(') paren++;
            else if (ch == ')') paren--;

            if (bracket != 0 || paren != 0) continue;

            /* != */
            if (ch == '!' && i + 1 < len && expr[i + 1] == '=') {
                char *lhs = eval_expr_string(expr, i, xctx);
                char *rhs = eval_expr_string(expr + i + 2, len - i - 2, xctx);
                int result = strcmp(lhs, rhs) != 0;
                TRACKED_FREE(lhs);
                TRACKED_FREE(rhs);
                return result;
            }
            /* = (but not != or >=, <=) */
            if (ch == '=' && (i == 0 || (expr[i - 1] != '!' &&
                expr[i - 1] != '<' && expr[i - 1] != '>'))) {
                char *lhs = eval_expr_string(expr, i, xctx);
                char *rhs = eval_expr_string(expr + i + 1, len - i - 1, xctx);
                int result = strcmp(lhs, rhs) == 0;
                TRACKED_FREE(lhs);
                TRACKED_FREE(rhs);
                return result;
            }
            /* > and >= */
            if (ch == '>') {
                int op_len = 1;
                int is_ge = 0;
                if (i + 1 < len && expr[i + 1] == '=') {
                    op_len = 2;
                    is_ge = 1;
                }
                char *lhs = eval_expr_string(expr, i, xctx);
                char *rhs = eval_expr_string(expr + i + op_len,
                                             len - i - op_len, xctx);
                double lv = atof(lhs);
                double rv = atof(rhs);
                int result = is_ge ? (lv >= rv) : (lv > rv);
                TRACKED_FREE(lhs);
                TRACKED_FREE(rhs);
                return result;
            }
            /* < and <= */
            if (ch == '<') {
                int op_len = 1;
                int is_le = 0;
                if (i + 1 < len && expr[i + 1] == '=') {
                    op_len = 2;
                    is_le = 1;
                }
                char *lhs = eval_expr_string(expr, i, xctx);
                char *rhs = eval_expr_string(expr + i + op_len,
                                             len - i - op_len, xctx);
                double lv = atof(lhs);
                double rv = atof(rhs);
                int result = is_le ? (lv <= rv) : (lv < rv);
                TRACKED_FREE(lhs);
                TRACKED_FREE(rhs);
                return result;
            }
        }
    }

    /* ── position() — returns a number, but in boolean context check >0 ── */
    if (len == 10 && strncmp(expr, "position()", 10) == 0) {
        return xctx->context_position > 0;
    }

    /* ── count() ── */
    if (len >= 7 && str_starts(expr, "count(")) {
        char *arg = extract_func_arg(expr, len, 5);
        XPathNodeSet *ns = eval_expr_nodeset(arg, (int)strlen(arg), xctx);
        int result = ns->count > 0;
        xpath_nodeset_free(ns);
        TRACKED_FREE(arg);
        return result;
    }

    /* ── @attr — attribute existence ── */
    if (expr[0] == '@') {
        char aname[256];
        int alen = len - 1;
        if (alen >= 255) alen = 255;
        memcpy(aname, expr + 1, (size_t)alen);
        aname[alen] = '\0';
        return dom_get_attr(xctx->context_node, aname) != NULL;
    }

    /* ── General: evaluate as nodeset, non-empty = true ── */
    XPathNodeSet *ns = eval_expr_nodeset(expr, len, xctx);
    int result = ns->count > 0;
    xpath_nodeset_free(ns);
    return result;
}

/* ── Numeric evaluation (for position(), count(), etc.) ────────────── */

static double eval_expr_number(const char *expr, int len,
                               const XPathContext *xctx)
{
    if (len <= 0 || !expr) return 0.0;

    while (len > 0 && isspace((unsigned char)expr[0])) { expr++; len--; }
    while (len > 0 && isspace((unsigned char)expr[len - 1])) len--;

    /* position() */
    if (len == 10 && strncmp(expr, "position()", 10) == 0)
        return (double)xctx->context_position;

    /* last() */
    if (len == 6 && strncmp(expr, "last()", 6) == 0)
        return (double)xctx->context_size;

    /* count(nodeset) */
    if (len >= 7 && str_starts(expr, "count(")) {
        char *arg = extract_func_arg(expr, len, 5);
        XPathNodeSet *ns = eval_expr_nodeset(arg, (int)strlen(arg), xctx);
        double result = (double)ns->count;
        xpath_nodeset_free(ns);
        TRACKED_FREE(arg);
        return result;
    }

    /* $variable reference */
    if (expr[0] == '$') {
        char var_name[256];
        int ref_len = parse_var_ref(expr, len, var_name, sizeof(var_name));
        if (ref_len > 0 && ref_len == len && xctx->vars) {
            const char *val = var_scope_get_string(xctx->vars, var_name);
            if (val) return atof(val);
        }
        return 0.0;
    }

    /* Numeric literal */
    char buf[64];
    int blen = len < 63 ? len : 63;
    memcpy(buf, expr, (size_t)blen);
    buf[blen] = '\0';
    return atof(buf);
}

/* ── Public API ────────────────────────────────────────────────────── */

XPathNodeSet *xpath_eval_nodeset(const char *expr, const XPathContext *xctx)
{
    if (!expr || !xctx) return xpath_nodeset_create();
    return eval_expr_nodeset(expr, (int)strlen(expr), xctx);
}

char *xpath_eval_string(const char *expr, const XPathContext *xctx)
{
    if (!expr || !xctx) return TRACKED_STRDUP("");
    return eval_expr_string(expr, (int)strlen(expr), xctx);
}

int xpath_eval_boolean(const char *expr, const XPathContext *xctx)
{
    if (!expr || !xctx) return 0;
    return eval_expr_boolean(expr, (int)strlen(expr), xctx);
}

double xpath_eval_number(const char *expr, const XPathContext *xctx)
{
    if (!expr || !xctx) return 0.0;
    return eval_expr_number(expr, (int)strlen(expr), xctx);
}
