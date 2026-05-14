#include "xalan.h"
#include <strings.h>

/* ── HTML void elements ────────────────────────────────────────────── */
/* Void elements must not have a closing tag in HTML output. */

static int is_void_element(const char *name)
{
    static const char *voids[] = {
        "area", "base", "br", "col", "embed", "hr", "img", "input",
        "link", "meta", "param", "source", "track", "wbr", NULL
    };
    for (int i = 0; voids[i]; i++)
        if (strcasecmp(name, voids[i]) == 0) return 1;
    return 0;
}

/* ── Entity encoding helpers ──────────────────────────────────────── */

/* HTML named entities for Latin-1 supplement (U+00A0-U+00FF).
   Xalan-J outputs named entities for these in HTML mode. */
static const char *html_entity_name(unsigned int cp) {
    static const char *names[] = {
        "nbsp",   "iexcl",  "cent",   "pound",  "curren", "yen",    "brvbar", "sect",
        "uml",    "copy",   "ordf",   "laquo",  "not",    "shy",    "reg",    "macr",
        "deg",    "plusmn", "sup2",   "sup3",   "acute",  "micro",  "para",   "middot",
        "cedil",  "sup1",   "ordm",   "raquo",  "frac14", "frac12", "frac34", "iquest",
        "Agrave", "Aacute", "Acirc",  "Atilde", "Auml",   "Aring",  "AElig",  "Ccedil",
        "Egrave", "Eacute", "Ecirc",  "Euml",   "Igrave", "Iacute", "Icirc",  "Iuml",
        "ETH",    "Ntilde", "Ograve", "Oacute", "Ocirc",  "Otilde", "Ouml",   "times",
        "Oslash", "Ugrave", "Uacute", "Ucirc",  "Uuml",   "Yacute", "THORN",  "szlig",
        "agrave", "aacute", "acirc",  "atilde", "auml",   "aring",  "aelig",  "ccedil",
        "egrave", "eacute", "ecirc",  "euml",   "igrave", "iacute", "icirc",  "iuml",
        "eth",    "ntilde", "ograve", "oacute", "ocirc",  "otilde", "ouml",   "divide",
        "oslash", "ugrave", "uacute", "ucirc",  "uuml",   "yacute", "thorn",  "yuml",
    };
    if (cp >= 0xA0 && cp <= 0xFF) return names[cp - 0xA0];
    return NULL;
}

/* Try to output a UTF-8 character as an HTML named entity.
   Returns number of bytes consumed, or 0 if not a Latin-1 entity. */
static int try_html_entity(const char *p, StrBuf *sb) {
    unsigned char c0 = (unsigned char)p[0];
    if (c0 < 0x80) return 0;
    /* Decode 2-byte UTF-8: 0xC2-0xC3 followed by 0x80-0xBF = U+0080-U+00FF */
    if ((c0 == 0xC2 || c0 == 0xC3) && ((unsigned char)p[1] & 0xC0) == 0x80) {
        unsigned int cp = ((c0 & 0x1F) << 6) | ((unsigned char)p[1] & 0x3F);
        if (cp >= 0xA0 && cp <= 0xFF) {
            const char *name = html_entity_name((unsigned char)cp);
            if (name) {
                strbuf_append_char(sb, '&');
                strbuf_append(sb, name);
                strbuf_append_char(sb, ';');
                return 2;
            }
        }
    }
    return 0;
}

/* Escape text content: &, < and > must be escaped (matching Xalan-J).
   Latin-1 characters output as HTML named entities. */
static void serialize_text_content(const char *text, StrBuf *sb)
{
    if (!text) return;
    for (const char *p = text; *p; ) {
        if (*p == '&')       { strbuf_append(sb, "&amp;"); p++; }
        else if (*p == '<')  { strbuf_append(sb, "&lt;"); p++; }
        else if (*p == '>')  { strbuf_append(sb, "&gt;"); p++; }
        else {
            int consumed = try_html_entity(p, sb);
            if (consumed) { p += consumed; }
            else { strbuf_append_char(sb, *p); p++; }
        }
    }
}

/* Escape attribute value: &, <, and " must be escaped. */
static void serialize_attr_value(const char *val, StrBuf *sb)
{
    if (!val) return;
    for (const char *p = val; *p; p++) {
        if (*p == '"')       strbuf_append(sb, "&quot;");
        else if (*p == '&')  strbuf_append(sb, "&amp;");
        else if (*p == '<')  strbuf_append(sb, "&lt;");
        else                 strbuf_append_char(sb, *p);
    }
}

static void serialize_node(const DOMNode *node, StrBuf *sb)
{
    if (!node) return;

    switch (node->type) {
    case NODE_TEXT:
        if (node->name && strcmp(node->name, "#raw") == 0) {
            /* disable-output-escaping: output raw, no entity encoding */
            strbuf_append(sb, node->value);
        } else {
            serialize_text_content(node->value, sb);
        }
        break;

    case NODE_ELEMENT:
        strbuf_append_char(sb, '<');
        strbuf_append(sb, node->name);
        /* Attributes */
        for (DOMNode *a = node->attrs; a; a = a->next_sibling) {
            strbuf_append_char(sb, ' ');
            strbuf_append(sb, a->name);
            strbuf_append(sb, "=\"");
            serialize_attr_value(a->value, sb);
            strbuf_append_char(sb, '"');
        }
        if (is_void_element(node->name)) {
            /* Void elements: no closing tag, no children */
            strbuf_append_char(sb, '>');
        } else if (!node->first_child) {
            /* Non-void with no children: use explicit close tag */
            strbuf_append(sb, "></");
            strbuf_append(sb, node->name);
            strbuf_append_char(sb, '>');
        } else {
            strbuf_append_char(sb, '>');
            for (DOMNode *c = node->first_child; c; c = c->next_sibling)
                serialize_node(c, sb);
            strbuf_append(sb, "</");
            strbuf_append(sb, node->name);
            strbuf_append_char(sb, '>');
        }
        break;

    case NODE_DOCUMENT:
        for (DOMNode *c = node->first_child; c; c = c->next_sibling)
            serialize_node(c, sb);
        break;

    case NODE_ATTRIBUTE:
        /* Shouldn't be serialized standalone */
        break;
    }
}

char *xml_serialize(const DOMNode *node)
{
    StrBuf sb;
    strbuf_init(&sb);
    serialize_node(node, &sb);
    return strbuf_finish(&sb);
}
