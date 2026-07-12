// Serialize.cpp — faithful port of benchmarks/c-xalan/xml_serialize.c.
//
// Idiomatic substitutions vs the C original (see task brief):
//   - StrBuf                          -> std::string (built with operator+=)
//   - DOMNode*                        -> const Node*
//   - node->attrs (linked list)       -> node->attrs (std::vector<Attribute>),
//                                        iterated in declaration order
//   - node->first_child/next_sibling  -> node->children
//                                        (std::vector<unique_ptr<Node>>)
#include "Serialize.hpp"

#include <cctype>
#include <cstddef>

namespace cpp_xalan {

namespace {

// ── HTML void elements ────────────────────────────────────────────────
// Void elements must not have a closing tag in HTML output.

bool equal_ignore_case(const std::string& a, const char* b) {
    std::size_t i = 0;
    for (; i < a.size() && b[i] != '\0'; ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return i == a.size() && b[i] == '\0';
}

bool is_void_element(const std::string& name) {
    static const char* voids[] = {
        "area", "base", "br", "col", "embed", "hr", "img", "input",
        "link", "meta", "param", "source", "track", "wbr", nullptr
    };
    for (int i = 0; voids[i]; ++i)
        if (equal_ignore_case(name, voids[i])) return true;
    return false;
}

// ── Entity encoding helpers ─────────────────────────────────────────────

// HTML named entities for Latin-1 supplement (U+00A0-U+00FF).
// Xalan-J outputs named entities for these in HTML mode.
const char* html_entity_name(unsigned int cp) {
    static const char* names[] = {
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
    return nullptr;
}

// Try to output the UTF-8 character starting at text[i] as an HTML named
// entity. Returns number of bytes consumed, or 0 if not a Latin-1 entity.
std::size_t try_html_entity(const std::string& text, std::size_t i, std::string& out) {
    unsigned char c0 = static_cast<unsigned char>(text[i]);
    if (c0 < 0x80) return 0;
    // Decode 2-byte UTF-8: 0xC2-0xC3 followed by 0x80-0xBF = U+0080-U+00FF.
    // text[i + 1] is well-defined even at i + 1 == text.size() (the
    // trailing NUL), mirroring the C original's NUL-terminated string scan.
    unsigned char c1 = static_cast<unsigned char>(text[i + 1]);
    if ((c0 == 0xC2 || c0 == 0xC3) && (c1 & 0xC0) == 0x80) {
        unsigned int cp = (static_cast<unsigned int>(c0 & 0x1F) << 6) |
                           static_cast<unsigned int>(c1 & 0x3F);
        if (cp >= 0xA0 && cp <= 0xFF) {
            const char* name = html_entity_name(cp);
            if (name) {
                out += '&';
                out += name;
                out += ';';
                return 2;
            }
        }
    }
    return 0;
}

// Escape text content: &, < and > must be escaped (matching Xalan-J).
// Latin-1 characters output as HTML named entities.
void serialize_text_content(const std::string& text, std::string& out) {
    std::size_t i = 0;
    while (i < text.size()) {
        char c = text[i];
        if (c == '&') { out += "&amp;"; ++i; }
        else if (c == '<') { out += "&lt;"; ++i; }
        else if (c == '>') { out += "&gt;"; ++i; }
        else {
            std::size_t consumed = try_html_entity(text, i, out);
            if (consumed) { i += consumed; }
            else { out += c; ++i; }
        }
    }
}

// Escape attribute value: &, <, and " must be escaped.
void serialize_attr_value(const std::string& val, std::string& out) {
    for (char c : val) {
        if (c == '"')      out += "&quot;";
        else if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else                out += c;
    }
}

void serialize_node(const Node* node, std::string& out) {
    if (!node) return;

    switch (node->type) {
    case NodeType::Text:
        if (node->name == "#raw") {
            // disable-output-escaping: output raw, no entity encoding
            out += node->value;
        } else {
            serialize_text_content(node->value, out);
        }
        break;

    case NodeType::Element:
        out += '<';
        out += node->name;
        // Attributes, in declaration order.
        for (const Attribute& a : node->attrs) {
            out += ' ';
            out += a.name;
            out += "=\"";
            serialize_attr_value(a.value, out);
            out += '"';
        }
        if (is_void_element(node->name)) {
            // Void elements: no closing tag, no children
            out += '>';
        } else if (node->children.empty()) {
            // Non-void with no children: use explicit close tag
            out += "></";
            out += node->name;
            out += '>';
        } else {
            out += '>';
            for (const auto& c : node->children) serialize_node(c.get(), out);
            out += "</";
            out += node->name;
            out += '>';
        }
        break;

    case NodeType::Document:
        for (const auto& c : node->children) serialize_node(c.get(), out);
        break;

    case NodeType::Attribute:
        // Shouldn't be serialized standalone
        break;
    }
}

} // namespace

std::string xml_serialize(const Node* node) {
    std::string out;
    serialize_node(node, out);
    return out;
}

} // namespace cpp_xalan
