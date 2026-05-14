#include "xalan.h"

/* Parse XSL DOM tree into Stylesheet structure.
   The XSLT stylesheet is XML, so we parse it with xml_parse() first,
   then walk the DOM to extract templates and instructions. */

static XslNode *xsl_node_create(XslType type, const char *name,
                                const char *value, const char *select)
{
    XslNode *n = TRACKED_CALLOC(1, sizeof(XslNode));
    n->type = type;
    if (name)   n->name   = TRACKED_STRDUP(name);
    if (value)  n->value  = TRACKED_STRDUP(value);
    if (select) n->select = TRACKED_STRDUP(select);
    return n;
}

static void xsl_node_free(XslNode *n)
{
    if (!n) return;
    xsl_node_free(n->children);
    xsl_node_free(n->next);
    xsl_node_free(n->attrs);
    TRACKED_FREE(n->name);
    TRACKED_FREE(n->value);
    TRACKED_FREE(n->select);
    TRACKED_FREE(n);
}

/* Check if element name is in xsl namespace */
static int is_xsl(const char *name, const char *local)
{
    if (!name) return 0;
    /* Match "xsl:local" */
    size_t plen = strlen("xsl:");
    if (strncmp(name, "xsl:", plen) == 0)
        return strcmp(name + plen, local) == 0;
    return 0;
}

static XslNode *convert_dom_to_xsl(const DOMNode *dom);

static XslNode *convert_children(const DOMNode *parent)
{
    XslNode *head = NULL, *tail = NULL;
    for (DOMNode *c = parent->first_child; c; c = c->next_sibling) {
        XslNode *xn = convert_dom_to_xsl(c);
        if (!xn) continue;
        if (!head) head = xn;
        else tail->next = xn;
        tail = xn;
    }
    return head;
}

static XslNode *convert_dom_to_xsl(const DOMNode *dom)
{
    if (!dom) return NULL;

    if (dom->type == NODE_TEXT) {
        if (!dom->value || dom->value[0] == '\0') return NULL;
        /* Skip whitespace-only text nodes */
        int all_ws = 1;
        for (const char *p = dom->value; *p; p++)
            if (!isspace((unsigned char)*p)) { all_ws = 0; break; }
        if (all_ws) return NULL;
        return xsl_node_create(XSL_TEXT, NULL, dom->value, NULL);
    }

    if (dom->type != NODE_ELEMENT) return NULL;

    const char *name = dom->name;

    if (is_xsl(name, "apply-templates")) {
        const char *sel = dom_get_attr(dom, "select");
        const char *mode = dom_get_attr(dom, "mode");
        XslNode *n = xsl_node_create(XSL_APPLY_TEMPLATES, mode, NULL, sel);
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "value-of")) {
        return xsl_node_create(XSL_VALUE_OF, NULL, NULL,
                               dom_get_attr(dom, "select"));
    }
    if (is_xsl(name, "text")) {
        const char *doe = dom_get_attr(dom, "disable-output-escaping");
        char *text = dom_text_content(dom);
        XslNode *n = xsl_node_create(XSL_TEXT,
                                     (doe && strcmp(doe, "yes") == 0) ? "doe" : NULL,
                                     text, NULL);
        TRACKED_FREE(text);
        return n;
    }
    if (is_xsl(name, "if")) {
        XslNode *n = xsl_node_create(XSL_IF, NULL, dom_get_attr(dom, "test"), NULL);
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "choose")) {
        XslNode *n = xsl_node_create(XSL_CHOOSE, NULL, NULL, NULL);
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "when")) {
        XslNode *n = xsl_node_create(XSL_WHEN, NULL, dom_get_attr(dom, "test"), NULL);
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "otherwise")) {
        XslNode *n = xsl_node_create(XSL_OTHERWISE, NULL, NULL, NULL);
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "for-each")) {
        XslNode *n = xsl_node_create(XSL_FOR_EACH, NULL, NULL,
                                     dom_get_attr(dom, "select"));
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "attribute")) {
        XslNode *n = xsl_node_create(XSL_ATTRIBUTE, dom_get_attr(dom, "name"),
                                     NULL, dom_get_attr(dom, "select"));
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "element")) {
        XslNode *n = xsl_node_create(XSL_ELEMENT, dom_get_attr(dom, "name"),
                                     NULL, NULL);
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "call-template")) {
        XslNode *n = xsl_node_create(XSL_CALL_TEMPLATE,
                                     dom_get_attr(dom, "name"), NULL, NULL);
        n->children = convert_children(dom); /* with-param children */
        return n;
    }
    if (is_xsl(name, "with-param")) {
        XslNode *n = xsl_node_create(XSL_WITH_PARAM,
                                     dom_get_attr(dom, "name"), NULL,
                                     dom_get_attr(dom, "select"));
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "param")) {
        XslNode *n = xsl_node_create(XSL_PARAM, dom_get_attr(dom, "name"),
                                     NULL, dom_get_attr(dom, "select"));
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "variable")) {
        XslNode *n = xsl_node_create(XSL_VARIABLE, dom_get_attr(dom, "name"),
                                     NULL, dom_get_attr(dom, "select"));
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "copy")) {
        XslNode *n = xsl_node_create(XSL_COPY, NULL, NULL, NULL);
        n->children = convert_children(dom);
        return n;
    }
    if (is_xsl(name, "number")) {
        /* xsl:number: name=format, value=level, select=count */
        const char *level  = dom_get_attr(dom, "level");
        const char *count  = dom_get_attr(dom, "count");
        const char *format = dom_get_attr(dom, "format");
        return xsl_node_create(XSL_NUMBER,
                               format ? format : "1",
                               level  ? level  : "single",
                               count);
    }
    if (is_xsl(name, "message")) {
        return NULL; /* skip messages */
    }

    /* Skip other xsl: instructions we don't handle */
    if (strncmp(name, "xsl:", 4) == 0) {
        return NULL;
    }

    /* Literal result element */
    XslNode *n = xsl_node_create(XSL_LITERAL, name, NULL, NULL);

    /* Copy non-xsl attributes as XSL_ATTRIBUTE children prepended */
    XslNode *attr_head = NULL, *attr_tail = NULL;
    for (DOMNode *a = dom->attrs; a; a = a->next_sibling) {
        if (strncmp(a->name, "xsl:", 4) == 0) continue;
        if (strncmp(a->name, "xmlns", 5) == 0) continue;
        XslNode *an = xsl_node_create(XSL_ATTRIBUTE, a->name, a->value, NULL);
        if (!attr_head) attr_head = an;
        else attr_tail->next = an;
        attr_tail = an;
    }
    n->attrs = attr_head;
    n->children = convert_children(dom);
    return n;
}

/* Extract leading xsl:param nodes from body, moving them to a separate list.
 * Returns the new body (with params removed from the front). */
static XslNode *extract_params(XslNode *body, XslNode **out_params)
{
    XslNode *params_head = NULL, *params_tail = NULL;
    XslNode *cur = body;

    /* Extract consecutive leading XSL_PARAM nodes */
    while (cur && cur->type == XSL_PARAM) {
        XslNode *next = cur->next;
        cur->next = NULL;
        if (!params_head) params_head = cur;
        else params_tail->next = cur;
        params_tail = cur;
        cur = next;
    }

    *out_params = params_head;
    return cur;  /* remaining body */
}

Stylesheet *xsl_parse(const char *text)
{
    DOMNode *doc = xml_parse(text);
    if (!doc) return NULL;

    Stylesheet *ss = TRACKED_CALLOC(1, sizeof(Stylesheet));
    ss->capacity = 64;
    ss->templates = TRACKED_MALLOC((size_t)ss->capacity * sizeof(XslTemplate));

    /* Find the root xsl:transform or xsl:stylesheet element */
    DOMNode *root = doc->first_child;
    if (!root) { dom_free(doc); return ss; }

    /* Walk children looking for xsl:template */
    for (DOMNode *c = root->first_child; c; c = c->next_sibling) {
        if (c->type != NODE_ELEMENT) continue;
        if (!is_xsl(c->name, "template")) continue;

        if (ss->num_templates == ss->capacity) {
            ss->capacity *= 2;
            ss->templates = TRACKED_REALLOC(ss->templates,
                (size_t)ss->capacity * sizeof(XslTemplate));
        }

        XslTemplate *t = &ss->templates[ss->num_templates++];
        const char *match = dom_get_attr(c, "match");
        const char *tname = dom_get_attr(c, "name");
        const char *mode  = dom_get_attr(c, "mode");
        t->match = match ? TRACKED_STRDUP(match) : NULL;
        t->name  = tname ? TRACKED_STRDUP(tname) : NULL;
        t->mode  = mode  ? TRACKED_STRDUP(mode)  : NULL;

        XslNode *all_body = convert_children(c);
        t->body = extract_params(all_body, &t->params);
    }

    dom_free(doc);

    /* Build template name index for O(1) lookup by element name */
    memset(&ss->name_index, 0, sizeof(ss->name_index));
    ss->wildcard_idxs = NULL;
    ss->num_wildcards = 0;

    int wc_cap = 0;
    for (int i = 0; i < ss->num_templates; i++) {
        const char *match = ss->templates[i].match;
        if (!match) continue;

        if (strcmp(match, "*") == 0) {
            if (ss->num_wildcards == wc_cap) {
                wc_cap = wc_cap ? wc_cap * 2 : 8;
                ss->wildcard_idxs = TRACKED_REALLOC(ss->wildcard_idxs,
                    (size_t)wc_cap * sizeof(int));
            }
            ss->wildcard_idxs[ss->num_wildcards++] = i;
            continue;
        }
        if (strcmp(match, "/") == 0) continue;

        /* Extract element names from pipe-separated match patterns */
        const char *p = match;
        while (*p) {
            while (*p && isspace((unsigned char)*p)) p++;
            /* Find end of this alternative (next top-level '|') */
            int depth = 0; char iq = 0;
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
            while (len > 0 && isspace((unsigned char)p[len-1])) len--;

            /* Extract the element name (last component, before any '[') */
            const char *name_start = p;
            int name_len = len;
            /* Skip "parent/" prefix */
            for (int k = 0; k < len; k++) {
                if (p[k] == '/') { name_start = p + k + 1; name_len = len - k - 1; break; }
            }
            /* Trim predicate '[...]' */
            for (int k = 0; k < name_len; k++) {
                if (name_start[k] == '[') { name_len = k; break; }
            }

            if (name_len > 0 && name_len < 128) {
                char nbuf[128];
                memcpy(nbuf, name_start, (size_t)name_len);
                nbuf[name_len] = '\0';

                /* Hash and insert into index */
                unsigned h = 5381;
                for (const char *s = nbuf; *s; s++)
                    h = ((h << 5) + h) + (unsigned char)*s;
                int bucket = (int)(h % TMPL_INDEX_BUCKETS);

                TmplIndexEntry *e = TRACKED_MALLOC(sizeof(TmplIndexEntry));
                e->template_idx = i;
                e->next = ss->name_index.buckets[bucket];
                ss->name_index.buckets[bucket] = e;
            }

            p = bar ? bar + 1 : p + len;
        }
    }

    return ss;
}

void xsl_free(Stylesheet *ss)
{
    if (!ss) return;
    for (int i = 0; i < ss->num_templates; i++) {
        TRACKED_FREE(ss->templates[i].match);
        TRACKED_FREE(ss->templates[i].name);
        TRACKED_FREE(ss->templates[i].mode);
        xsl_node_free(ss->templates[i].body);
        xsl_node_free(ss->templates[i].params);
    }
    TRACKED_FREE(ss->templates);
    /* Free template name index */
    for (int b = 0; b < TMPL_INDEX_BUCKETS; b++) {
        TmplIndexEntry *e = ss->name_index.buckets[b];
        while (e) {
            TmplIndexEntry *next = e->next;
            TRACKED_FREE(e);
            e = next;
        }
    }
    TRACKED_FREE(ss->wildcard_idxs);
    TRACKED_FREE(ss);
}
