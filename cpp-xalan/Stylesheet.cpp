// Stylesheet.cpp — faithful port of benchmarks/c-xalan/xsl_parser.c: parse
// an XSL DOM tree (built via Dom.hpp's xml_parse, reused as-is) into a
// Stylesheet of XslTemplates + XslInstruction trees.
//
// Idiomatic substitutions vs the C original (see Stylesheet.hpp's header
// comment for the type-level mapping):
//   - convert_dom_to_xsl / convert_children (XslNode linked list) ->
//     convert_dom_to_xsl / convert_children (InstrList of unique_ptr)
//   - extract_params (in-place XslNode splice) -> dynamic_cast<Param*>
//     scan + erase from the front of the InstrList, converting each
//     extracted Param into an XslTemplate::params (name, select) pair
//   - TmplIndex hash buckets -> unordered_map<string, vector<int>>
//     (semantically equivalent -- see Stylesheet.hpp)
//
// execute() bodies are NOT implemented here -- see the TEMP stubs block at
// the end of this file.
#include "Stylesheet.hpp"

#include <cctype>
#include <cstddef>

#include "Dom.hpp"
#include "Instructions.hpp"

namespace cpp_xalan {

namespace {

// ── small helpers ──────────────────────────────────────────────────────

bool starts_with(const std::string& s, const char* prefix) {
    std::size_t plen = std::string(prefix).size();
    if (s.size() < plen) return false;
    return s.compare(0, plen, prefix) == 0;
}

// Matches c-xalan's is_xsl(): true iff `name` is "xsl:<local>".
bool is_xsl(const std::string& name, const char* local) {
    if (!starts_with(name, "xsl:")) return false;
    return name.compare(4, std::string::npos, local) == 0;
}

// Matches c-xalan's `attr ? TRACKED_STRDUP(attr) : NULL` pattern: an absent
// attribute becomes "" (XslTemplate/instruction fields are plain
// std::string, not optional<string>, so "" is the house sentinel for
// "attribute not present" throughout this file).
std::string attr_or_empty(const Node* n, const char* attr) {
    const std::string* v = n->get_attr(attr);
    return v ? *v : std::string();
}

bool is_all_whitespace(const std::string& s) {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::unique_ptr<XslInstruction> convert_dom_to_xsl(const Node* dom);

InstrList convert_children(const Node* parent) {
    InstrList out;
    for (const auto& c : parent->children) {
        auto instr = convert_dom_to_xsl(c.get());
        if (instr) out.push_back(std::move(instr));
    }
    return out;
}

// Faithful port of convert_dom_to_xsl() in xsl_parser.c: dispatch on the
// DOM node's type/name and build the matching XslInstruction subclass.
std::unique_ptr<XslInstruction> convert_dom_to_xsl(const Node* dom) {
    if (!dom) return nullptr;

    if (dom->type == NodeType::Text) {
        if (dom->value.empty()) return nullptr;
        // Skip whitespace-only text nodes.
        if (is_all_whitespace(dom->value)) return nullptr;
        auto instr = std::make_unique<Text>();
        instr->literal = dom->value;
        instr->disable_output_escaping = false;
        return instr;
    }

    if (dom->type != NodeType::Element) return nullptr;

    const std::string& name = dom->name;

    if (is_xsl(name, "apply-templates")) {
        auto instr = std::make_unique<ApplyTemplates>();
        instr->select = attr_or_empty(dom, "select");
        instr->mode = attr_or_empty(dom, "mode");
        instr->with_params = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "value-of")) {
        auto instr = std::make_unique<ValueOf>();
        instr->select = attr_or_empty(dom, "select");
        return instr;
    }
    if (is_xsl(name, "text")) {
        const std::string* doe = dom->get_attr("disable-output-escaping");
        auto instr = std::make_unique<Text>();
        instr->literal = dom->text_content();
        instr->disable_output_escaping = (doe != nullptr && *doe == "yes");
        return instr;
    }
    if (is_xsl(name, "if")) {
        auto instr = std::make_unique<If>();
        instr->test = attr_or_empty(dom, "test");
        instr->body = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "choose")) {
        // xsl:when / xsl:otherwise are read structurally here (not via the
        // generic convert_dom_to_xsl dispatch): xsl_parser.c attaches them
        // as plain XSL_WHEN/XSL_OTHERWISE children of XSL_CHOOSE and
        // xsl_transform.c's choose handler reads them by type, so Choose
        // stores whens/otherwise directly instead of a generic InstrList.
        // Anything else found as a direct child of xsl:choose is not valid
        // XSLT and is silently ignored, matching the C (which would attach
        // it as a generic, never-inspected child of the XSL_CHOOSE node).
        auto instr = std::make_unique<Choose>();
        for (const auto& c : dom->children) {
            if (c->type != NodeType::Element) continue;
            if (is_xsl(c->name, "when")) {
                WhenBranch wb;
                wb.test = attr_or_empty(c.get(), "test");
                wb.body = convert_children(c.get());
                instr->whens.push_back(std::move(wb));
            } else if (is_xsl(c->name, "otherwise")) {
                instr->otherwise = convert_children(c.get());
            }
        }
        return instr;
    }
    if (is_xsl(name, "for-each")) {
        auto instr = std::make_unique<ForEach>();
        instr->select = attr_or_empty(dom, "select");
        instr->body = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "attribute")) {
        auto instr = std::make_unique<AttributeInstr>();
        instr->name = attr_or_empty(dom, "name");
        instr->select = attr_or_empty(dom, "select");
        instr->body = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "element")) {
        auto instr = std::make_unique<ElementInstr>();
        instr->name = attr_or_empty(dom, "name");
        instr->body = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "call-template")) {
        auto instr = std::make_unique<CallTemplate>();
        instr->name = attr_or_empty(dom, "name");
        instr->with_params = convert_children(dom);  // xsl:with-param children
        return instr;
    }
    if (is_xsl(name, "with-param")) {
        auto instr = std::make_unique<WithParam>();
        instr->name = attr_or_empty(dom, "name");
        instr->select = attr_or_empty(dom, "select");
        instr->body = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "param")) {
        auto instr = std::make_unique<Param>();
        instr->name = attr_or_empty(dom, "name");
        instr->select = attr_or_empty(dom, "select");
        instr->body = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "variable")) {
        auto instr = std::make_unique<Variable>();
        instr->name = attr_or_empty(dom, "name");
        instr->select = attr_or_empty(dom, "select");
        instr->body = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "copy")) {
        auto instr = std::make_unique<Copy>();
        instr->body = convert_children(dom);
        return instr;
    }
    if (is_xsl(name, "number")) {
        // xsl:number: name=format (default "1"), value=level (default
        // "single"), select=count -- matches xsl_node_create(XSL_NUMBER,
        // format ? format : "1", level ? level : "single", count).
        const std::string* level = dom->get_attr("level");
        const std::string* count = dom->get_attr("count");
        const std::string* format = dom->get_attr("format");
        auto instr = std::make_unique<Number>();
        instr->format = format ? *format : std::string("1");
        instr->level = level ? *level : std::string("single");
        instr->count = count ? *count : std::string();
        return instr;
    }
    if (is_xsl(name, "message")) {
        return nullptr;  // c-xalan skips messages
    }

    // Skip other xsl: instructions we don't handle.
    if (starts_with(name, "xsl:")) {
        return nullptr;
    }

    // Literal result element.
    auto instr = std::make_unique<LiteralElement>();
    instr->tag = name;
    // Copy non-xsl, non-xmlns attributes verbatim (as raw attribute-value-
    // template source text; evaluated at execute() time in Task 6).
    for (const auto& a : dom->attrs) {
        if (starts_with(a.name, "xsl:")) continue;
        if (starts_with(a.name, "xmlns")) continue;
        instr->attrs.emplace_back(a.name, a.value);
    }
    instr->body = convert_children(dom);
    return instr;
}

} // namespace

std::unique_ptr<Stylesheet> xsl_parse(const std::string& text) {
    std::unique_ptr<Node> doc = xml_parse(text);
    auto ss = std::make_unique<Stylesheet>();

    // Find the root xsl:transform or xsl:stylesheet element (doc's first
    // child). Matches: `DOMNode *root = doc->first_child; if (!root) return
    // ss;` -- xml_parse() here always returns a valid Document node (never
    // null), so only the "no root element" case needs handling.
    if (doc->children.empty()) return ss;
    const Node* root = doc->children.front().get();

    // Walk children looking for xsl:template.
    for (const auto& c : root->children) {
        if (c->type != NodeType::Element) continue;
        if (!is_xsl(c->name, "template")) continue;

        XslTemplate t;
        t.match = attr_or_empty(c.get(), "match");
        t.name = attr_or_empty(c.get(), "name");
        t.mode = attr_or_empty(c.get(), "mode");

        InstrList all_body = convert_children(c.get());

        // Extract leading, consecutive xsl:param instructions into
        // t.params, matching xsl_parser.c's extract_params(). Only (name,
        // select) survive the extraction -- any default-value body on the
        // Param instruction itself is dropped, matching the
        // vector<pair<string,string>> shape mandated for XslTemplate::params.
        std::size_t n_params = 0;
        while (n_params < all_body.size()) {
            const auto* p = dynamic_cast<const Param*>(all_body[n_params].get());
            if (!p) break;
            t.params.emplace_back(p->name, p->select);
            ++n_params;
        }
        if (n_params > 0) {
            all_body.erase(all_body.begin(),
                            all_body.begin() + static_cast<std::ptrdiff_t>(n_params));
        }
        t.body = std::move(all_body);

        ss->templates.push_back(std::move(t));
    }

    // Build template name index (declaration order) + wildcard_idxs,
    // matching xsl_parser.c's index-building loop exactly: match=="*" is
    // the only wildcard; match=="/" is skipped entirely (root templates are
    // matched separately in xsl_transform.c, not via this index); anything
    // else is split on top-level '|' (respecting quoted strings and ['[' ']']
    // predicate nesting), the trailing path component before any '[' is
    // taken as the element name, and that name is added to name_index.
    for (std::size_t i = 0; i < ss->templates.size(); ++i) {
        const std::string& match = ss->templates[i].match;
        if (match.empty()) continue;

        if (match == "*") {
            ss->wildcard_idxs.push_back(static_cast<int>(i));
            continue;
        }
        if (match == "/") continue;

        std::size_t p = 0;
        while (p < match.size()) {
            while (p < match.size() && std::isspace(static_cast<unsigned char>(match[p]))) ++p;

            // Find end of this alternative (next top-level '|').
            int depth = 0;
            char iq = '\0';
            std::size_t bar = std::string::npos;
            for (std::size_t q = p; q < match.size(); ++q) {
                char ch = match[q];
                if (iq != '\0') {
                    if (ch == iq) iq = '\0';
                    continue;
                }
                if (ch == '\'' || ch == '"') {
                    iq = ch;
                    continue;
                }
                if (ch == '[') ++depth;
                else if (ch == ']') --depth;
                if (depth == 0 && ch == '|') {
                    bar = q;
                    break;
                }
            }
            std::size_t len = (bar != std::string::npos) ? (bar - p) : (match.size() - p);
            while (len > 0 && std::isspace(static_cast<unsigned char>(match[p + len - 1]))) --len;

            // Extract the element name (last path component, before any '[').
            std::size_t name_start = p;
            std::size_t name_len = len;
            for (std::size_t k = 0; k < len; ++k) {
                if (match[p + k] == '/') {
                    name_start = p + k + 1;
                    name_len = len - k - 1;
                    break;
                }
            }
            for (std::size_t k = 0; k < name_len; ++k) {
                if (match[name_start + k] == '[') {
                    name_len = k;
                    break;
                }
            }

            if (name_len > 0 && name_len < 128) {
                ss->name_index[match.substr(name_start, name_len)].push_back(static_cast<int>(i));
            }

            p = (bar != std::string::npos) ? bar + 1 : p + len;
        }
    }

    return ss;
}

// ── TEMP stubs — real bodies land in Transform.cpp (Task 6) ────────────
// XslInstruction::execute() depends on XPath evaluation + template
// dispatch (TransformContext), neither of which exists yet. Each stub
// below is a deliberate, documented sequencing device so the Stylesheet
// module builds and tests independently of Task 6; every stub is a no-op.
// Task 6 Step 1 deletes this entire block and supplies the real
// definitions in Transform.cpp.
void ValueOf::execute(TransformContext&, std::string&) const {}
void ApplyTemplates::execute(TransformContext&, std::string&) const {}
void ForEach::execute(TransformContext&, std::string&) const {}
void If::execute(TransformContext&, std::string&) const {}
void Choose::execute(TransformContext&, std::string&) const {}
void Text::execute(TransformContext&, std::string&) const {}
void AttributeInstr::execute(TransformContext&, std::string&) const {}
void ElementInstr::execute(TransformContext&, std::string&) const {}
void WithParam::execute(TransformContext&, std::string&) const {}
void CallTemplate::execute(TransformContext&, std::string&) const {}
void Param::execute(TransformContext&, std::string&) const {}
void Variable::execute(TransformContext&, std::string&) const {}
void Copy::execute(TransformContext&, std::string&) const {}
void Number::execute(TransformContext&, std::string&) const {}
void Message::execute(TransformContext&, std::string&) const {}
void LiteralElement::execute(TransformContext&, std::string&) const {}

} // namespace cpp_xalan
