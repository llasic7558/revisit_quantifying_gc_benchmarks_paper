// Dom.cpp — faithful port of benchmarks/c-xalan/xml_parser.c's DOM helpers
// and recursive-descent XML parser (xml_parse / parse_element /
// parse_content / parse_attr_value / parse_name / decode_entity).
//
// Idiomatic substitutions vs the C original (see task brief):
//   - StrBuf                    -> std::string
//   - dom_create_node/append    -> Node ctor + add_child (RAII, unique_ptr)
//   - TRACKED_* / dom_free      -> plain locals; children owned by
//                                  vector<unique_ptr<Node>>, no manual free
//   - g_next_node_id            -> anonymous-namespace counter, reset at
//                                  the start of xml_parse (matches c-xalan)
//   - Parser{text,pos}          -> local Cursor{text&, pos}
//
// IdIndex/build_id_index/generate_id_str are NOT ported here — they belong
// to the XPath module (a later task).
#include "Dom.hpp"

#include <cctype>
#include <cstring>

namespace cpp_xalan {

namespace {

// Monotonic node-id counter, matches c-xalan's g_next_node_id. Reset at the
// start of every xml_parse() call.
int g_next_node_id = 1;

// ── Parser cursor ──────────────────────────────────────────────────────
struct Cursor {
    const std::string& text;
    std::size_t pos = 0;
};

char peek(const Cursor& p) {
    return p.pos < p.text.size() ? p.text[p.pos] : '\0';
}

char advance(Cursor& p) {
    char c = peek(p);
    ++p.pos;
    return c;
}

void skip_ws(Cursor& p) {
    while (std::isspace(static_cast<unsigned char>(peek(p)))) ++p.pos;
}

bool starts_with(const Cursor& p, const char* prefix) {
    std::size_t plen = std::strlen(prefix);
    if (p.text.size() - p.pos < plen) return false;
    return p.text.compare(p.pos, plen, prefix) == 0;
}

void skip_until(Cursor& p, const char* end) {
    std::size_t found = p.text.find(end, p.pos);
    if (found != std::string::npos) p.pos = found + std::strlen(end);
    else p.pos = p.text.size(); // skip to end
}

// Decode a character entity (named or &#...;/&#x...;) and append the
// decoded UTF-8 bytes to out.
void decode_entity(Cursor& p, std::string& out) {
    ++p.pos; // skip &
    if (starts_with(p, "amp;")) { out += '&'; p.pos += 4; }
    else if (starts_with(p, "lt;")) { out += '<'; p.pos += 3; }
    else if (starts_with(p, "gt;")) { out += '>'; p.pos += 3; }
    else if (starts_with(p, "quot;")) { out += '"'; p.pos += 5; }
    else if (starts_with(p, "apos;")) { out += '\''; p.pos += 5; }
    else if (peek(p) == '#') {
        ++p.pos; // skip #
        unsigned int codepoint = 0;
        if (peek(p) == 'x' || peek(p) == 'X') {
            ++p.pos; // skip x
            while (peek(p) != '\0' && peek(p) != ';') {
                char c = peek(p);
                if (c >= '0' && c <= '9') codepoint = codepoint * 16 + static_cast<unsigned int>(c - '0');
                else if (c >= 'a' && c <= 'f') codepoint = codepoint * 16 + static_cast<unsigned int>(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') codepoint = codepoint * 16 + static_cast<unsigned int>(c - 'A' + 10);
                else break;
                ++p.pos;
            }
        } else {
            while (peek(p) != '\0' && peek(p) != ';') {
                char c = peek(p);
                if (c >= '0' && c <= '9') codepoint = codepoint * 10 + static_cast<unsigned int>(c - '0');
                else break;
                ++p.pos;
            }
        }
        if (peek(p) == ';') ++p.pos; // skip ;
        // Encode codepoint as UTF-8
        if (codepoint < 0x80) {
            out += static_cast<char>(codepoint);
        } else if (codepoint < 0x800) {
            out += static_cast<char>(0xC0 | (codepoint >> 6));
            out += static_cast<char>(0x80 | (codepoint & 0x3F));
        } else if (codepoint < 0x10000) {
            out += static_cast<char>(0xE0 | (codepoint >> 12));
            out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (codepoint & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (codepoint >> 18));
            out += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (codepoint & 0x3F));
        }
    } else {
        // Unknown entity — copy as-is
        out += '&';
    }
}

std::string parse_attr_value(Cursor& p) {
    char quote = advance(p); // ' or "
    std::string val;
    while (peek(p) != '\0' && peek(p) != quote) {
        if (peek(p) == '&') decode_entity(p, val);
        else val += advance(p);
    }
    if (peek(p) == quote) advance(p);
    // XML attribute value normalization: replace \n, \r, \t with spaces
    for (char& c : val) {
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    return val;
}

std::string parse_name(Cursor& p) {
    std::size_t start = p.pos;
    while (peek(p) != '\0' &&
           (std::isalnum(static_cast<unsigned char>(peek(p))) ||
            peek(p) == ':' || peek(p) == '-' || peek(p) == '_' || peek(p) == '.')) {
        advance(p);
    }
    return p.text.substr(start, p.pos - start);
}

std::unique_ptr<Node> parse_element(Cursor& p);

void parse_content(Cursor& p, Node& parent) {
    while (peek(p) != '\0' && !starts_with(p, "</")) {
        if (starts_with(p, "<!--")) {
            skip_until(p, "-->");
        } else if (starts_with(p, "<?")) {
            skip_until(p, "?>");
        } else if (starts_with(p, "<![CDATA[")) {
            p.pos += 9;
            std::size_t start = p.pos;
            std::size_t end = p.text.find("]]>", p.pos);
            std::size_t len = (end != std::string::npos) ? (end - p.pos) : 0;
            if (len > 0) {
                parent.add_child(std::make_unique<Node>(NodeType::Text, std::string(),
                                                          p.text.substr(start, len)));
            }
            if (end != std::string::npos) p.pos = end + 3;
        } else if (peek(p) == '<') {
            auto child = parse_element(p);
            if (child) parent.add_child(std::move(child));
        } else {
            // Text content
            std::string text;
            while (peek(p) != '\0' && peek(p) != '<') {
                if (peek(p) == '&') decode_entity(p, text);
                else text += advance(p);
            }
            if (!text.empty()) {
                parent.add_child(std::make_unique<Node>(NodeType::Text, std::string(), std::move(text)));
            }
        }
    }
}

std::unique_ptr<Node> parse_element(Cursor& p) {
    if (peek(p) != '<') return nullptr;
    advance(p); // <

    std::string tag = parse_name(p);
    auto elem = std::make_unique<Node>(NodeType::Element, std::move(tag), std::string());

    // Attributes
    while (true) {
        skip_ws(p);
        char c = peek(p);
        if (c == '/' || c == '>' || c == '\0') break;
        std::string aname = parse_name(p);
        skip_ws(p);
        std::string aval;
        if (peek(p) == '=') {
            advance(p); // =
            skip_ws(p);
            aval = parse_attr_value(p);
        }
        elem->add_attr(std::move(aname), std::move(aval));
    }

    if (starts_with(p, "/>")) {
        p.pos += 2;
        return elem;
    }

    if (peek(p) == '>') advance(p);

    // Content
    parse_content(p, *elem);

    // Closing tag
    if (starts_with(p, "</")) {
        p.pos += 2;
        while (peek(p) != '\0' && peek(p) != '>') advance(p);
        if (peek(p) == '>') advance(p);
    }

    return elem;
}

void collect_text(const Node* node, std::string& out) {
    if (!node) return;
    if (node->type == NodeType::Text) {
        out += node->value;
        return;
    }
    for (const auto& c : node->children) collect_text(c.get(), out);
}

} // namespace

// ── Node ────────────────────────────────────────────────────────────────

Node::Node(NodeType t, std::string n, std::string v)
    : type(t), name(std::move(n)), value(std::move(v)), node_id(g_next_node_id++) {}

// Explicit-id constructor (private; see Dom.hpp doc comment). Deliberately
// does NOT touch g_next_node_id -- callers (AttrNodeCache only, via
// friendship) supply an id from their own private id space.
Node::Node(NodeType t, std::string n, std::string v, int explicit_id)
    : type(t), name(std::move(n)), value(std::move(v)), node_id(explicit_id) {}

Node* Node::add_child(std::unique_ptr<Node> c) {
    c->parent = this;
    Node* raw = c.get();
    children.push_back(std::move(c));
    return raw;
}

void Node::add_attr(std::string n, std::string v) {
    attrs.push_back(Attribute{std::move(n), std::move(v)});
}

const std::string* Node::get_attr(const std::string& n) const {
    for (const auto& a : attrs) {
        if (a.name == n) return &a.value;
    }
    return nullptr;
}

std::string Node::text_content() const {
    if (type == NodeType::Text) return value;
    std::string out;
    for (const auto& c : children) collect_text(c.get(), out);
    return out;
}

// ── XML parser entry point ────────────────────────────────────────────

std::unique_ptr<Node> xml_parse(const std::string& text) {
    Cursor p{text, 0};
    g_next_node_id = 1;

    auto doc = std::make_unique<Node>(NodeType::Document, "#document", std::string());

    // Skip BOM, XML declaration, comments, whitespace
    while (true) {
        skip_ws(p);
        if (peek(p) == '\0') break;
        if (starts_with(p, "<?")) { skip_until(p, "?>"); continue; }
        if (starts_with(p, "<!--")) { skip_until(p, "-->"); continue; }
        if (starts_with(p, "<!DOCTYPE")) {
            // Skip DOCTYPE, handling internal subset [...]
            while (peek(p) != '\0' && peek(p) != '>' && peek(p) != '[') advance(p);
            if (peek(p) == '[') {
                advance(p); // [
                while (peek(p) != '\0' && peek(p) != ']') advance(p);
                if (peek(p) == ']') advance(p);
            }
            while (peek(p) != '\0' && peek(p) != '>') advance(p);
            if (peek(p) == '>') advance(p);
            continue;
        }
        if (peek(p) == '<') {
            auto root = parse_element(p);
            if (root) doc->add_child(std::move(root));
            break;
        }
        advance(p);
    }

    return doc;
}

} // namespace cpp_xalan
