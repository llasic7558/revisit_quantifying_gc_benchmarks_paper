// Transform.cpp — faithful port of benchmarks/c-xalan/xsl_transform.c: the
// template matcher and every XslInstruction::execute() body.
//
// This is a FUSED transform+serialize design (see Transform.hpp): c-xalan
// builds an in-memory output DOMNode tree and serializes it in a separate
// pass (xml_serialize.c); this port never materializes that tree, instead
// appending directly to a `std::string& out` accumulator, applying
// xml_serialize.c's escaping/void-element/empty-element conventions inline
// (append_escaped_text/append_escaped_attr/is_void_element_name below are a
// deliberate, faithful duplication of the equivalent private helpers in
// Serialize.cpp -- Serialize.hpp only exports the whole-tree entry point,
// and this module never builds a real output tree to hand it).
//
// Deliberately preserved c-xalan quirks (ported bug-for-bug, NOT "fixed"):
//  * apply_templates() always invokes a matched template's params/body with
//    context_position=1, context_size=1 -- regardless of which of the three
//    branches (select==".", explicit select, default-children) found the
//    match. position()/last() inside a template reached via apply-templates
//    therefore never reflects the node's real position in a selected list;
//    only xsl:for-each computes real position()/last().
//  * apply_templates()'s built-in-template recursive fallback (an unmatched
//    element child with select="."  or no select) always calls itself with
//    mode=NULL/default, discarding the currently-requested mode.
//  * apply_templates()'s explicit-select branch does NOT increment
//    nodes_visited (only the select=="." and default-children branches do),
//    and its one-level "no template matched" fallback only copies
//    unmatched TEXT children -- unmatched ELEMENT children are silently
//    dropped (no further recursion), unlike the other two branches.
//  * xsl:attribute's value (select or body) is only ever computed if the
//    enclosing output target is an element (or an RTF <tmp> element, which
//    counts) -- exactly matching c-xalan's `output->type == NODE_ELEMENT`
//    guard, INCLUDING the side effects (e.g. nested apply-templates
//    updating the workload counters) of computing a value that is then
//    discarded once outside any real element (e.g. directly inside a "/"
//    template body with no enclosing literal/computed element).
//  * xsl:attribute always APPENDS a new attribute, even if one of the same
//    name already exists on the same element (no dedup/replace, despite the
//    C source's stale "Add or replace attribute" comment).
//  * AVT ({expr}) evaluation in literal-element attributes, and the
//    `select` expression that DRIVES apply-templates'/for-each's node
//    selection, always evaluate with context_position=1, context_size=1 --
//    never the caller's real position/size.
//  * xsl:element and xsl:copy (of an element) execute their body with
//    context_position=1, context_size=1; a literal result element PRESERVES
//    the caller's position/size for its body.
//  * xsl:call-template preserves the caller's context node AND
//    position/size unchanged for both with-param evaluation and the
//    callee's params/body -- only the variable scope changes.
//  * Template match-pattern predicates (e.g. `item[@type='x']`) evaluate
//    with a completely fresh XPathContext: ids=nullptr, vars=nullptr (no
//    id()/variable support in match patterns), context_position/size from
//    sibling_position (position among same-named element siblings).
//  * xsl:number's number-format token/separator parser silently drops any
//    separator token 16 characters or longer (becomes ""), and caps at 32
//    format tokens / ancestors -- ported as-is, including the latent
//    (never-exercised-by-real-format-strings) infinite loop c-xalan itself
//    has if a 33rd-or-later alnum format character is reached with the
//    32-token cap already full (neither branch of that inner loop can
//    advance the scan position in that case; irrelevant for realistic
//    formats like "1." or "A.1 ").
#include "Transform.hpp"

#include "Instructions.hpp"

#include <cctype>
#include <cstddef>
#include <utility>

namespace cpp_xalan {

namespace {

// ── Escaping / element-serialization helpers ────────────────────────────
// Faithful duplicates of the private helpers in Serialize.cpp (themselves a
// faithful port of xml_serialize.c) -- see this file's header comment for
// why they are duplicated rather than shared.

bool equal_ignore_case(const std::string& a, const char* b) {
    std::size_t i = 0;
    for (; i < a.size() && b[i] != '\0'; ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return i == a.size() && b[i] == '\0';
}

bool is_void_element_name(const std::string& name) {
    static const char* voids[] = {
        "area", "base", "br", "col", "embed", "hr", "img", "input",
        "link", "meta", "param", "source", "track", "wbr", nullptr
    };
    for (int i = 0; voids[i]; ++i)
        if (equal_ignore_case(name, voids[i])) return true;
    return false;
}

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

std::size_t try_html_entity(const std::string& text, std::size_t i, std::string& out) {
    unsigned char c0 = static_cast<unsigned char>(text[i]);
    if (c0 < 0x80) return 0;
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

void append_escaped_text(std::string& out, const std::string& text) {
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

void append_escaped_attr(std::string& out, const std::string& val) {
    for (char c : val) {
        if (c == '"')      out += "&quot;";
        else if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else                out += c;
    }
}

// Emit "<tag attrs>content</tag>" (or the void/empty-element forms),
// matching serialize_node's NODE_ELEMENT case exactly.
void append_element(std::string& out, const std::string& tag,
                     const std::vector<Attribute>& attrs, const std::string& content) {
    out += '<';
    out += tag;
    for (const Attribute& a : attrs) {
        out += ' ';
        out += a.name;
        out += "=\"";
        append_escaped_attr(out, a.value);
        out += '"';
    }
    if (is_void_element_name(tag)) {
        out += '>';
    } else if (content.empty()) {
        out += "></";
        out += tag;
        out += '>';
    } else {
        out += '>';
        out += content;
        out += "</";
        out += tag;
        out += '>';
    }
}

// Appends `text` to `out` either raw (inside an RTF extraction, matching
// dom_text_content's unescaped concatenation) or escaped (matching a plain
// NODE_TEXT node reaching xml_serialize's serialize_text_content).
void append_text_maybe_escaped(const TransformContext& tc, std::string& out,
                                const std::string& text) {
    if (tc.rtf_mode) out += text;
    else append_escaped_text(out, text);
}

// ── xsl:attribute-value-template (AVT) evaluation ───────────────────────
// Matches avt_evaluate() in xsl_transform.c: '{' ... '}' segments are
// evaluated as XPath string expressions (always with position()=1,
// last()=1); '{{' / '}}' are literal-brace escapes.
std::string avt_evaluate(const std::string& avt, TransformContext& tc) {
    if (avt.find('{') == std::string::npos) return avt; // fast path

    std::string result;
    std::size_t p = 0;
    while (p < avt.size()) {
        char c = avt[p];
        if (c == '{') {
            if (p + 1 < avt.size() && avt[p + 1] == '{') { result += '{'; p += 2; continue; }
            ++p;
            std::size_t expr_start = p;
            int depth = 1;
            while (p < avt.size() && depth > 0) {
                if (avt[p] == '{') ++depth;
                else if (avt[p] == '}') --depth;
                if (depth > 0) ++p;
            }
            std::string expr = avt.substr(expr_start, p - expr_start);
            if (p < avt.size() && avt[p] == '}') ++p;

            XPathContext xc = tc.xctx; // inherit context_node/ids/vars/attr_cache
            xc.context_position = 1;
            xc.context_size = 1;
            result += xpath_eval_string(expr, xc);
        } else if (c == '}' && p + 1 < avt.size() && avt[p + 1] == '}') {
            result += '}';
            p += 2;
        } else {
            result += c;
            ++p;
        }
    }
    return result;
}

// ── Instantiation-state threading ───────────────────────────────────────
// Save/restore the "current context node/position/size/vars" fields on
// tc.xctx (plus tc.vars, the mutable alias of tc.xctx.vars). Every call
// site below sets exactly the values c-xalan's exec_instructions() /
// apply_templates() would pass as explicit parameters at that call site,
// then restores the caller's values afterward.
struct SavedState {
    Node* node;
    int pos;
    int size;
    const VarScope* xvars;
    VarScope* vars;
};

SavedState save_state(const TransformContext& tc) {
    return {tc.xctx.context_node, tc.xctx.context_position, tc.xctx.context_size,
            tc.xctx.vars, tc.vars};
}

void restore_state(TransformContext& tc, const SavedState& s) {
    tc.xctx.context_node = s.node;
    tc.xctx.context_position = s.pos;
    tc.xctx.context_size = s.size;
    tc.xctx.vars = s.xvars;
    tc.vars = s.vars;
}

void set_state(TransformContext& tc, Node* node, int pos, int size, VarScope* vars) {
    tc.xctx.context_node = node;
    tc.xctx.context_position = pos;
    tc.xctx.context_size = size;
    tc.xctx.vars = vars;
    tc.vars = vars;
}

// Execute `list` with (node, pos, size, vars) installed as the current
// state, restoring the caller's state afterward. Mirrors c-xalan's
// exec_instructions(list, node, ss, output, ids, vars, pos, size) call
// pattern (the `output` target is always `out`/`tc.out_attrs`, threaded
// separately -- see execute_element_body / run_rtf below).
void exec_list_at(const InstrList& list, TransformContext& tc, std::string& out,
                   Node* node, int pos, int size, VarScope* vars) {
    SavedState saved = save_state(tc);
    set_state(tc, node, pos, size, vars);
    for (const auto& instr : list) instr->execute(tc, out);
    restore_state(tc, saved);
}

// ── Result-tree-fragment (RTF) text extraction ──────────────────────────
// Matches c-xalan's pattern of executing a body into a temporary <tmp>
// DOMNode then calling dom_text_content(tmp): context node/position/size/
// vars are UNCHANGED from the caller (only the output target and escaping
// mode change). `out_attrs` still points at a real (fresh, discarded)
// attrs vector rather than nullptr, since <tmp> is itself a NODE_ELEMENT --
// so a nested xsl:attribute still gets evaluated (and any side effects,
// e.g. nested apply-templates updating the workload counters, still
// happen), its result is just never read back out.
std::string run_rtf(const InstrList& body, TransformContext& tc) {
    bool saved_rtf = tc.rtf_mode;
    std::vector<Attribute>* saved_attrs = tc.out_attrs;
    std::vector<Attribute> throwaway;

    tc.rtf_mode = true;
    tc.out_attrs = &throwaway;

    std::string buf;
    for (const auto& instr : body) instr->execute(tc, buf);

    tc.rtf_mode = saved_rtf;
    tc.out_attrs = saved_attrs;
    return buf;
}

// Execute `body` to build one element's content, with `attrs` as the
// element's (possibly pre-seeded, e.g. from LiteralElement's static AVT
// attributes) attribute sink for any nested xsl:attribute instructions,
// then emit "<tag attrs>content</tag>". Context node and variable scope are
// unchanged (matches c-xalan: xsl:element/xsl:literal/xsl:copy never push a
// new VarScope or change the context node for their body); `pos`/`size`
// are the caller-specified context_position/context_size to install for
// the body (1,1 for xsl:element and xsl:copy; the caller's own for a
// literal result element -- see call sites).
void execute_element_body(TransformContext& tc, std::string& out, const std::string& tag,
                           std::vector<Attribute> attrs, const InstrList& body,
                           int pos, int size) {
    std::vector<Attribute>* saved_attrs = tc.out_attrs;
    int saved_pos = tc.xctx.context_position;
    int saved_size = tc.xctx.context_size;

    tc.out_attrs = &attrs;
    tc.xctx.context_position = pos;
    tc.xctx.context_size = size;

    std::string content;
    for (const auto& instr : body) instr->execute(tc, content);

    tc.xctx.context_position = saved_pos;
    tc.xctx.context_size = saved_size;
    tc.out_attrs = saved_attrs;

    append_element(out, tag, attrs, content);
}

// Evaluate a `select` nodeset expression the way apply_templates()'s
// select-branch and xsl:for-each's select do: via the static `xpath_select`
// helper, which ALWAYS uses context_position=1, context_size=1 (never the
// caller's real position/size), ctx/ids/vars as given.
NodeSet xpath_select_nodes(const std::string& expr, const TransformContext& tc,
                            Node* ctx, const VarScope* vars) {
    if (expr.empty() || !ctx) return {};
    XPathContext xc = tc.xctx;
    xc.context_node = ctx;
    xc.context_position = 1;
    xc.context_size = 1;
    xc.vars = vars;
    return xpath_eval_nodeset(expr, xc);
}

// ── Template matching ────────────────────────────────────────────────────

bool mode_matches(const std::string& tmpl_mode, const std::string& req_mode) {
    // "" is this port's house convention for "no mode" (matching c-xalan's
    // NULL) on both sides, so plain string equality already implements
    // mode_matches()'s "both NULL -> match; one NULL -> no match; else
    // strcmp" semantics.
    return tmpl_mode == req_mode;
}

// Position of `node` among same-named element siblings (1-based), plus the
// total count of such siblings. Matches sibling_position() in
// xsl_transform.c.
int sibling_position(const Node* node, int& out_size) {
    int pos = 0, total = 0;
    if (!node->parent) { out_size = 1; return 1; }
    for (const auto& s : node->parent->children) {
        if (s->type == NodeType::Element && !s->name.empty() && !node->name.empty() &&
            s->name == node->name) {
            ++total;
            if (s.get() == node) pos = total;
        }
    }
    out_size = total;
    return pos;
}

// Try to match a single match-pattern token (name, optionally with a
// "[predicate]") against `node`. Matches match_token() in xsl_transform.c,
// INCLUDING its fresh, ids=nullptr/vars=nullptr XPathContext for predicate
// evaluation (no id()/variable support in match patterns).
bool match_token(const std::string& token, const Node* node) {
    std::size_t name_end = token.size();
    {
        int depth = 0;
        char in_quote = '\0';
        for (std::size_t k = 0; k < token.size(); ++k) {
            char ch = token[k];
            if (in_quote != '\0') { if (ch == in_quote) in_quote = '\0'; continue; }
            if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
            if (ch == '[' && depth == 0) { name_end = k; break; }
            if (ch == '[') ++depth;
            else if (ch == ']') --depth;
        }
    }

    if (node->name.size() != name_end || node->name.compare(0, name_end, token, 0, name_end) != 0)
        return false;

    if (name_end == token.size()) return true; // no predicate

    if (name_end + 1 >= token.size()) return true; // malformed "name[" -- matches C's pred_len<=0 fallthrough
    std::size_t pred_len = token.size() - name_end - 2; // skip '[' and ']'
    if (static_cast<std::ptrdiff_t>(pred_len) <= 0) return true;
    std::string pred = token.substr(name_end + 1, pred_len);

    int ctx_size = 0;
    int ctx_pos = sibling_position(node, ctx_size);

    XPathContext xctx; // fresh: ids=nullptr, vars=nullptr, matches c-xalan exactly
    xctx.context_node = const_cast<Node*>(node);
    xctx.context_position = ctx_pos;
    xctx.context_size = ctx_size;
    return xpath_eval_boolean(pred, xctx);
}

// Try to match template `idx` against `node` in mode `mode`. On success,
// increments `templates_matched` and returns the template -- matches
// try_template() in xsl_transform.c exactly, including the dead "/"
// branch (unreachable via find_template's actual call sites, since "/"
// templates are excluded from the name index / wildcard list at parse
// time, but ported as-is for fidelity).
const XslTemplate* try_template(const Stylesheet& ss, int idx, const Node* node,
                                 const std::string& mode, long& templates_matched) {
    const XslTemplate& t = ss.templates[static_cast<std::size_t>(idx)];
    const std::string& match = t.match;
    if (match.empty()) return nullptr;
    if (!mode_matches(t.mode, mode)) return nullptr;

    if (match == "/" && node->parent && node->parent->type == NodeType::Document) {
        ++templates_matched;
        return &t;
    }

    if (match == "*") {
        ++templates_matched;
        return &t;
    }

    {
        std::size_t slash = match.find('/');
        if (slash != std::string::npos && match.find('[') == std::string::npos &&
            node->parent && node->parent->type == NodeType::Element) {
            std::size_t plen = slash;
            std::string child = match.substr(slash + 1);
            if (node->parent->name.size() == plen &&
                node->parent->name.compare(0, plen, match, 0, plen) == 0 &&
                node->name == child) {
                ++templates_matched;
                return &t;
            }
        }
    }

    {
        std::size_t p = 0;
        while (p < match.size()) {
            int depth = 0;
            char iq = '\0';
            std::size_t bar = std::string::npos;
            for (std::size_t q = p; q < match.size(); ++q) {
                char ch = match[q];
                if (iq != '\0') { if (ch == iq) iq = '\0'; continue; }
                if (ch == '\'' || ch == '"') { iq = ch; continue; }
                if (ch == '[') ++depth;
                else if (ch == ']') --depth;
                if (depth == 0 && ch == '|') { bar = q; break; }
            }
            std::size_t len = (bar != std::string::npos) ? (bar - p) : (match.size() - p);
            std::size_t start = p, l = len;
            while (l > 0 && std::isspace(static_cast<unsigned char>(match[start]))) { ++start; --l; }
            while (l > 0 && std::isspace(static_cast<unsigned char>(match[start + l - 1]))) --l;

            if (l > 0 && match_token(match.substr(start, l), node)) {
                ++templates_matched;
                return &t;
            }
            p = (bar != std::string::npos) ? bar + 1 : p + len;
        }
    }
    return nullptr;
}

// Find the best-matching template for `node` in mode `mode`. Matches
// find_template() in xsl_transform.c: name-indexed candidates are tried
// from HIGHEST declared index to lowest (c-xalan's hash bucket prepends
// each new entry at the head, so a bucket walk visits the most-recently-
// declared template first -- since ss.name_index[name] here is built in
// ascending declaration order via push_back, this port walks it in
// REVERSE to reproduce the same visitation order, and hence the same
// templates_matched counting), then wildcard templates in forward
// (ascending declaration) order, then -- only for a node that is a child
// of the document -- "/" templates from the highest declared index down.
const XslTemplate* find_template(const Stylesheet& ss, const Node* node,
                                  const std::string& mode, long& templates_matched) {
    if (!node || node->type != NodeType::Element || node->name.empty()) return nullptr;

    const XslTemplate* best = nullptr;
    int best_idx = -1;

    auto it = ss.name_index.find(node->name);
    if (it != ss.name_index.end()) {
        const std::vector<int>& idxs = it->second; // ascending declaration order
        for (auto rit = idxs.rbegin(); rit != idxs.rend(); ++rit) {
            int idx = *rit;
            if (idx <= best_idx) continue;
            const XslTemplate* t = try_template(ss, idx, node, mode, templates_matched);
            if (t) { best = t; best_idx = idx; }
        }
    }

    for (int idx : ss.wildcard_idxs) {
        if (idx <= best_idx) continue;
        const XslTemplate* t = try_template(ss, idx, node, mode, templates_matched);
        if (t) { best = t; best_idx = idx; }
    }

    if (node->parent && node->parent->type == NodeType::Document) {
        for (int i = static_cast<int>(ss.templates.size()) - 1; i > best_idx; --i) {
            const XslTemplate& cand = ss.templates[static_cast<std::size_t>(i)];
            if (cand.match == "/" && mode_matches(cand.mode, mode)) {
                ++templates_matched;
                return &cand;
            }
        }
    }

    return best;
}

const XslTemplate* find_named_template(const Stylesheet& ss, const std::string& name) {
    if (name.empty()) return nullptr;
    for (const auto& t : ss.templates)
        if (t.name == name) return &t;
    return nullptr;
}

// Bind a template's leading xsl:param defaults (t.params: (name, select)
// pairs -- any RTF/body default was already dropped by xsl_parse(), see
// Stylesheet.cpp) into `scope`, but only for names not already bound
// anywhere in `scope`'s parent chain (matches var_scope_get_string's
// walk-up-the-chain semantics: an xsl:with-param binding placed directly
// in `scope` by the caller, or any enclosing xsl:variable, shadows the
// default). Matches the XSL_PARAM case in exec_instructions() as invoked
// for a template's own leading params.
void bind_template_params(const XslTemplate& t, const TransformContext& tc, VarScope& scope,
                           Node* ctx, int pos, int size) {
    for (const auto& kv : t.params) {
        const std::string& name = kv.first;
        const std::string& select = kv.second;
        if (scope.get_string(name).has_value()) continue;
        std::string val;
        if (!select.empty()) {
            XPathContext xc = tc.xctx;
            xc.context_node = ctx;
            xc.context_position = pos;
            xc.context_size = size;
            xc.vars = &scope;
            val = xpath_eval_string(select, xc);
        }
        scope.set(name, val);
    }
}

// ── apply-templates / built-in default templates ────────────────────────

thread_local int g_apply_depth = 0; // matches c-xalan's `static __thread int apply_depth`
constexpr int kMaxApplyDepth = 50;  // matches MAX_APPLY_DEPTH

void apply_templates(Node* ctx, TransformContext& tc, const std::string& select,
                      const std::string& mode, std::string& out) {
    if (g_apply_depth >= kMaxApplyDepth) return;
    ++g_apply_depth;

    auto exec_matched = [&](Node* node, const XslTemplate& t) {
        VarScope tmpl_scope(tc.vars);
        bind_template_params(t, tc, tmpl_scope, node, 1, 1);
        exec_list_at(t.body, tc, out, node, 1, 1, &tmpl_scope);
    };

    if (select.empty() || select == ".") {
        // select="." and the "no select" default both iterate ctx's
        // children identically in xsl_transform.c -- see this file's
        // header comment.
        for (const auto& cptr : ctx->children) {
            Node* c = cptr.get();
            ++*tc.nodes_visited;
            const XslTemplate* t = find_template(*tc.ss, c, mode, *tc.templates_matched);
            if (t) {
                exec_matched(c, *t);
            } else if (c->type == NodeType::Text) {
                append_text_maybe_escaped(tc, out, c->value);
            } else if (c->type == NodeType::Element) {
                apply_templates(c, tc, "", "", out); // built-in recursion: mode always resets
            }
        }
    } else {
        NodeSet nodes = xpath_select_nodes(select, tc, ctx, tc.vars);
        for (Node* n : nodes) {
            const XslTemplate* t = find_template(*tc.ss, n, mode, *tc.templates_matched);
            if (t) {
                exec_matched(n, *t);
            } else {
                // One level of "no match" fallback: copy unmatched TEXT
                // children only; unmatched ELEMENT children are dropped
                // (no recursion here), matching xsl_transform.c exactly.
                for (const auto& ccptr : n->children) {
                    Node* cc = ccptr.get();
                    const XslTemplate* ct = find_template(*tc.ss, cc, "", *tc.templates_matched);
                    if (ct) {
                        exec_matched(cc, *ct);
                    } else if (cc->type == NodeType::Text) {
                        append_text_maybe_escaped(tc, out, cc->value);
                    }
                }
            }
        }
    }

    --g_apply_depth;
}

// ── xsl:number helpers ───────────────────────────────────────────────────

bool name_matches_count(const std::string& ename, const std::string& count_pat,
                         const std::string& ctx_name) {
    if (count_pat.empty())
        return !ctx_name.empty() && !ename.empty() && ename == ctx_name;

    std::size_t p = 0;
    while (p < count_pat.size()) {
        std::size_t end = count_pat.find('|', p);
        std::size_t len = (end == std::string::npos) ? count_pat.size() - p : end - p;
        std::size_t start = p, l = len;
        while (l > 0 && count_pat[start] == ' ') { ++start; --l; }
        while (l > 0 && count_pat[start + l - 1] == ' ') --l;
        if (l > 0 && ename.size() == l && ename.compare(0, l, count_pat, start, l) == 0)
            return true;
        p = (end == std::string::npos) ? count_pat.size() : end + 1;
    }
    return false;
}

void format_number(int num, char fmt_char, std::string& sb) {
    if (fmt_char == 'A' || fmt_char == 'a') {
        std::string alpha;
        int n = num;
        while (n > 0) {
            int rem = (n - 1) % 26;
            alpha += static_cast<char>(fmt_char + rem);
            n = (n - 1) / 26;
        }
        if (alpha.empty()) {
            sb += fmt_char;
        } else {
            for (auto rit = alpha.rbegin(); rit != alpha.rend(); ++rit) sb += *rit;
        }
    } else {
        sb += std::to_string(num);
    }
}

// Matches xsl_number_format() in xsl_transform.c: parses `format` into
// alnum "tokens" (capped at 32) and the separators between/around them
// (any separator run 16+ chars long is silently dropped to "", matching
// the C's fixed `char sep_bufs[33][16]` truncation), then emits one
// formatted number per entry of `positions`, joined by the inter-number
// separator (or '.' if none was captured) and followed by the trailing
// separator after the last number.
void xsl_number_format(const std::string& format_in, const std::vector<int>& positions,
                        std::string& out) {
    std::string format = format_in.empty() ? "1" : format_in;

    std::vector<char> tokens;
    std::vector<std::string> seps; // seps[0] = prefix; seps[i+1] = separator after token i

    std::size_t p = 0;
    std::size_t prefix_start = p;
    while (p < format.size() && !std::isalnum(static_cast<unsigned char>(format[p]))) ++p;
    std::size_t prefix_len = p - prefix_start;
    seps.push_back(prefix_len < 16 ? format.substr(prefix_start, prefix_len) : std::string());

    while (p < format.size()) {
        if (std::isalnum(static_cast<unsigned char>(format[p])) && tokens.size() < 32) {
            tokens.push_back(format[p]);
            ++p;
        }
        std::size_t sep_start = p;
        while (p < format.size() && !std::isalnum(static_cast<unsigned char>(format[p]))) ++p;
        std::size_t slen = p - sep_start;
        if (seps.size() < 33) {
            seps.push_back((slen > 0 && slen < 16) ? format.substr(sep_start, slen) : std::string());
        }
    }

    if (tokens.empty()) tokens.push_back('1');

    out += seps[0];

    int num_positions = static_cast<int>(positions.size());
    for (int i = 0; i < num_positions; ++i) {
        int tok_i = (i < static_cast<int>(tokens.size())) ? i : static_cast<int>(tokens.size()) - 1;
        format_number(positions[static_cast<std::size_t>(i)], tokens[static_cast<std::size_t>(tok_i)], out);

        std::size_t sep_idx = static_cast<std::size_t>(tok_i) + 1;
        if (i < num_positions - 1) {
            if (sep_idx < seps.size() && !seps[sep_idx].empty()) out += seps[sep_idx];
            else out += '.';
        } else {
            std::size_t suffix_idx = seps.size() - 1;
            if (suffix_idx > 0 && !seps[suffix_idx].empty()) out += seps[suffix_idx];
        }
    }
}

// Walk the tree in document order, counting matching elements strictly
// before `target`; sets `found` and returns count+1 once `target` itself
// is reached. Matches count_any_before() in xsl_transform.c.
int count_any_before(const Node* root, const Node* target, const std::string& count_pat,
                      const std::string& ctx_name, bool& found) {
    int count_n = 0;
    for (const auto& cptr : root->children) {
        Node* c = cptr.get();
        if (c == target) { found = true; return count_n + 1; }
        if (c->type == NodeType::Element && name_matches_count(c->name, count_pat, ctx_name))
            ++count_n;
        int sub = count_any_before(c, target, count_pat, ctx_name, found);
        if (found) return count_n + sub;
    }
    return count_n;
}

} // namespace

// ── XslInstruction::execute() bodies ─────────────────────────────────────

void ValueOf::execute(TransformContext& tc, std::string& out) const {
    std::string val;
    if (select.empty()) {
        // Matches xpath_string_value_ex()'s `if (!expr) return
        // dom_text_content(ctx);` fallback.
        val = tc.xctx.context_node ? tc.xctx.context_node->text_content() : std::string();
    } else {
        val = xpath_eval_string(select, tc.xctx);
    }
    if (!val.empty()) append_text_maybe_escaped(tc, out, val);
}

void ApplyTemplates::execute(TransformContext& tc, std::string& out) const {
    // with_params is deliberately unused: c-xalan's XSL_APPLY_TEMPLATES
    // case never inspects n->children (only XSL_CALL_TEMPLATE processes
    // with-param children) -- see this file's header comment.
    apply_templates(tc.xctx.context_node, tc, select, mode, out);
}

void ForEach::execute(TransformContext& tc, std::string& out) const {
    if (select.empty()) return; // matches xpath_select's `if (!expr) return NULL`
    NodeSet nodes = xpath_select_nodes(select, tc, tc.xctx.context_node, tc.xctx.vars);
    int count = static_cast<int>(nodes.size());
    for (int i = 0; i < count; ++i) {
        exec_list_at(body, tc, out, nodes[static_cast<std::size_t>(i)], i + 1, count, tc.vars);
    }
}

void If::execute(TransformContext& tc, std::string& out) const {
    if (!test.empty() && xpath_eval_boolean(test, tc.xctx)) {
        for (const auto& instr : body) instr->execute(tc, out);
    }
}

void Choose::execute(TransformContext& tc, std::string& out) const {
    for (const auto& wb : whens) {
        if (!wb.test.empty() && xpath_eval_boolean(wb.test, tc.xctx)) {
            for (const auto& instr : wb.body) instr->execute(tc, out);
            return;
        }
    }
    for (const auto& instr : otherwise) instr->execute(tc, out);
}

void Text::execute(TransformContext& tc, std::string& out) const {
    if (literal.empty()) return;
    if (tc.rtf_mode || disable_output_escaping) out += literal;
    else append_escaped_text(out, literal);
}

void AttributeInstr::execute(TransformContext& tc, std::string& /*out*/) const {
    if (name.empty() || tc.out_attrs == nullptr) return; // matches `n->name && output->type==NODE_ELEMENT`
    std::string val;
    if (!select.empty()) {
        val = xpath_eval_string(select, tc.xctx);
    } else if (!body.empty()) {
        val = run_rtf(body, tc);
    }
    tc.out_attrs->push_back(Attribute{name, val});
}

void ElementInstr::execute(TransformContext& tc, std::string& out) const {
    std::string tag = name.empty() ? "span" : name; // matches `n->name ? n->name : "span"`
    execute_element_body(tc, out, tag, std::vector<Attribute>(), body, 1, 1);
}

void WithParam::execute(TransformContext&, std::string&) const {
    // Handled by CallTemplate::execute; skip here (matches the
    // XSL_WITH_PARAM case in exec_instructions()).
}

void CallTemplate::execute(TransformContext& tc, std::string& out) const {
    const XslTemplate* t = find_named_template(*tc.ss, name);
    if (!t) return;

    VarScope call_scope(tc.vars);

    for (const auto& wp_instr : with_params) {
        const auto* wp = dynamic_cast<const WithParam*>(wp_instr.get());
        if (!wp || wp->name.empty()) continue;
        if (!wp->select.empty()) {
            NodeSet ns = xpath_eval_nodeset(wp->select, tc.xctx);
            if (!ns.empty()) {
                call_scope.set_node(wp->name, ns.front());
            } else {
                call_scope.set(wp->name, xpath_eval_string(wp->select, tc.xctx));
            }
        } else if (!wp->body.empty()) {
            call_scope.set(wp->name, run_rtf(wp->body, tc));
        }
        // else: neither select nor body -> leave unbound, matches c-xalan.
    }

    if (!t->params.empty()) {
        bind_template_params(*t, tc, call_scope, tc.xctx.context_node,
                              tc.xctx.context_position, tc.xctx.context_size);
    }

    exec_list_at(t->body, tc, out, tc.xctx.context_node, tc.xctx.context_position,
                 tc.xctx.context_size, &call_scope);
}

void Param::execute(TransformContext& tc, std::string& /*out*/) const {
    if (name.empty() || tc.vars->get_string(name).has_value()) return;
    std::string val;
    if (!select.empty()) {
        val = xpath_eval_string(select, tc.xctx);
    } else if (!body.empty()) {
        val = run_rtf(body, tc);
    }
    tc.vars->set(name, val);
}

void Variable::execute(TransformContext& tc, std::string& /*out*/) const {
    if (name.empty()) return;
    std::string val;
    if (!select.empty()) {
        val = xpath_eval_string(select, tc.xctx);
    } else if (!body.empty()) {
        val = run_rtf(body, tc);
    }
    tc.vars->set(name, val);
}

void Copy::execute(TransformContext& tc, std::string& out) const {
    Node* ctx = tc.xctx.context_node;
    if (!ctx) return;
    if (ctx->type == NodeType::Element) {
        execute_element_body(tc, out, ctx->name, std::vector<Attribute>(), body, 1, 1);
    } else if (ctx->type == NodeType::Text) {
        append_text_maybe_escaped(tc, out, ctx->value);
    } else if (ctx->type == NodeType::Attribute) {
        if (tc.out_attrs) tc.out_attrs->push_back(Attribute{ctx->name, ctx->value});
    }
}

void Number::execute(TransformContext& tc, std::string& out) const {
    Node* ctx = tc.xctx.context_node;
    if (!ctx) return;

    std::string result;

    if (level == "any") {
        const Node* root = ctx;
        while (root->parent) root = root->parent;
        bool found = false;
        int pos = count_any_before(root, ctx, count, ctx->name, found);
        if (!found) pos = 1;
        xsl_number_format(format, {pos}, result);
    } else if (level == "multiple") {
        std::vector<Node*> ancestors;
        for (Node* an = ctx; an && an->type == NodeType::Element && ancestors.size() < 32; an = an->parent) {
            if (name_matches_count(an->name, count, ctx->name)) ancestors.push_back(an);
        }
        std::vector<int> positions;
        for (auto rit = ancestors.rbegin(); rit != ancestors.rend(); ++rit) {
            Node* anc = *rit;
            int pos = 1;
            if (anc->parent) {
                for (const auto& sptr : anc->parent->children) {
                    Node* s = sptr.get();
                    if (s == anc) break;
                    if (s->type == NodeType::Element && name_matches_count(s->name, count, ctx->name)) ++pos;
                }
            }
            positions.push_back(pos);
        }
        xsl_number_format(format, positions, result);
    } else { // "single" (default)
        int pos = 1;
        if (ctx->parent) {
            for (const auto& sptr : ctx->parent->children) {
                Node* s = sptr.get();
                if (s == ctx) break;
                if (s->type == NodeType::Element) {
                    bool matches = count.empty() ? (!ctx->name.empty() && s->name == ctx->name)
                                                  : name_matches_count(s->name, count, ctx->name);
                    if (matches) ++pos;
                }
            }
        }
        xsl_number_format(format, {pos}, result);
    }

    append_text_maybe_escaped(tc, out, result);
}

void Message::execute(TransformContext&, std::string&) const {
    // c-xalan's xsl_parser.c skips xsl:message entirely (never
    // instantiates a Message instruction); no XSL_MESSAGE case exists in
    // exec_instructions() either, so this is unreachable in practice and a
    // faithful no-op if it is.
}

void LiteralElement::execute(TransformContext& tc, std::string& out) const {
    std::vector<Attribute> resolved_attrs;
    resolved_attrs.reserve(attrs.size());
    for (const auto& kv : attrs) {
        resolved_attrs.push_back(Attribute{kv.first, avt_evaluate(kv.second, tc)});
    }
    // Preserves the caller's context_position/context_size for the body
    // (unlike xsl:element/xsl:copy, which reset to 1,1) -- matches
    // xsl_transform.c's XSL_LITERAL case exactly.
    execute_element_body(tc, out, tag, std::move(resolved_attrs), body,
                          tc.xctx.context_position, tc.xctx.context_size);
}

// ── Entry point ───────────────────────────────────────────────────────────

std::string xsl_transform(const Node* doc_const, const Stylesheet& ss, const IdIndex* ids,
                           long& nodes_visited, long& templates_matched) {
    Node* doc = const_cast<Node*>(doc_const);
    std::string out;

    // HTML DOCTYPE, matches the raw "#raw" text node xsl_transform()
    // prepends to its result tree.
    out += "<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.01 Transitional//EN\">\n";

    // Root variable scope with the 6 known xmlspec.xsl global param
    // defaults, matching xsl_transform()'s hardcoded var_scope_set calls.
    VarScope root_vars;
    root_vars.set("validity.hacks", "1");
    root_vars.set("show.diff.markup", "0");
    root_vars.set("additional.css", "");
    root_vars.set("additional.title", "");
    root_vars.set("called.by.diffspec", "0");
    root_vars.set("show.ednotes", "1");

    TransformContext tc;
    tc.ss = &ss;
    tc.ids = ids;
    tc.xctx.ids = ids;
    tc.nodes_visited = &nodes_visited;
    tc.templates_matched = &templates_matched;

    const XslTemplate* root_template = nullptr;
    for (const auto& t : ss.templates) {
        if (t.match == "/" && t.mode.empty()) { root_template = &t; break; }
    }

    if (root_template) {
        // Context for the "/" template is the document node itself.
        VarScope tmpl_scope(&root_vars);
        bind_template_params(*root_template, tc, tmpl_scope, doc, 1, 1);
        exec_list_at(root_template->body, tc, out, doc, 1, 1, &tmpl_scope);
    } else if (!doc->children.empty()) {
        // Default: apply_templates(doc->first_child, ..., root_vars) --
        // note this targets the ROOT ELEMENT's *children*, never
        // template-matching the root element itself (a faithfully-
        // preserved c-xalan quirk; see this file's header comment).
        tc.xctx.vars = &root_vars;
        tc.vars = &root_vars;
        Node* root_elem = doc->children.front().get();
        apply_templates(root_elem, tc, "", "", out);
    }

    return out;
}

} // namespace cpp_xalan
