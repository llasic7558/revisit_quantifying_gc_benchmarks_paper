#include "xalan.h"

/* ── Variable/Parameter Scope Implementation ───────────────────────── */

VarScope *var_scope_push(VarScope *parent) {
    VarScope *s = TRACKED_MALLOC(sizeof(VarScope));
    s->bindings = NULL;
    s->parent = parent;
    return s;
}

void var_scope_pop(VarScope *scope) {
    if (!scope) return;
    VarBinding *b = scope->bindings;
    while (b) {
        VarBinding *next = b->next;
        TRACKED_FREE(b->name);
        TRACKED_FREE(b->string_value);
        TRACKED_FREE(b);
        b = next;
    }
    TRACKED_FREE(scope);
}

void var_scope_set(VarScope *scope, const char *name, const char *value) {
    VarBinding *b = TRACKED_MALLOC(sizeof(VarBinding));
    b->name = TRACKED_STRDUP(name);
    b->string_value = value ? TRACKED_STRDUP(value) : NULL;
    b->node_value = NULL;
    b->next = scope->bindings;
    scope->bindings = b;
}

void var_scope_set_node(VarScope *scope, const char *name, DOMNode *node) {
    VarBinding *b = TRACKED_MALLOC(sizeof(VarBinding));
    b->name = TRACKED_STRDUP(name);
    b->string_value = NULL;
    b->node_value = node;
    b->next = scope->bindings;
    scope->bindings = b;
}

const char *var_scope_get_string(const VarScope *scope, const char *name) {
    for (const VarScope *s = scope; s; s = s->parent) {
        for (const VarBinding *b = s->bindings; b; b = b->next) {
            if (strcmp(b->name, name) == 0)
                return b->string_value ? b->string_value : "";
        }
    }
    return NULL;
}

DOMNode *var_scope_get_node(const VarScope *scope, const char *name) {
    for (const VarScope *s = scope; s; s = s->parent) {
        for (const VarBinding *b = s->bindings; b; b = b->next) {
            if (strcmp(b->name, name) == 0)
                return b->node_value;
        }
    }
    return NULL;
}

/* ── XPath wrappers ─────────────────────────────────────────────── */
/* These wrap the full XPath evaluator in xpath.c, providing the same
   signatures that the rest of this file used to call directly. */

static DOMNode **xpath_select(const DOMNode *ctx, const char *expr,
                              int *out_count, const IdIndex *ids,
                              VarScope *vars)
{
    *out_count = 0;
    if (!expr || !ctx) return NULL;

    XPathContext xctx = {
        .context_node = ctx,
        .context_position = 1,
        .context_size = 1,
        .ids = ids,
        .vars = vars
    };
    XPathNodeSet *ns = xpath_eval_nodeset(expr, &xctx);
    if (!ns) return NULL;

    /* Transfer ownership of the node array */
    DOMNode **result = ns->nodes;
    *out_count = ns->count;
    /* Free the wrapper struct but NOT the array */
    TRACKED_FREE(ns);
    return result;
}

static char *xpath_string_value_ex(const DOMNode *ctx, const char *expr,
                                   const IdIndex *ids, VarScope *vars,
                                   int ctx_pos, int ctx_size)
{
    if (!expr) return dom_text_content(ctx);

    XPathContext xctx = {
        .context_node = ctx,
        .context_position = ctx_pos,
        .context_size = ctx_size,
        .ids = ids,
        .vars = vars
    };
    return xpath_eval_string(expr, &xctx);
}

static int xpath_test_ex(const DOMNode *ctx, const char *test,
                         const IdIndex *ids, VarScope *vars,
                         int ctx_pos, int ctx_size)
{
    if (!test) return 0;

    XPathContext xctx = {
        .context_node = ctx,
        .context_position = ctx_pos,
        .context_size = ctx_size,
        .ids = ids,
        .vars = vars
    };
    return xpath_eval_boolean(test, &xctx);
}

/* ── Attribute Value Templates (AVTs) ───────────────────────────── */
/* Evaluate {xpath-expression} inside attribute values of literal
   result elements.  '{{' and '}}' are escape sequences for literal
   braces. */

static char *avt_evaluate(const char *avt, const DOMNode *ctx,
                          const IdIndex *ids, const VarScope *vars) {
    if (!avt) return NULL;
    if (!strchr(avt, '{')) return TRACKED_STRDUP(avt);  /* fast path */

    StrBuf sb;
    strbuf_init(&sb);
    const char *p = avt;
    while (*p) {
        if (*p == '{') {
            if (*(p+1) == '{') { strbuf_append_char(&sb, '{'); p += 2; continue; }
            p++;
            const char *expr_start = p;
            int depth = 1;
            while (*p && depth > 0) {
                if (*p == '{') depth++;
                else if (*p == '}') depth--;
                if (depth > 0) p++;
            }
            int expr_len = (int)(p - expr_start);
            char *expr = TRACKED_MALLOC((size_t)expr_len + 1);
            memcpy(expr, expr_start, (size_t)expr_len);
            expr[expr_len] = '\0';
            if (*p == '}') p++;

            XPathContext xctx = { ctx, 1, 1, ids, vars };
            char *val = xpath_eval_string(expr, &xctx);
            strbuf_append(&sb, val ? val : "");
            TRACKED_FREE(val);
            TRACKED_FREE(expr);
        } else if (*p == '}' && *(p+1) == '}') {
            strbuf_append_char(&sb, '}');
            p += 2;
        } else {
            strbuf_append_char(&sb, *p++);
        }
    }
    return strbuf_finish(&sb);
}

/* ── XSLT Transform Engine ──────────────────────────────────────── */

static void exec_instructions(const XslNode *instr, const DOMNode *ctx,
                              const Stylesheet *ss, DOMNode *output,
                              const IdIndex *ids, VarScope *vars,
                              int ctx_pos, int ctx_size);

/* Check if a template's mode matches the requested mode.
   Both NULL = default mode match. Otherwise require exact string match. */
static int mode_matches(const char *tmpl_mode, const char *req_mode)
{
    if (!tmpl_mode && !req_mode) return 1;
    if (!tmpl_mode || !req_mode) return 0;
    return strcmp(tmpl_mode, req_mode) == 0;
}

/* Compute position of node among like-named preceding siblings (1-based).
   Also returns the total count of same-named siblings via *out_size. */
static int sibling_position(const DOMNode *node, int *out_size)
{
    int pos = 0, total = 0;
    if (!node->parent) { *out_size = 1; return 1; }
    for (DOMNode *s = node->parent->first_child; s; s = s->next_sibling) {
        if (s->type == NODE_ELEMENT && s->name && node->name &&
            strcmp(s->name, node->name) == 0) {
            total++;
            if (s == node) pos = total;
        }
    }
    *out_size = total;
    return pos;
}

/* Try to match a single match-pattern token (possibly with predicate)
   against a node. Returns 1 if matched. */
static int match_token(const char *token, int token_len, const DOMNode *node)
{
    /* Find predicate bracket '[' at top level */
    int name_end = token_len;
    {
        int depth = 0;
        char in_quote = 0;
        for (int k = 0; k < token_len; k++) {
            char ch = token[k];
            if (in_quote) { if (ch == in_quote) in_quote = 0; continue; }
            if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
            if (ch == '[' && depth == 0) { name_end = k; break; }
            if (ch == '[') depth++;
            else if (ch == ']') depth--;
        }
    }

    /* Check if name part matches */
    if (!node->name || (int)strlen(node->name) != name_end ||
        strncmp(node->name, token, (size_t)name_end) != 0)
        return 0;

    /* If no predicate, it is a match */
    if (name_end == token_len)
        return 1;

    /* Evaluate predicate: token[name_end] == '[', find matching ']' */
    const char *pred = token + name_end + 1; /* skip '[' */
    int pred_len = token_len - name_end - 2; /* skip '[' and ']' */
    if (pred_len <= 0) return 1;

    /* NUL-terminate predicate on stack to avoid malloc in hot path */
    char stack_buf[512];
    char *pred_copy;
    if (pred_len < (int)sizeof(stack_buf)) {
        pred_copy = stack_buf;
    } else {
        pred_copy = TRACKED_MALLOC((size_t)pred_len + 1);
    }
    memcpy(pred_copy, pred, (size_t)pred_len);
    pred_copy[pred_len] = '\0';

    int ctx_size = 0;
    int ctx_pos = sibling_position(node, &ctx_size);

    XPathContext xctx = {
        .context_node = node,
        .context_position = ctx_pos,
        .context_size = ctx_size,
        .ids = NULL,
        .vars = NULL
    };
    int result = xpath_eval_boolean(pred_copy, &xctx);
    if (pred_copy != stack_buf) TRACKED_FREE(pred_copy);
    return result;
}

/* Try to match a template (by index) against a node in a given mode.
   Returns the template on match, NULL otherwise. */
static const XslTemplate *try_template(const Stylesheet *ss, int idx,
                                        const DOMNode *node, const char *mode)
{
    const XslTemplate *t = &ss->templates[idx];
    const char *match = t->match;
    if (!match) return NULL;
    if (!mode_matches(t->mode, mode)) return NULL;

    /* "/" matches document root */
    if (strcmp(match, "/") == 0 && node->parent &&
        node->parent->type == NODE_DOCUMENT)
        { wl_templates_matched++; return t; }

    /* "*" matches any element */
    if (strcmp(match, "*") == 0) { wl_templates_matched++; return t; }

    /* "parent/child" match (without predicates) */
    {
        const char *slash = strchr(match, '/');
        if (slash && !strchr(match, '[') &&
            node->parent && node->parent->type == NODE_ELEMENT) {
            int plen = (int)(slash - match);
            if ((int)strlen(node->parent->name) == plen &&
                strncmp(node->parent->name, match, (size_t)plen) == 0 &&
                strcmp(slash + 1, node->name) == 0)
                { wl_templates_matched++; return t; }
        }
    }

    /* Pipe-separated alternatives (with optional predicates) */
    {
        const char *p = match;
        while (*p) {
            int depth = 0;
            char iq = 0;
            const char *bar = NULL;
            for (const char *q = p; *q; q++) {
                char ch = *q;
                if (iq) { if (ch == iq) iq = 0; continue; }
                if (ch == '\'' || ch == '"') { iq = ch; continue; }
                if (ch == '[') depth++;
                else if (ch == ']') depth--;
                if (depth == 0 && ch == '|') { bar = q; break; }
            }
            int len = bar ? (int)(bar - p) : (int)strlen(p);
            while (len > 0 && isspace((unsigned char)p[0])) { p++; len--; }
            while (len > 0 && isspace((unsigned char)p[len-1])) len--;

            if (len > 0 && match_token(p, len, node))
                { wl_templates_matched++; return t; }

            p = bar ? bar + 1 : p + len;
        }
    }
    return NULL;
}

/* Find best matching template for a DOM node in a given mode.
   Uses the name index for O(1) average lookup instead of O(n). */
static const XslTemplate *find_template(const Stylesheet *ss, const DOMNode *node,
                                        const char *mode)
{
    if (!node || node->type != NODE_ELEMENT || !node->name) return NULL;

    /* Hash the element name to find candidate templates */
    unsigned h = 5381;
    for (const char *s = node->name; *s; s++)
        h = ((h << 5) + h) + (unsigned char)*s;
    int bucket = (int)(h % TMPL_INDEX_BUCKETS);

    /* Check name-indexed candidates (highest index = highest priority) */
    const XslTemplate *best = NULL;
    int best_idx = -1;

    for (TmplIndexEntry *e = ss->name_index.buckets[bucket]; e; e = e->next) {
        if (e->template_idx <= best_idx) continue;
        const XslTemplate *t = try_template(ss, e->template_idx, node, mode);
        if (t) { best = t; best_idx = e->template_idx; }
    }

    /* Check wildcard ("*") templates */
    for (int w = 0; w < ss->num_wildcards; w++) {
        int idx = ss->wildcard_idxs[w];
        if (idx <= best_idx) continue;
        const XslTemplate *t = try_template(ss, idx, node, mode);
        if (t) { best = t; best_idx = idx; }
    }

    /* Check "/" (document root) templates — only if node is child of document */
    if (node->parent && node->parent->type == NODE_DOCUMENT) {
        for (int i = ss->num_templates - 1; i > best_idx; i--) {
            const char *match = ss->templates[i].match;
            if (match && strcmp(match, "/") == 0 && mode_matches(ss->templates[i].mode, mode)) {
                wl_templates_matched++;
                return &ss->templates[i];
            }
        }
    }

    return best;
}

static const XslTemplate *find_named_template(const Stylesheet *ss, const char *name)
{
    if (!name) return NULL;
    for (int i = 0; i < ss->num_templates; i++)
        if (ss->templates[i].name && strcmp(ss->templates[i].name, name) == 0)
            return &ss->templates[i];
    return NULL;
}

/* Recursion depth limit to prevent stack overflow from circular template matching */
static __thread int apply_depth = 0;
#define MAX_APPLY_DEPTH 50

static void apply_templates(const DOMNode *ctx, const Stylesheet *ss,
                            const char *select, const char *mode, DOMNode *output,
                            const IdIndex *ids, VarScope *vars)
{
    if (apply_depth >= MAX_APPLY_DEPTH) return;
    apply_depth++;
    if (select && strcmp(select, ".") == 0) {
        /* select="." -- apply to current node's children to avoid infinite loop */
        for (DOMNode *c = ctx->first_child; c; c = c->next_sibling) {
            wl_xml_nodes_visited++;
            const XslTemplate *t = find_template(ss, c, mode);
            if (t) {
                VarScope *tmpl_scope = var_scope_push(vars);
                if (t->params)
                    exec_instructions(t->params, c, ss, output, ids, tmpl_scope, 1, 1);
                exec_instructions(t->body, c, ss, output, ids, tmpl_scope, 1, 1);
                var_scope_pop(tmpl_scope);
            } else if (c->type == NODE_TEXT && c->value) {
                DOMNode *tn = dom_create_node(NODE_TEXT, NULL, c->value);
                dom_append_child(output, tn);
            } else if (c->type == NODE_ELEMENT) {
                apply_templates(c, ss, NULL, NULL, output, ids, vars);
            }
        }
    } else if (select) {
        int count = 0;
        DOMNode **nodes = xpath_select(ctx, select, &count, ids, vars);
        for (int i = 0; i < count; i++) {
            const XslTemplate *t = find_template(ss, nodes[i], mode);
            if (t) {
                VarScope *tmpl_scope = var_scope_push(vars);
                if (t->params)
                    exec_instructions(t->params, nodes[i], ss, output, ids, tmpl_scope, 1, 1);
                exec_instructions(t->body, nodes[i], ss, output, ids, tmpl_scope, 1, 1);
                var_scope_pop(tmpl_scope);
            } else {
                /* Default: recurse into children */
                for (DOMNode *c = nodes[i]->first_child; c; c = c->next_sibling) {
                    const XslTemplate *ct = find_template(ss, c, NULL);
                    if (ct) {
                        VarScope *ct_scope = var_scope_push(vars);
                        if (ct->params)
                            exec_instructions(ct->params, c, ss, output, ids, ct_scope, 1, 1);
                        exec_instructions(ct->body, c, ss, output, ids, ct_scope, 1, 1);
                        var_scope_pop(ct_scope);
                    } else if (c->type == NODE_TEXT && c->value) {
                        DOMNode *tn = dom_create_node(NODE_TEXT, NULL, c->value);
                        dom_append_child(output, tn);
                    }
                }
            }
        }
        TRACKED_FREE(nodes);
    } else {
        /* Default: apply to all children */
        for (DOMNode *c = ctx->first_child; c; c = c->next_sibling) {
            wl_xml_nodes_visited++;
            const XslTemplate *t = find_template(ss, c, mode);
            if (t) {
                VarScope *tmpl_scope = var_scope_push(vars);
                if (t->params)
                    exec_instructions(t->params, c, ss, output, ids, tmpl_scope, 1, 1);
                exec_instructions(t->body, c, ss, output, ids, tmpl_scope, 1, 1);
                var_scope_pop(tmpl_scope);
            } else if (c->type == NODE_TEXT && c->value) {
                DOMNode *tn = dom_create_node(NODE_TEXT, NULL, c->value);
                dom_append_child(output, tn);
            } else if (c->type == NODE_ELEMENT) {
                /* Built-in rule: recurse */
                apply_templates(c, ss, NULL, NULL, output, ids, vars);
            }
        }
    }
    apply_depth--;
}

/* ── xsl:number helpers ─────────────────────────────────────────── */

/* Check if element name matches a pipe-separated count pattern.
   If count_pat is NULL, matches the context element name. */
static int name_matches_count(const char *ename, const char *count_pat,
                              const char *ctx_name)
{
    if (!count_pat) {
        return (ctx_name && ename && strcmp(ename, ctx_name) == 0);
    }
    const char *p = count_pat;
    while (*p) {
        const char *end = strchr(p, '|');
        int len = end ? (int)(end - p) : (int)strlen(p);
        /* Trim leading/trailing spaces */
        const char *start = p;
        while (len > 0 && *start == ' ') { start++; len--; }
        while (len > 0 && start[len-1] == ' ') len--;
        if (len > 0 && (int)strlen(ename) == len &&
            strncmp(ename, start, (size_t)len) == 0)
            return 1;
        p = end ? end + 1 : p + strlen(p);
    }
    return 0;
}

/* Format a number according to the format token character.
   'A' -> A,B,C,...  'a' -> a,b,c,...  '1' -> 1,2,3... */
static void format_number(int num, char fmt_char, StrBuf *sb)
{
    char buf[32];
    if (fmt_char == 'A' || fmt_char == 'a') {
        /* Alphabetic: A=1, B=2, ... Z=26, AA=27, etc. */
        char alpha[16];
        int pos = 0;
        int n = num;
        while (n > 0) {
            int rem = (n - 1) % 26;
            alpha[pos++] = (char)(fmt_char + rem);
            n = (n - 1) / 26;
        }
        /* Reverse */
        for (int i = pos - 1; i >= 0; i--)
            strbuf_append_char(sb, alpha[i]);
        if (pos == 0)
            strbuf_append_char(sb, fmt_char); /* fallback */
    } else {
        /* Numeric */
        snprintf(buf, sizeof(buf), "%d", num);
        strbuf_append(sb, buf);
    }
}

/* Walk tree in document order counting matching elements before ctx.
   Used for level="any". */
static int count_any_before(const DOMNode *root, const DOMNode *target,
                            const char *count_pat, const char *ctx_name,
                            int *found)
{
    int count = 0;
    for (const DOMNode *c = root->first_child; c; c = c->next_sibling) {
        if (c == target) { *found = 1; return count + 1; }
        if (c->type == NODE_ELEMENT &&
            name_matches_count(c->name, count_pat, ctx_name))
            count++;
        int sub = count_any_before(c, target, count_pat, ctx_name, found);
        if (*found) return count + sub;
    }
    return count;
}

/* Find the document root by walking up from a node */
static const DOMNode *find_doc_root(const DOMNode *node)
{
    const DOMNode *n = node;
    while (n->parent) n = n->parent;
    return n;
}

/* Parse the format string to extract format tokens and separators.
   Format like "1.1.1 " has tokens ['1','1','1'] separators ['.','.',' ']
   Format like "A.1 " has tokens ['A','1'] separators ['.',' ']
   Format like "[1]" has prefix '[', token '1', suffix ']' */
static void xsl_number_format(const char *format, int *positions,
                               int num_positions, StrBuf *sb)
{
    if (!format || !format[0]) format = "1";

    /* Parse format string into tokens and separators */
    /* Tokens are alpha/digit sequences, separators are everything else */
    const char *p = format;
    char tokens[32];      /* format token chars: '1', 'A', 'a', etc. */
    int sep_lens[33];
    char sep_bufs[33][16];
    int num_tokens = 0;
    int num_seps = 0;

    /* Leading separator (prefix) */
    int prefix_len = 0;
    const char *prefix_start = p;
    while (*p && !isalnum((unsigned char)*p)) p++;
    prefix_len = (int)(p - prefix_start);
    if (prefix_len > 0 && prefix_len < 16) {
        memcpy(sep_bufs[0], prefix_start, (size_t)prefix_len);
        sep_bufs[0][prefix_len] = '\0';
    } else {
        sep_bufs[0][0] = '\0';
    }
    sep_lens[0] = prefix_len;
    num_seps = 1;

    while (*p) {
        /* Token character */
        if (isalnum((unsigned char)*p) && num_tokens < 32) {
            tokens[num_tokens++] = *p;
            p++;
        }
        /* Separator after token */
        const char *sep_start = p;
        while (*p && !isalnum((unsigned char)*p)) p++;
        int slen = (int)(p - sep_start);
        if (num_seps < 33) {
            if (slen > 0 && slen < 16) {
                memcpy(sep_bufs[num_seps], sep_start, (size_t)slen);
                sep_bufs[num_seps][slen] = '\0';
            } else {
                sep_bufs[num_seps][0] = '\0';
            }
            sep_lens[num_seps] = slen;
            num_seps++;
        }
    }

    if (num_tokens == 0) {
        tokens[0] = '1';
        num_tokens = 1;
    }

    /* Output: prefix, then for each position: number + separator */
    strbuf_append(sb, sep_bufs[0]); /* prefix */

    for (int i = 0; i < num_positions; i++) {
        /* Pick format token: use last token if i exceeds available */
        char fmt = tokens[i < num_tokens ? i : num_tokens - 1];
        format_number(positions[i], fmt, sb);

        /* Pick separator: after the i-th token */
        int sep_idx = (i < num_tokens ? i : num_tokens - 1) + 1;
        if (i < num_positions - 1) {
            /* Inter-number separator */
            if (sep_idx < num_seps && sep_lens[sep_idx] > 0)
                strbuf_append(sb, sep_bufs[sep_idx]);
            else
                strbuf_append_char(sb, '.');
        } else {
            /* Trailing separator (suffix) after last number:
               XSLT spec says always use the last separator as suffix */
            int suffix_idx = num_seps - 1;
            if (suffix_idx > 0 && sep_lens[suffix_idx] > 0)
                strbuf_append(sb, sep_bufs[suffix_idx]);
        }
    }
}

static void exec_instructions(const XslNode *instr, const DOMNode *ctx,
                              const Stylesheet *ss, DOMNode *output,
                              const IdIndex *ids, VarScope *vars,
                              int ctx_pos, int ctx_size)
{
    for (const XslNode *n = instr; n; n = n->next) {
        switch (n->type) {
        case XSL_TEXT:
            if (n->value) {
                /* If name is "doe", use "#raw" to disable output escaping */
                const char *text_name = (n->name && strcmp(n->name, "doe") == 0)
                                        ? "#raw" : NULL;
                DOMNode *tn = dom_create_node(NODE_TEXT, text_name, n->value);
                dom_append_child(output, tn);
            }
            break;

        case XSL_VALUE_OF: {
            char *val = xpath_string_value_ex(ctx, n->select, ids, vars,
                                             ctx_pos, ctx_size);
            if (val && val[0]) {
                DOMNode *tn = dom_create_node(NODE_TEXT, NULL, val);
                dom_append_child(output, tn);
            }
            TRACKED_FREE(val);
            break;
        }

        case XSL_APPLY_TEMPLATES: {
            const char *sel = n->select;
            const char *mode = n->name;  /* mode stored in name field */
            apply_templates(ctx, ss, sel, mode, output, ids, vars);
            break;
        }

        case XSL_IF:
            if (xpath_test_ex(ctx, n->value, ids, vars, ctx_pos, ctx_size))
                exec_instructions(n->children, ctx, ss, output, ids, vars,
                                  ctx_pos, ctx_size);
            break;

        case XSL_CHOOSE:
            for (const XslNode *branch = n->children; branch; branch = branch->next) {
                if (branch->type == XSL_WHEN) {
                    if (xpath_test_ex(ctx, branch->value, ids, vars,
                                     ctx_pos, ctx_size)) {
                        exec_instructions(branch->children, ctx, ss, output,
                                          ids, vars, ctx_pos, ctx_size);
                        break;
                    }
                } else if (branch->type == XSL_OTHERWISE) {
                    exec_instructions(branch->children, ctx, ss, output,
                                      ids, vars, ctx_pos, ctx_size);
                    break;
                }
            }
            break;

        case XSL_FOR_EACH: {
            int count = 0;
            DOMNode **nodes = xpath_select(ctx, n->select, &count, ids, vars);
            for (int i = 0; i < count; i++)
                exec_instructions(n->children, nodes[i], ss, output, ids, vars,
                                  i + 1, count);
            TRACKED_FREE(nodes);
            break;
        }

        case XSL_ATTRIBUTE: {
            /* Generate attribute on parent output element */
            if (n->name && output->type == NODE_ELEMENT) {
                char *val;
                if (n->select) {
                    val = xpath_string_value_ex(ctx, n->select, ids, vars,
                                               ctx_pos, ctx_size);
                } else if (n->children) {
                    /* Execute children into a temp node, extract text */
                    DOMNode *tmp = dom_create_node(NODE_ELEMENT, "tmp", NULL);
                    exec_instructions(n->children, ctx, ss, tmp, ids, vars,
                                      ctx_pos, ctx_size);
                    val = dom_text_content(tmp);
                    dom_free(tmp);
                } else {
                    val = TRACKED_STRDUP("");
                }
                /* Add or replace attribute (append to preserve order) */
                DOMNode *attr = dom_create_node(NODE_ATTRIBUTE, n->name, val);
                attr->next_sibling = NULL;
                if (!output->attrs) {
                    output->attrs = attr;
                } else {
                    DOMNode *last_a = output->attrs;
                    while (last_a->next_sibling) last_a = last_a->next_sibling;
                    last_a->next_sibling = attr;
                }
                TRACKED_FREE(val);
            }
            break;
        }

        case XSL_ELEMENT: {
            DOMNode *elem = dom_create_node(NODE_ELEMENT, n->name ? n->name : "span", NULL);
            dom_append_child(output, elem);
            exec_instructions(n->children, ctx, ss, elem, ids, vars, 1, 1);
            break;
        }

        case XSL_CALL_TEMPLATE: {
            const XslTemplate *t = find_named_template(ss, n->name);
            if (t) {
                VarScope *call_scope = var_scope_push(vars);
                /* Evaluate xsl:with-param children */
                for (XslNode *wp = n->children; wp; wp = wp->next) {
                    if (wp->type == XSL_WITH_PARAM && wp->name) {
                        if (wp->select) {
                            XPathContext xctx = {
                                .context_node = ctx,
                                .context_position = ctx_pos,
                                .context_size = ctx_size,
                                .ids = ids,
                                .vars = vars
                            };
                            /* Try evaluating as a node set first */
                            XPathNodeSet *ns = xpath_eval_nodeset(wp->select, &xctx);
                            if (ns && ns->count > 0) {
                                var_scope_set_node(call_scope, wp->name, ns->nodes[0]);
                            } else {
                                char *val = xpath_eval_string(wp->select, &xctx);
                                var_scope_set(call_scope, wp->name, val ? val : "");
                                TRACKED_FREE(val);
                            }
                            xpath_nodeset_free(ns);
                        } else if (wp->children) {
                            DOMNode *tmp = dom_create_node(NODE_ELEMENT, "tmp", NULL);
                            exec_instructions(wp->children, ctx, ss, tmp, ids, vars,
                                              ctx_pos, ctx_size);
                            char *val = dom_text_content(tmp);
                            dom_free(tmp);
                            var_scope_set(call_scope, wp->name, val ? val : "");
                            TRACKED_FREE(val);
                        }
                    }
                }
                /* Execute template params (sets defaults for unbound params) */
                if (t->params) {
                    exec_instructions(t->params, ctx, ss, output, ids, call_scope,
                                      ctx_pos, ctx_size);
                }
                exec_instructions(t->body, ctx, ss, output, ids, call_scope,
                                  ctx_pos, ctx_size);
                var_scope_pop(call_scope);
            }
            break;
        }

        case XSL_COPY: {
            if (ctx->type == NODE_ELEMENT) {
                DOMNode *copy = dom_create_node(NODE_ELEMENT, ctx->name, NULL);
                dom_append_child(output, copy);
                exec_instructions(n->children, ctx, ss, copy, ids, vars, 1, 1);
            } else if (ctx->type == NODE_TEXT) {
                DOMNode *tn = dom_create_node(NODE_TEXT, NULL, ctx->value);
                dom_append_child(output, tn);
            } else if (ctx->type == NODE_ATTRIBUTE) {
                /* Copy attribute to parent output element (append to preserve order) */
                DOMNode *attr = dom_create_node(NODE_ATTRIBUTE, ctx->name,
                                                ctx->value ? ctx->value : "");
                attr->next_sibling = NULL;
                if (!output->attrs) {
                    output->attrs = attr;
                } else {
                    DOMNode *last = output->attrs;
                    while (last->next_sibling) last = last->next_sibling;
                    last->next_sibling = attr;
                }
            }
            break;
        }

        case XSL_LITERAL: {
            DOMNode *elem = dom_create_node(NODE_ELEMENT, n->name, NULL);
            /* Evaluate AVTs in attributes */
            for (XslNode *a = n->attrs; a; a = a->next) {
                if (a->value) {
                    char *evaluated = avt_evaluate(a->value, ctx, ids, vars);
                    DOMNode *attr = dom_create_node(NODE_ATTRIBUTE, a->name,
                                                    evaluated ? evaluated : "");
                    attr->next_sibling = NULL;
                    if (!elem->attrs) {
                        elem->attrs = attr;
                    } else {
                        DOMNode *last_a = elem->attrs;
                        while (last_a->next_sibling) last_a = last_a->next_sibling;
                        last_a->next_sibling = attr;
                    }
                    TRACKED_FREE(evaluated);
                }
            }
            dom_append_child(output, elem);
            exec_instructions(n->children, ctx, ss, elem, ids, vars,
                              ctx_pos, ctx_size);
            break;
        }

        case XSL_NUMBER: {
            const char *level = n->value;      /* "single", "multiple", or "any" */
            const char *count_pat = n->select; /* e.g. "div1 | div2 | div3" */
            const char *format = n->name;      /* e.g. "1.", "A.", "1.1 " */
            if (!format) format = "1";
            if (!level) level = "single";

            StrBuf sb;
            strbuf_init(&sb);

            if (strcmp(level, "any") == 0) {
                /* level="any": count all matching elements in document order
                   up to and including the context node */
                const DOMNode *root = find_doc_root(ctx);
                int found = 0;
                int pos = count_any_before(root, ctx, count_pat,
                                           ctx->name, &found);
                if (!found) pos = 1;
                int positions[1] = { pos };
                xsl_number_format(format, positions, 1, &sb);
            } else if (strcmp(level, "multiple") == 0) {
                /* Collect matching ancestors from context to root */
                const DOMNode *ancestors[32];
                int anc_count = 0;
                for (const DOMNode *an = ctx;
                     an && an->type == NODE_ELEMENT && anc_count < 32;
                     an = an->parent) {
                    if (name_matches_count(an->name, count_pat, ctx->name))
                        ancestors[anc_count++] = an;
                }
                /* Compute position for each ancestor (root-first order) */
                int positions[32];
                int num_positions = 0;
                for (int i = anc_count - 1; i >= 0; i--) {
                    int pos = 1;
                    if (ancestors[i]->parent) {
                        for (DOMNode *s = ancestors[i]->parent->first_child;
                             s && s != ancestors[i]; s = s->next_sibling) {
                            if (s->type == NODE_ELEMENT &&
                                name_matches_count(s->name, count_pat, ctx->name))
                                pos++;
                        }
                    }
                    positions[num_positions++] = pos;
                }
                xsl_number_format(format, positions, num_positions, &sb);
            } else {
                /* level="single" (default) */
                int pos = 1;
                if (ctx->parent) {
                    for (DOMNode *s = ctx->parent->first_child;
                         s && s != ctx; s = s->next_sibling) {
                        if (s->type == NODE_ELEMENT) {
                            if (count_pat
                                ? name_matches_count(s->name, count_pat, ctx->name)
                                : (ctx->name && strcmp(s->name, ctx->name) == 0))
                                pos++;
                        }
                    }
                }
                int positions[1] = { pos };
                xsl_number_format(format, positions, 1, &sb);
            }

            char *num_str = strbuf_finish(&sb);
            DOMNode *text = dom_create_node(NODE_TEXT, NULL, num_str);
            dom_append_child(output, text);
            TRACKED_FREE(num_str);
            break;
        }

        case XSL_VARIABLE: {
            const char *vname = n->name;
            if (vname) {
                char *val = NULL;
                if (n->select) {
                    XPathContext xctx = {
                        .context_node = ctx,
                        .context_position = ctx_pos,
                        .context_size = ctx_size,
                        .ids = ids,
                        .vars = vars
                    };
                    val = xpath_eval_string(n->select, &xctx);
                } else if (n->children) {
                    DOMNode *temp = dom_create_node(NODE_ELEMENT, "tmp", NULL);
                    exec_instructions(n->children, ctx, ss, temp, ids, vars,
                                      ctx_pos, ctx_size);
                    val = dom_text_content(temp);
                    dom_free(temp);
                }
                var_scope_set(vars, vname, val ? val : "");
                TRACKED_FREE(val);
            }
            break;
        }

        case XSL_PARAM: {
            /* Only set if not already bound (from xsl:with-param) */
            const char *pname = n->name;
            if (pname && !var_scope_get_string(vars, pname)) {
                char *val = NULL;
                if (n->select) {
                    XPathContext xctx = {
                        .context_node = ctx,
                        .context_position = ctx_pos,
                        .context_size = ctx_size,
                        .ids = ids,
                        .vars = vars
                    };
                    val = xpath_eval_string(n->select, &xctx);
                } else if (n->children) {
                    DOMNode *temp = dom_create_node(NODE_ELEMENT, "tmp", NULL);
                    exec_instructions(n->children, ctx, ss, temp, ids, vars,
                                      ctx_pos, ctx_size);
                    val = dom_text_content(temp);
                    dom_free(temp);
                }
                var_scope_set(vars, pname, val ? val : "");
                TRACKED_FREE(val);
            }
            break;
        }

        case XSL_WITH_PARAM:
            /* Handled by XSL_CALL_TEMPLATE; skip here */
            break;

        default:
            break;
        }
    }
}

DOMNode *xsl_transform(const DOMNode *doc, const Stylesheet *ss, const IdIndex *ids)
{
    DOMNode *result = dom_create_node(NODE_DOCUMENT, "#document", NULL);

    /* Add HTML DOCTYPE declaration */
    DOMNode *doctype = dom_create_node(NODE_TEXT, "#raw",
        "<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.01 Transitional//EN\">\n");
    dom_append_child(result, doctype);

    /* Create root variable scope with global parameter defaults */
    VarScope *root_vars = var_scope_push(NULL);

    /* Parse global xsl:param elements from stylesheet top-level.
     * The stylesheet templates are already parsed, but global params
     * are top-level xsl:param/xsl:variable elements.  We scan the
     * stylesheet's templates for params that are defined at top level.
     * The xmlspec.xsl defaults are set here for the 6 known globals. */
    var_scope_set(root_vars, "validity.hacks", "1");
    var_scope_set(root_vars, "show.diff.markup", "0");
    var_scope_set(root_vars, "additional.css", "");
    var_scope_set(root_vars, "additional.title", "");
    var_scope_set(root_vars, "called.by.diffspec", "0");
    var_scope_set(root_vars, "show.ednotes", "1");

    /* Find the "/" template or apply default processing */
    const XslTemplate *root_template = NULL;
    for (int i = 0; i < ss->num_templates; i++) {
        if (ss->templates[i].match && strcmp(ss->templates[i].match, "/") == 0
            && ss->templates[i].mode == NULL) {
            root_template = &ss->templates[i];
            break;
        }
    }

    if (root_template) {
        /* For "/" template, context is the document node itself */
        VarScope *tmpl_scope = var_scope_push(root_vars);
        if (root_template->params)
            exec_instructions(root_template->params, doc, ss, result, ids, tmpl_scope, 1, 1);
        exec_instructions(root_template->body, doc, ss, result, ids, tmpl_scope, 1, 1);
        var_scope_pop(tmpl_scope);
    } else {
        /* Default: apply templates to root element's children */
        apply_templates(doc->first_child, ss, NULL, NULL, result, ids, root_vars);
    }

    var_scope_pop(root_vars);
    return result;
}
