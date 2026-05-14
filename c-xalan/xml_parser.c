#include "xalan.h"

/* ── String buffer ───────────────────────────────────────────────── */

void strbuf_init(StrBuf *sb)
{
    sb->cap = 256;
    sb->len = 0;
    sb->data = TRACKED_MALLOC((size_t)sb->cap);
    sb->data[0] = '\0';
}

void strbuf_append(StrBuf *sb, const char *s)
{
    if (!s) return;
    int slen = (int)strlen(s);
    strbuf_appendn(sb, s, slen);
}

void strbuf_appendn(StrBuf *sb, const char *s, int n)
{
    if (sb->len + n + 1 > sb->cap) {
        while (sb->len + n + 1 > sb->cap) sb->cap *= 2;
        sb->data = TRACKED_REALLOC(sb->data, (size_t)sb->cap);
    }
    memcpy(sb->data + sb->len, s, (size_t)n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

void strbuf_append_char(StrBuf *sb, char c)
{
    strbuf_appendn(sb, &c, 1);
}

char *strbuf_finish(StrBuf *sb)
{
    return sb->data; /* caller owns */
}

/* ── DOM helpers ─────────────────────────────────────────────────── */

static int g_next_node_id = 1;

DOMNode *dom_create_node(NodeType type, const char *name, const char *value)
{
    DOMNode *n = TRACKED_CALLOC(1, sizeof(DOMNode));
    n->type = type;
    n->node_id = g_next_node_id++;
    if (name)  n->name  = TRACKED_STRDUP(name);
    if (value) n->value = TRACKED_STRDUP(value);
    return n;
}

void dom_append_child(DOMNode *parent, DOMNode *child)
{
    child->parent = parent;
    child->next_sibling = NULL;
    if (!parent->first_child) {
        parent->first_child = child;
        parent->last_child = child;
    } else {
        parent->last_child->next_sibling = child;
        parent->last_child = child;
    }
    parent->num_children++;
}

static void dom_add_attr(DOMNode *elem, const char *name, const char *value)
{
    DOMNode *a = dom_create_node(NODE_ATTRIBUTE, name, value);
    a->next_sibling = NULL;
    if (!elem->attrs) {
        elem->attrs = a;
    } else {
        DOMNode *last = elem->attrs;
        while (last->next_sibling) last = last->next_sibling;
        last->next_sibling = a;
    }
}

const char *dom_get_attr(const DOMNode *node, const char *name)
{
    for (DOMNode *a = node->attrs; a; a = a->next_sibling)
        if (strcmp(a->name, name) == 0) return a->value;
    return NULL;
}

/* Internal: append text content into an existing StrBuf (avoids intermediate allocations) */
static void dom_text_content_sb(const DOMNode *node, StrBuf *sb)
{
    if (!node) return;
    if (node->type == NODE_TEXT) {
        if (node->value) strbuf_append(sb, node->value);
        return;
    }
    for (DOMNode *c = node->first_child; c; c = c->next_sibling)
        dom_text_content_sb(c, sb);
}

char *dom_text_content(const DOMNode *node)
{
    if (!node) return TRACKED_STRDUP("");
    if (node->type == NODE_TEXT)
        return TRACKED_STRDUP(node->value ? node->value : "");

    StrBuf sb;
    strbuf_init(&sb);
    dom_text_content_sb(node, &sb);
    return strbuf_finish(&sb);
}

void dom_free(DOMNode *node)
{
    if (!node) return;
    /* Free children */
    DOMNode *c = node->first_child;
    while (c) {
        DOMNode *next = c->next_sibling;
        dom_free(c);
        c = next;
    }
    /* Free attributes */
    DOMNode *a = node->attrs;
    while (a) {
        DOMNode *next = a->next_sibling;
        TRACKED_FREE(a->name);
        TRACKED_FREE(a->value);
        TRACKED_FREE(a);
        a = next;
    }
    TRACKED_FREE(node->name);
    TRACKED_FREE(node->value);
    TRACKED_FREE(node);
}

/* ── XML Parser ──────────────────────────────────────────────────── */

typedef struct {
    const char *text;
    int         pos;
} Parser;

static char peek(Parser *p) { return p->text[p->pos]; }
static char advance(Parser *p) { return p->text[p->pos++]; }
static void skip_ws(Parser *p) { while (isspace((unsigned char)peek(p))) p->pos++; }

static int starts_with(Parser *p, const char *prefix)
{
    return strncmp(p->text + p->pos, prefix, strlen(prefix)) == 0;
}

static void skip_until(Parser *p, const char *end)
{
    const char *found = strstr(p->text + p->pos, end);
    if (found) p->pos = (int)(found - p->text) + (int)strlen(end);
    else p->pos += (int)strlen(p->text + p->pos); /* skip to end */
}

/* Decode a character entity */
static void decode_entity(Parser *p, StrBuf *sb)
{
    p->pos++; /* skip & */
    if (starts_with(p, "amp;"))  { strbuf_append_char(sb, '&'); p->pos += 4; }
    else if (starts_with(p, "lt;"))   { strbuf_append_char(sb, '<'); p->pos += 3; }
    else if (starts_with(p, "gt;"))   { strbuf_append_char(sb, '>'); p->pos += 3; }
    else if (starts_with(p, "quot;")) { strbuf_append_char(sb, '"'); p->pos += 5; }
    else if (starts_with(p, "apos;")) { strbuf_append_char(sb, '\''); p->pos += 5; }
    else if (peek(p) == '#') {
        p->pos++; /* skip # */
        unsigned int codepoint = 0;
        if (peek(p) == 'x' || peek(p) == 'X') {
            p->pos++; /* skip x */
            while (peek(p) && peek(p) != ';') {
                char c = peek(p);
                if (c >= '0' && c <= '9') codepoint = codepoint * 16 + (unsigned int)(c - '0');
                else if (c >= 'a' && c <= 'f') codepoint = codepoint * 16 + (unsigned int)(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') codepoint = codepoint * 16 + (unsigned int)(c - 'A' + 10);
                else break;
                p->pos++;
            }
        } else {
            while (peek(p) && peek(p) != ';') {
                char c = peek(p);
                if (c >= '0' && c <= '9') codepoint = codepoint * 10 + (unsigned int)(c - '0');
                else break;
                p->pos++;
            }
        }
        if (peek(p) == ';') p->pos++; /* skip ; */
        /* Encode codepoint as UTF-8 */
        if (codepoint < 0x80) {
            strbuf_append_char(sb, (char)codepoint);
        } else if (codepoint < 0x800) {
            strbuf_append_char(sb, (char)(0xC0 | (codepoint >> 6)));
            strbuf_append_char(sb, (char)(0x80 | (codepoint & 0x3F)));
        } else if (codepoint < 0x10000) {
            strbuf_append_char(sb, (char)(0xE0 | (codepoint >> 12)));
            strbuf_append_char(sb, (char)(0x80 | ((codepoint >> 6) & 0x3F)));
            strbuf_append_char(sb, (char)(0x80 | (codepoint & 0x3F)));
        } else {
            strbuf_append_char(sb, (char)(0xF0 | (codepoint >> 18)));
            strbuf_append_char(sb, (char)(0x80 | ((codepoint >> 12) & 0x3F)));
            strbuf_append_char(sb, (char)(0x80 | ((codepoint >> 6) & 0x3F)));
            strbuf_append_char(sb, (char)(0x80 | (codepoint & 0x3F)));
        }
    } else {
        /* Unknown entity — copy as-is */
        strbuf_append_char(sb, '&');
    }
}

static char *parse_attr_value(Parser *p)
{
    char quote = advance(p); /* ' or " */
    StrBuf sb;
    strbuf_init(&sb);
    while (peek(p) && peek(p) != quote) {
        if (peek(p) == '&')
            decode_entity(p, &sb);
        else
            strbuf_append_char(&sb, advance(p));
    }
    if (peek(p) == quote) advance(p);
    char *val = strbuf_finish(&sb);
    /* XML attribute value normalization: replace \n, \r, \t with spaces */
    for (char *c = val; *c; c++) {
        if (*c == '\n' || *c == '\r' || *c == '\t') *c = ' ';
    }
    return val;
}

static char *parse_name(Parser *p)
{
    int start = p->pos;
    while (peek(p) && (isalnum((unsigned char)peek(p)) || peek(p) == ':' ||
           peek(p) == '-' || peek(p) == '_' || peek(p) == '.'))
        advance(p);
    int len = p->pos - start;
    char *name = TRACKED_MALLOC((size_t)len + 1);
    memcpy(name, p->text + start, (size_t)len);
    name[len] = '\0';
    return name;
}

static DOMNode *parse_element(Parser *p);

static void parse_content(Parser *p, DOMNode *parent)
{
    while (peek(p) && !starts_with(p, "</")) {
        if (starts_with(p, "<!--")) {
            skip_until(p, "-->");
        } else if (starts_with(p, "<?")) {
            skip_until(p, "?>");
        } else if (starts_with(p, "<![CDATA[")) {
            p->pos += 9;
            int start = p->pos;
            const char *end = strstr(p->text + p->pos, "]]>");
            int len = end ? (int)(end - (p->text + p->pos)) : 0;
            if (len > 0) {
                char *text = TRACKED_MALLOC((size_t)len + 1);
                memcpy(text, p->text + start, (size_t)len);
                text[len] = '\0';
                DOMNode *tn = dom_create_node(NODE_TEXT, NULL, text);
                dom_append_child(parent, tn);
                TRACKED_FREE(text);
            }
            if (end) p->pos = (int)(end - p->text) + 3;
        } else if (peek(p) == '<') {
            DOMNode *child = parse_element(p);
            if (child) dom_append_child(parent, child);
        } else {
            /* Text content */
            StrBuf sb;
            strbuf_init(&sb);
            while (peek(p) && peek(p) != '<') {
                if (peek(p) == '&')
                    decode_entity(p, &sb);
                else
                    strbuf_append_char(&sb, advance(p));
            }
            if (sb.len > 0) {
                DOMNode *tn = dom_create_node(NODE_TEXT, NULL, sb.data);
                dom_append_child(parent, tn);
            }
            TRACKED_FREE(sb.data);
        }
    }
}

static DOMNode *parse_element(Parser *p)
{
    if (peek(p) != '<') return NULL;
    advance(p); /* < */

    char *tag = parse_name(p);
    DOMNode *elem = dom_create_node(NODE_ELEMENT, tag, NULL);
    TRACKED_FREE(tag);

    /* Attributes */
    while (1) {
        skip_ws(p);
        if (peek(p) == '/' || peek(p) == '>' || !peek(p)) break;
        char *aname = parse_name(p);
        skip_ws(p);
        char *aval = NULL;
        if (peek(p) == '=') {
            advance(p); /* = */
            skip_ws(p);
            aval = parse_attr_value(p);
        }
        dom_add_attr(elem, aname, aval ? aval : "");
        TRACKED_FREE(aname);
        TRACKED_FREE(aval);
    }

    if (starts_with(p, "/>")) {
        p->pos += 2;
        return elem;
    }

    if (peek(p) == '>') advance(p);

    /* Content */
    parse_content(p, elem);

    /* Closing tag */
    if (starts_with(p, "</")) {
        p->pos += 2;
        while (peek(p) && peek(p) != '>') advance(p);
        if (peek(p) == '>') advance(p);
    }

    return elem;
}

DOMNode *xml_parse(const char *text)
{
    Parser p = {.text = text, .pos = 0};
    g_next_node_id = 1;

    DOMNode *doc = dom_create_node(NODE_DOCUMENT, "#document", NULL);

    /* Skip BOM, XML declaration, comments, whitespace */
    while (1) {
        skip_ws(&p);
        if (!peek(&p)) break;
        if (starts_with(&p, "<?")) { skip_until(&p, "?>"); continue; }
        if (starts_with(&p, "<!--")) { skip_until(&p, "-->"); continue; }
        if (starts_with(&p, "<!DOCTYPE")) {
            /* Skip DOCTYPE, handling internal subset [...]  */
            while (peek(&p) && peek(&p) != '>' && peek(&p) != '[') advance(&p);
            if (peek(&p) == '[') {
                advance(&p); /* [ */
                while (peek(&p) && peek(&p) != ']') advance(&p);
                if (peek(&p) == ']') advance(&p);
            }
            while (peek(&p) && peek(&p) != '>') advance(&p);
            if (peek(&p) == '>') advance(&p);
            continue;
        }
        if (peek(&p) == '<') {
            DOMNode *root = parse_element(&p);
            if (root) dom_append_child(doc, root);
            break;
        }
        advance(&p);
    }

    return doc;
}

/* ── ID Index ───────────────────────────────────────────────────── */

static unsigned int id_hash(const char *s) {
    unsigned int h = 5381;
    while (*s) h = ((h << 5) + h) + (unsigned char)*s++;
    return h % ID_INDEX_BUCKETS;
}

IdIndex *id_index_create(void) {
    return TRACKED_CALLOC(1, sizeof(IdIndex));
}

void id_index_insert(IdIndex *idx, const char *id, DOMNode *node) {
    unsigned int h = id_hash(id);
    IdEntry *e = TRACKED_MALLOC(sizeof(IdEntry));
    e->id = TRACKED_STRDUP(id);
    e->node = node;
    e->next = idx->buckets[h];
    idx->buckets[h] = e;
}

DOMNode *id_index_lookup(const IdIndex *idx, const char *id) {
    if (!idx || !id) return NULL;
    unsigned int h = id_hash(id);
    for (IdEntry *e = idx->buckets[h]; e; e = e->next) {
        if (strcmp(e->id, id) == 0) return e->node;
    }
    return NULL;
}

void id_index_free(IdIndex *idx) {
    if (!idx) return;
    for (int i = 0; i < ID_INDEX_BUCKETS; i++) {
        IdEntry *e = idx->buckets[i];
        while (e) {
            IdEntry *next = e->next;
            TRACKED_FREE(e->id);
            TRACKED_FREE(e);
            e = next;
        }
    }
    TRACKED_FREE(idx);
}

void build_id_index(DOMNode *node, IdIndex *idx) {
    if (node->type == NODE_ELEMENT) {
        const char *id = dom_get_attr(node, "id");
        if (id) id_index_insert(idx, id, node);
    }
    for (DOMNode *c = node->first_child; c; c = c->next_sibling)
        build_id_index(c, idx);
}

void generate_id_str(const DOMNode *node, char *buf, int bufsize) {
    snprintf(buf, bufsize, "N%x", (unsigned)node->node_id);
}
