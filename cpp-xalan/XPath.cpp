// XPath.cpp — faithful C++ port of c-xalan's XPath 1.0 (subset) evaluator
// (benchmarks/c-xalan/xpath.c), plus IdIndex/build_id_index/generate_id_str
// (xml_parser.c) and VarScope (xsl_transform.c).
//
// Only the axes/functions/operators xpath.c actually implements are
// supported (do NOT add XPath features it lacks -- see the notes below,
// discovered while auditing xpath.c line-by-line):
//
//  * xpath.c has NO "and"/"or" boolean operators and NO arithmetic
//    (+ - * div mod) or substring*() functions, despite data/xmlspec.xsl
//    using constructs like `@diff and $show.diff.markup='1'`. Since
//    eval_expr_boolean has no "and"/"or" handling, such an expression
//    falls into the comparison-operator scan, which finds the FIRST
//    top-level '=' (inside "...markup='1'") and splits there, evaluating
//    the entire left-hand side "@diff and $show.diff.markup" as a single
//    "@attr" string expression -- i.e. treating "diff and $show.diff.markup"
//    (spaces included) as one attribute NAME, which never matches a real
//    attribute, yielding "" == "1" == false. This means `X and Y` predicates
//    in the reference stylesheet always evaluate false in the C engine.
//    This port reproduces that behavior exactly by porting the comparison
//    scan character-for-character rather than adding real and/or support.
//
//  * eval_path's multi-step splitting always breaks the expression at the
//    FIRST top-level '/', including when that's the first character of a
//    leading or embedded "//". That yields an EMPTY first step ("") for
//    "//foo" or "a//b", and eval_step("", ...) matches none of its axis
//    checks (see eval_step below) -- so `//` used as a location-path
//    operator always evaluates to an empty node-set in xpath.c, and the
//    (otherwise fully implemented) "descendant-or-self axis (//name)"
//    branch inside eval_step is effectively dead code. This port keeps
//    that branch (ported faithfully, in case some other future caller
//    reaches eval_step directly with an unsplit "//..." step) but also
//    keeps eval_path's literal splitting logic, so the same dead-code
//    behavior emerges naturally rather than being "fixed".
//
//  * local-name()/name() only inspect NODE_ELEMENT targets
//    (`target->type == NODE_ELEMENT`); called on an attribute-axis result
//    they always return "". Ported as-is (not extended to attributes).
//
// Interface-bridging note (Dom.hpp attribute model):
//    Dom.hpp (Task 2) models attributes as a value-type `Attribute{name,
//    value}` in `Node::attrs` -- NOT as `Node` objects (c-xalan's DOMNode
//    models every attribute as a full DOMNode with its own node_id).
//    Since this port's NodeSet is `vector<Node*>` (per task brief), the
//    attribute axis (@attr / @*) needs *some* Node* to return. AttrNodeCache
//    (below) bridges this gap by lazily materializing small, cache-stable
//    synthetic `Node(NodeType::Attribute, name, value, explicit_id)`
//    objects, one per (owner, attribute) pair, owned by the TOP-LEVEL
//    XPathContext (see XPathContext's unique_ptr<AttrNodeCache> and the
//    lifetime contract documented in XPath.hpp) so cached pointers never
//    leak across documents / never alias a stale address from a prior
//    xml_parse() call. Synthetic attribute nodes get their node_id from
//    AttrNodeCache's own private, strictly-negative id space (starting at
//    -1, decrementing per synthetic node created) via Node's private
//    explicit-id constructor -- NOT from Dom.cpp's global g_next_node_id
//    counter, and NOT a constant 0. This means generate-id() on such a
//    node will therefore NOT bit-match c-xalan's generate_id_str for a
//    real attribute DOMNode (a real, intentional divergence), but it does
//    not affect the reference workload: data/xmlspec.xsl never calls
//    generate-id() on an attribute-axis result (verified by inspection);
//    every generate-id() call site targets ".", "..", or a $variable bound
//    to an element via id()). Just as importantly, evaluating an attribute
//    axis is a read-only query and must NEVER perturb g_next_node_id --
//    doing so would silently offset the ids of unrelated nodes constructed
//    later (e.g. a later output tree) as a side effect of a query.
#include "XPath.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace cpp_xalan {

namespace {

// ── Tiny string utilities ──────────────────────────────────────────────

std::string_view trim(std::string_view s) {
    std::size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    std::size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

bool starts_with(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

double to_number(const std::string& s) {
    return std::strtod(s.c_str(), nullptr);
}

// Find character c at top level (outside brackets/parens/quotes). Used for
// the union '|' operator, function-argument commas, and step-separating
// '/' (find_step_slash in xpath.c has an identical body to find_top_level,
// just hardcoded to '/' -- reused here rather than duplicated).
std::size_t find_top_level(std::string_view expr, char c) {
    int bracket = 0, paren = 0;
    char in_quote = 0;
    for (std::size_t i = 0; i < expr.size(); ++i) {
        char ch = expr[i];
        if (in_quote) {
            if (ch == in_quote) in_quote = 0;
            continue;
        }
        if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
        if (ch == '[') ++bracket;
        else if (ch == ']') --bracket;
        else if (ch == '(') ++paren;
        else if (ch == ')') --paren;
        if (bracket == 0 && paren == 0 && ch == c) return i;
    }
    return std::string_view::npos;
}

// Find the first top-level '[' (paren/quote aware only -- matches
// split_step_predicates in xpath.c, which does not track bracket depth
// since it is looking for the first bracket itself).
std::size_t find_first_predicate(std::string_view expr) {
    int paren = 0;
    char in_quote = 0;
    for (std::size_t i = 0; i < expr.size(); ++i) {
        char ch = expr[i];
        if (in_quote) {
            if (ch == in_quote) in_quote = 0;
            continue;
        }
        if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
        if (ch == '(') ++paren;
        else if (ch == ')') --paren;
        if (paren == 0 && ch == '[') return i;
    }
    return std::string_view::npos;
}

// Extract the argument text from "func_name(arg)" given the length of
// "func_name" (i.e. the index of the '(' itself). Honors nested
// parens/quotes when searching for the matching ')'.
std::string extract_func_arg(std::string_view expr, std::size_t name_len) {
    std::size_t start = name_len + 1; // skip the function name + '('
    if (start > expr.size()) return std::string();
    int depth = 1;
    char in_quote = 0;
    std::size_t i = start;
    for (; i < expr.size(); ++i) {
        char ch = expr[i];
        if (in_quote) {
            if (ch == in_quote) in_quote = 0;
            continue;
        }
        if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
        if (ch == '(') ++depth;
        else if (ch == ')') { --depth; if (depth == 0) break; }
    }
    return std::string(expr.substr(start, i - start));
}

// Parse a string literal 'value' or "value" at the start of expr (after
// skipping leading whitespace). Returns nullopt if expr is not a string
// literal.
std::optional<std::string> parse_string_literal(std::string_view expr) {
    std::size_t i = 0;
    while (i < expr.size() && std::isspace(static_cast<unsigned char>(expr[i]))) ++i;
    if (expr.size() - i < 2) return std::nullopt;
    char q = expr[i];
    if (q != '\'' && q != '"') return std::nullopt;
    std::size_t body_start = i + 1;
    std::size_t close = expr.find(q, body_start);
    if (close == std::string_view::npos) return std::nullopt;
    return std::string(expr.substr(body_start, close - body_start));
}

// Extract "$varname" at the start of expr. Returns {0, ""} if expr does not
// start with a valid variable reference. `len` (on success) is the number
// of characters consumed, including the leading '$'.
struct VarRef {
    std::size_t len = 0;
    std::string name;
};

VarRef parse_var_ref(std::string_view expr) {
    if (expr.size() <= 1 || expr[0] != '$') return {};
    std::size_t i = 1;
    while (i < expr.size() &&
           (std::isalnum(static_cast<unsigned char>(expr[i])) ||
            expr[i] == '_' || expr[i] == '-' || expr[i] == '.'))
        ++i;
    if (i <= 1) return {};
    return VarRef{i, std::string(expr.substr(1, i - 1))};
}

// ── Forward declarations (mutual recursion) ─────────────────────────────

NodeSet eval_expr_nodeset(std::string_view expr, const XPathContext& xctx);
std::string eval_expr_string(std::string_view expr, const XPathContext& xctx);
bool eval_expr_boolean(std::string_view expr, const XPathContext& xctx);
NodeSet eval_path(std::string_view expr, const XPathContext& xctx);
NodeSet eval_step(std::string_view step, const XPathContext& xctx);
NodeSet apply_predicates(NodeSet input, std::string_view preds, const XPathContext& xctx);

// ── Descendant-or-self helper (pre-order DFS, matches xpath.c's
//    stack-based traversal order: node itself, then children left-to-right,
//    recursively) ───────────────────────────────────────────────────────

void collect_descendant_or_self(Node* cur, std::string_view test, NodeSet& result) {
    if (cur->type == NodeType::Element && (test == "*" || cur->name == test))
        result.push_back(cur);
    for (auto& c : cur->children) collect_descendant_or_self(c.get(), test, result);
}

} // namespace

// ── AttrNodeCache ────────────────────────────────────────────────────────

class AttrNodeCache {
public:
    const std::vector<Node*>& nodes_for(Node* owner) {
        auto it = cache_.find(owner);
        if (it != cache_.end()) return it->second.views;
        Entry& entry = cache_[owner];
        entry.owned.reserve(owner->attrs.size());
        entry.views.reserve(owner->attrs.size());
        for (const Attribute& a : owner->attrs) {
            // Private, strictly-negative id space: next_synthetic_id_
            // starts at -1 and decrements per synthetic node created here.
            // Deterministic for a given evaluation order (document
            // attribute order within `owner->attrs`, cache-miss order
            // across distinct owners). Real parsed nodes always get ids
            // >= 1 (Dom.cpp's g_next_node_id starts at 1 and only ever
            // increments), so a negative id can never collide with a real
            // node's id, and -- critically -- allocating one here never
            // reads or advances g_next_node_id itself (see Node's private
            // explicit-id constructor in Dom.hpp/Dom.cpp).
            Node* raw = new Node(NodeType::Attribute, a.name, a.value, next_synthetic_id_--);
            auto node = std::unique_ptr<Node>(raw);
            node->parent = owner;
            entry.views.push_back(node.get());
            entry.owned.push_back(std::move(node));
        }
        return entry.views;
    }

private:
    struct Entry {
        std::vector<std::unique_ptr<Node>> owned;
        std::vector<Node*> views;
    };
    std::unordered_map<Node*, Entry> cache_;
    int next_synthetic_id_ = -1;
};

XPathContext::XPathContext()
    : owned_attr_cache_(std::make_unique<AttrNodeCache>()) {
    attr_cache = owned_attr_cache_.get();
}

// Copy ctor/assignment: shallow-copy ONLY the raw `attr_cache` view
// pointer. `owned_attr_cache_` is left default-constructed (null) in the
// copy/target -- copies never own a cache, matching the raw-pointer
// (non-owning) treatment `ids`/`vars` already get. See the lifetime
// contract documented on XPathContext in XPath.hpp.
XPathContext::XPathContext(const XPathContext& other)
    : context_node(other.context_node),
      context_position(other.context_position),
      context_size(other.context_size),
      ids(other.ids),
      vars(other.vars),
      attr_cache(other.attr_cache) {}

XPathContext& XPathContext::operator=(const XPathContext& other) {
    if (this != &other) {
        context_node = other.context_node;
        context_position = other.context_position;
        context_size = other.context_size;
        ids = other.ids;
        vars = other.vars;
        attr_cache = other.attr_cache;
        // owned_attr_cache_ intentionally untouched: assignment never
        // transfers or creates ownership.
    }
    return *this;
}

XPathContext::~XPathContext() = default;

// ── IdIndex ────────────────────────────────────────────────────────────

void IdIndex::build(Node* root) {
    if (!root) return;
    if (root->type == NodeType::Element) {
        const std::string* id = root->get_attr("id");
        if (id) map_[*id] = root; // last document-order occurrence wins
    }
    for (auto& c : root->children) build(c.get());
}

Node* IdIndex::lookup(const std::string& id) const {
    auto it = map_.find(id);
    return it != map_.end() ? it->second : nullptr;
}

// ── VarScope ───────────────────────────────────────────────────────────

void VarScope::set(const std::string& name, const std::string& value) {
    bindings_.push_back(Binding{name, false, value, nullptr});
}

void VarScope::set_node(const std::string& name, Node* node) {
    bindings_.push_back(Binding{name, true, std::string(), node});
}

std::optional<std::string> VarScope::get_string(const std::string& name) const {
    for (const VarScope* s = this; s; s = s->parent_) {
        for (auto it = s->bindings_.rbegin(); it != s->bindings_.rend(); ++it) {
            if (it->name == name) return it->is_node ? std::string() : it->string_value;
        }
    }
    return std::nullopt;
}

Node* VarScope::get_node(const std::string& name) const {
    for (const VarScope* s = this; s; s = s->parent_) {
        for (auto it = s->bindings_.rbegin(); it != s->bindings_.rend(); ++it) {
            if (it->name == name) return it->is_node ? it->node_value : nullptr;
        }
    }
    return nullptr;
}

// ── generate-id() ──────────────────────────────────────────────────────

std::string generate_id(const Node* n) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "N%x", static_cast<unsigned>(n->node_id));
    return std::string(buf);
}

namespace {

// ── Axis + node-test evaluation ──────────────────────────────────────────

NodeSet eval_step(std::string_view step, const XPathContext& xctx) {
    NodeSet result;
    Node* ctx = xctx.context_node;
    if (!ctx) return result;

    std::size_t ws = 0;
    while (ws < step.size() && std::isspace(static_cast<unsigned char>(step[ws]))) ++ws;
    std::string_view p = step.substr(ws);

    // ── Self axis ──
    if (p == ".") {
        result.push_back(ctx);
        return result;
    }

    // ── Parent axis ──
    if (p == "..") {
        if (ctx->parent) result.push_back(ctx->parent);
        return result;
    }

    // ── Attribute axis (@attr) ──
    if (!p.empty() && p[0] == '@') {
        std::string_view aname = p.substr(1);
        const std::vector<Node*>& attr_nodes = xctx.attr_cache->nodes_for(ctx);
        if (aname == "*") {
            for (Node* a : attr_nodes) result.push_back(a);
        } else {
            for (Node* a : attr_nodes) {
                if (a->name == aname) {
                    result.push_back(a);
                    break;
                }
            }
        }
        return result;
    }

    // ── Descendant-or-self axis (//name) ──
    if (p.size() >= 2 && p[0] == '/' && p[1] == '/') {
        std::string_view test = p.substr(2);
        collect_descendant_or_self(ctx, test, result);
        return result;
    }

    // ── self:: axis ──
    if (starts_with(p, "self::")) {
        std::string_view test = p.substr(6);
        if (ctx->type == NodeType::Element && (test == "*" || ctx->name == test))
            result.push_back(ctx);
        return result;
    }

    // ── ancestor:: axis ──
    if (starts_with(p, "ancestor::")) {
        std::string_view test = p.substr(10);
        for (Node* anc = ctx->parent; anc; anc = anc->parent) {
            if (anc->type == NodeType::Element && (test == "*" || anc->name == test))
                result.push_back(anc);
        }
        return result;
    }

    // ── ancestor-or-self:: axis ──
    if (starts_with(p, "ancestor-or-self::")) {
        std::string_view test = p.substr(18);
        for (Node* anc = ctx; anc; anc = anc->parent) {
            if (anc->type == NodeType::Element && (test == "*" || anc->name == test))
                result.push_back(anc);
        }
        return result;
    }

    // ── preceding-sibling:: axis (reverse document order) ──
    if (starts_with(p, "preceding-sibling::")) {
        std::string_view test = p.substr(19);
        if (ctx->parent) {
            std::vector<Node*> tmp;
            for (auto& c : ctx->parent->children) {
                Node* sib = c.get();
                if (sib == ctx) break;
                if (sib->type == NodeType::Element && (test == "*" || sib->name == test))
                    tmp.push_back(sib);
            }
            for (auto it = tmp.rbegin(); it != tmp.rend(); ++it) result.push_back(*it);
        }
        return result;
    }

    // ── following-sibling:: axis ──
    if (starts_with(p, "following-sibling::")) {
        std::string_view test = p.substr(19);
        if (ctx->parent) {
            bool found = false;
            for (auto& c : ctx->parent->children) {
                Node* sib = c.get();
                if (!found) {
                    if (sib == ctx) found = true;
                    continue;
                }
                if (sib->type == NodeType::Element && (test == "*" || sib->name == test))
                    result.push_back(sib);
            }
        }
        return result;
    }

    // ── child::text() ──
    if (p == "text()") {
        for (auto& c : ctx->children)
            if (c->type == NodeType::Text) result.push_back(c.get());
        return result;
    }

    // ── child::* ──
    if (p == "*") {
        for (auto& c : ctx->children)
            if (c->type == NodeType::Element) result.push_back(c.get());
        return result;
    }

    // ── child::name (simple element name) ──
    for (auto& c : ctx->children) {
        if (c->type == NodeType::Element && c->name == p) result.push_back(c.get());
    }
    return result;
}

// ── Predicate evaluation ──────────────────────────────────────────────

NodeSet apply_predicates(NodeSet input, std::string_view preds, const XPathContext& xctx) {
    NodeSet cur = std::move(input);
    std::size_t p = 0;

    while (p < preds.size()) {
        while (p < preds.size() && std::isspace(static_cast<unsigned char>(preds[p]))) ++p;
        if (p >= preds.size() || preds[p] != '[') break;
        ++p; // skip '['

        std::size_t pred_start = p;
        int depth = 1;
        char in_quote = 0;
        while (p < preds.size() && depth > 0) {
            char ch = preds[p];
            if (in_quote) {
                if (ch == in_quote) in_quote = 0;
            } else {
                if (ch == '\'' || ch == '"') in_quote = ch;
                else if (ch == '[') ++depth;
                else if (ch == ']') --depth;
            }
            if (depth > 0) ++p;
        }
        std::string_view pred_text = preds.substr(pred_start, p - pred_start);
        if (p < preds.size() && preds[p] == ']') ++p;

        // Positional predicate detection: [N] where the trimmed text is
        // purely digits.
        std::size_t pp = 0;
        while (pp < pred_text.size() && std::isspace(static_cast<unsigned char>(pred_text[pp]))) ++pp;
        std::size_t pend = pred_text.size();
        while (pend > pp && std::isspace(static_cast<unsigned char>(pred_text[pend - 1]))) --pend;

        bool is_number = true;
        for (std::size_t j = pp; j < pend; ++j) {
            if (!std::isdigit(static_cast<unsigned char>(pred_text[j]))) { is_number = false; break; }
        }

        NodeSet filtered;
        int context_size = static_cast<int>(cur.size());
        for (std::size_t i = 0; i < cur.size(); ++i) {
            XPathContext sub_ctx = xctx;
            sub_ctx.context_node = cur[i];
            sub_ctx.context_position = static_cast<int>(i) + 1;
            sub_ctx.context_size = context_size;

            if (is_number && pend > pp) {
                int pos = std::atoi(std::string(pred_text.substr(pp, pend - pp)).c_str());
                if (static_cast<int>(i) + 1 == pos) filtered.push_back(cur[i]);
            } else {
                if (eval_expr_boolean(pred_text, sub_ctx)) filtered.push_back(cur[i]);
            }
        }
        cur = std::move(filtered);
    }
    return cur;
}

// ── Location path evaluation ───────────────────────────────────────────

NodeSet eval_path(std::string_view expr, const XPathContext& xctx) {
    if (expr.empty()) return {};

    std::size_t slash = find_top_level(expr, '/');

    if (slash == std::string_view::npos) {
        // Single step: axis::nodetest[predicates]
        std::size_t step_end = find_first_predicate(expr);
        std::string_view step = (step_end == std::string_view::npos) ? expr : expr.substr(0, step_end);
        NodeSet raw = eval_step(step, xctx);
        if (step_end != std::string_view::npos) {
            return apply_predicates(std::move(raw), expr.substr(step_end), xctx);
        }
        return raw;
    }

    // Multi-step: first_step / rest. Note: xpath.c computes `rest` the same
    // way whether or not the split point begins a "//" (slash[1]=='/') --
    // both branches are identical in the algorithm of record, which is why
    // "//" mid-path or leading always yields an empty first sub-step (see
    // the file header comment). Ported literally, not "fixed".
    std::size_t first_len = slash;
    std::string_view first_expr = expr.substr(0, first_len);
    std::string_view rest = expr.substr(slash + 1);

    std::size_t step_end = find_first_predicate(first_expr);
    std::string_view step = (step_end == std::string_view::npos) ? first_expr : first_expr.substr(0, step_end);
    NodeSet first_raw = eval_step(step, xctx);
    NodeSet first_set = (step_end != std::string_view::npos)
                             ? apply_predicates(std::move(first_raw), first_expr.substr(step_end), xctx)
                             : std::move(first_raw);

    NodeSet result;
    for (std::size_t i = 0; i < first_set.size(); ++i) {
        XPathContext sub = xctx;
        sub.context_node = first_set[i];
        sub.context_position = static_cast<int>(i) + 1;
        sub.context_size = static_cast<int>(first_set.size());
        NodeSet sub_result = eval_path(rest, sub);
        result.insert(result.end(), sub_result.begin(), sub_result.end());
    }
    return result;
}

// ── Core expression evaluators ─────────────────────────────────────────

NodeSet eval_expr_nodeset(std::string_view expr, const XPathContext& xctx) {
    expr = trim(expr);
    if (expr.empty()) return {};

    // ── $variable reference (node value) ──
    if (expr[0] == '$') {
        VarRef vr = parse_var_ref(expr);
        if (vr.len > 0 && xctx.vars) {
            if (vr.len == expr.size()) {
                Node* node = xctx.vars->get_node(vr.name);
                NodeSet result;
                if (node) result.push_back(node);
                return result;
            }
            if (vr.len < expr.size() && expr[vr.len] == '/') {
                Node* node = xctx.vars->get_node(vr.name);
                if (node) {
                    XPathContext sub = xctx;
                    sub.context_node = node;
                    return eval_path(expr.substr(vr.len + 1), sub);
                }
                return {};
            }
        }
        // else fall through
    }

    // ── Union: expr | expr ──
    std::size_t pipe = find_top_level(expr, '|');
    if (pipe != std::string_view::npos) {
        NodeSet left = eval_expr_nodeset(expr.substr(0, pipe), xctx);
        NodeSet right = eval_expr_nodeset(expr.substr(pipe + 1), xctx);
        left.insert(left.end(), right.begin(), right.end());
        return left;
    }

    // ── id() function ──
    if (expr.size() >= 4 && starts_with(expr, "id(")) {
        std::string arg = extract_func_arg(expr, 2);
        std::string id_val = eval_expr_string(arg, xctx);

        NodeSet result;
        if (!id_val.empty() && xctx.ids) {
            Node* target = xctx.ids->lookup(id_val);
            if (target) result.push_back(target);
        }

        // Check for path continuation: id(@ref)/head
        std::size_t after_paren = 3; // just past "id("
        int depth = 1;
        char iq = 0;
        while (after_paren < expr.size() && depth > 0) {
            char ch = expr[after_paren];
            if (iq) {
                if (ch == iq) iq = 0;
            } else {
                if (ch == '\'' || ch == '"') iq = ch;
                else if (ch == '(') ++depth;
                else if (ch == ')') --depth;
            }
            if (depth > 0) ++after_paren;
        }
        if (after_paren < expr.size()) ++after_paren; // skip ')'

        if (after_paren < expr.size() && expr[after_paren] == '/') {
            ++after_paren;
            std::size_t rest_len = expr.size() - after_paren;
            if (rest_len > 0 && !result.empty()) {
                NodeSet final_result;
                for (Node* n : result) {
                    XPathContext sub = xctx;
                    sub.context_node = n;
                    NodeSet sub_result = eval_path(expr.substr(after_paren), sub);
                    final_result.insert(final_result.end(), sub_result.begin(), sub_result.end());
                }
                return final_result;
            }
        }
        return result;
    }

    // ── Location path ──
    return eval_path(expr, xctx);
}

std::string eval_expr_string(std::string_view expr, const XPathContext& xctx) {
    expr = trim(expr);
    if (expr.empty()) return std::string();

    // ── $variable reference ──
    if (expr[0] == '$') {
        VarRef vr = parse_var_ref(expr);
        if (vr.len > 0 && vr.len == expr.size()) {
            if (xctx.vars) {
                std::optional<std::string> val = xctx.vars->get_string(vr.name);
                if (val) return *val;
                Node* node = xctx.vars->get_node(vr.name);
                if (node) return node->text_content();
            }
            return std::string();
        }
        if (vr.len > 0 && vr.len < expr.size() && expr[vr.len] == '/') {
            NodeSet ns = eval_expr_nodeset(expr, xctx);
            if (!ns.empty()) {
                Node* node = ns.front();
                if (node->type == NodeType::Attribute) return node->value;
                return node->text_content();
            }
            return std::string();
        }
        // $var is part of a larger expression -- fall through
    }

    // ── String literal ──
    if (std::optional<std::string> lit = parse_string_literal(expr)) return *lit;

    // ── Numeric literal (e.g. "1", "42", "3.14") ──
    {
        bool is_num = !expr.empty();
        bool has_dot = false;
        bool has_digit = false;
        for (std::size_t j = 0; j < expr.size() && is_num; ++j) {
            char c = expr[j];
            if (c == '.' && !has_dot) has_dot = true;
            else if (std::isdigit(static_cast<unsigned char>(c))) has_digit = true;
            else is_num = false;
        }
        if (is_num && has_digit) return std::string(expr);
    }

    // ── position() — string value of context position ──
    if (expr == "position()") return std::to_string(xctx.context_position);

    // ── last() — string value of context size ──
    if (expr == "last()") return std::to_string(xctx.context_size);

    // ── generate-id() ──
    if (expr.size() >= 13 && starts_with(expr, "generate-id(")) {
        std::string arg = extract_func_arg(expr, 11);
        if (!arg.empty()) {
            NodeSet ns = eval_expr_nodeset(arg, xctx);
            if (!ns.empty()) return generate_id(ns.front());
            return std::string();
        }
        return generate_id(xctx.context_node);
    }

    // ── local-name() / name() ──
    {
        bool is_local = expr.size() >= 12 && starts_with(expr, "local-name(");
        bool is_name = expr.size() >= 6 && starts_with(expr, "name(");
        if (is_local || is_name) {
            std::size_t fname_len = is_local ? 10 : 4;
            std::string arg = extract_func_arg(expr, fname_len);
            Node* target = xctx.context_node;
            if (!arg.empty()) {
                NodeSet ns = eval_expr_nodeset(arg, xctx);
                if (!ns.empty()) target = ns.front();
            }
            if (target && target->type == NodeType::Element && !target->name.empty()) {
                std::string name = target->name;
                if (is_local) {
                    std::size_t colon = name.find(':');
                    if (colon != std::string::npos) name = name.substr(colon + 1);
                }
                return name;
            }
            return std::string();
        }
    }

    // ── concat() ──
    if (expr.size() >= 8 && starts_with(expr, "concat(")) {
        std::string args = extract_func_arg(expr, 6);
        std::string result;
        std::string_view ap = args;
        while (!ap.empty()) {
            std::size_t comma = find_top_level(ap, ',');
            std::string_view part = (comma == std::string_view::npos) ? ap : ap.substr(0, comma);
            result += eval_expr_string(part, xctx);
            if (comma == std::string_view::npos) break;
            ap = ap.substr(comma + 1);
        }
        return result;
    }

    // ── normalize-space() ──
    if (expr.size() >= 17 && starts_with(expr, "normalize-space(")) {
        std::string arg = extract_func_arg(expr, 15);
        std::string val = !arg.empty()
                               ? eval_expr_string(arg, xctx)
                               : (xctx.context_node ? xctx.context_node->text_content() : std::string());
        std::string result;
        std::size_t r = 0;
        while (r < val.size() && std::isspace(static_cast<unsigned char>(val[r]))) ++r;
        bool in_ws = false;
        for (; r < val.size(); ++r) {
            if (std::isspace(static_cast<unsigned char>(val[r]))) {
                in_ws = true;
            } else {
                if (in_ws && !result.empty()) result += ' ';
                in_ws = false;
                result += val[r];
            }
        }
        return result;
    }

    // ── string() ──
    if (expr.size() >= 8 && starts_with(expr, "string(")) {
        std::string arg = extract_func_arg(expr, 6);
        if (!arg.empty()) return eval_expr_string(arg, xctx);
        return xctx.context_node ? xctx.context_node->text_content() : std::string();
    }

    // ── count() — return count as string ──
    if (expr.size() >= 7 && starts_with(expr, "count(")) {
        std::string arg = extract_func_arg(expr, 5);
        NodeSet ns = eval_expr_nodeset(arg, xctx);
        return std::to_string(ns.size());
    }

    // ── @attr — attribute value ──
    if (!expr.empty() && expr[0] == '@') {
        std::string aname(expr.substr(1));
        const std::string* v = xctx.context_node->get_attr(aname);
        return v ? *v : std::string();
    }

    // ── "." — text content of context node ──
    if (expr == ".") return xctx.context_node->text_content();

    // ── ".." — text content of parent ──
    if (expr == "..") {
        if (xctx.context_node->parent) return xctx.context_node->parent->text_content();
        return std::string();
    }

    // ── text() — concatenate text children ──
    if (expr == "text()") {
        std::string result;
        for (auto& c : xctx.context_node->children)
            if (c->type == NodeType::Text) result += c->value;
        return result;
    }

    // ── General: evaluate as nodeset, return string value of first node ──
    NodeSet ns = eval_expr_nodeset(expr, xctx);
    if (!ns.empty()) {
        Node* node = ns.front();
        if (node->type == NodeType::Attribute) return node->value;
        return node->text_content();
    }
    return std::string();
}

bool eval_expr_boolean(std::string_view expr, const XPathContext& xctx) {
    expr = trim(expr);
    if (expr.empty()) return false;

    // ── $variable reference (standalone $varname: non-empty string = true) ──
    if (expr[0] == '$') {
        VarRef vr = parse_var_ref(expr);
        if (vr.len > 0 && vr.len == expr.size()) {
            if (xctx.vars) {
                std::optional<std::string> val = xctx.vars->get_string(vr.name);
                if (val && !val->empty()) return true;
                Node* node = xctx.vars->get_node(vr.name);
                if (node) return true;
            }
            return false;
        }
        // $var is part of a larger expression -- fall through
    }

    // ── not() ──
    if (expr.size() >= 5 && starts_with(expr, "not(")) {
        std::string arg = extract_func_arg(expr, 3);
        return !eval_expr_boolean(arg, xctx);
    }

    // ── starts-with(str, prefix) ──
    if (expr.size() >= 13 && starts_with(expr, "starts-with(")) {
        std::string args = extract_func_arg(expr, 11);
        std::size_t comma = find_top_level(args, ',');
        if (comma != std::string_view::npos) {
            std::string str1 = eval_expr_string(std::string_view(args).substr(0, comma), xctx);
            std::string str2 = eval_expr_string(std::string_view(args).substr(comma + 1), xctx);
            return starts_with(str1, str2);
        }
        return false;
    }

    // ── contains(str, substr) ──
    if (expr.size() >= 10 && starts_with(expr, "contains(")) {
        std::string args = extract_func_arg(expr, 8);
        std::size_t comma = find_top_level(args, ',');
        if (comma != std::string_view::npos) {
            std::string str1 = eval_expr_string(std::string_view(args).substr(0, comma), xctx);
            std::string str2 = eval_expr_string(std::string_view(args).substr(comma + 1), xctx);
            return str1.find(str2) != std::string::npos;
        }
        return false;
    }

    // ── boolean() ──
    if (expr.size() >= 9 && starts_with(expr, "boolean(")) {
        std::string arg = extract_func_arg(expr, 7);
        return eval_expr_boolean(arg, xctx);
    }

    // ── true() / false() ──
    if (expr == "true()") return true;
    if (expr == "false()") return false;

    // ── self::name — element name test ──
    if (expr.size() >= 7 && starts_with(expr, "self::")) {
        std::string_view test = expr.substr(6);
        return xctx.context_node && xctx.context_node->type == NodeType::Element &&
               xctx.context_node->name == test;
    }

    // ── Comparison operators: =, !=, <, >, <=, >= ──
    {
        int bracket = 0, paren = 0;
        char in_quote = 0;
        for (std::size_t i = 0; i < expr.size(); ++i) {
            char ch = expr[i];
            if (in_quote) {
                if (ch == in_quote) in_quote = 0;
                continue;
            }
            if (ch == '\'' || ch == '"') { in_quote = ch; continue; }
            if (ch == '[') ++bracket;
            else if (ch == ']') --bracket;
            else if (ch == '(') ++paren;
            else if (ch == ')') --paren;

            if (bracket != 0 || paren != 0) continue;

            if (ch == '!' && i + 1 < expr.size() && expr[i + 1] == '=') {
                std::string lhs = eval_expr_string(expr.substr(0, i), xctx);
                std::string rhs = eval_expr_string(expr.substr(i + 2), xctx);
                return lhs != rhs;
            }
            if (ch == '=' && (i == 0 || (expr[i - 1] != '!' && expr[i - 1] != '<' && expr[i - 1] != '>'))) {
                std::string lhs = eval_expr_string(expr.substr(0, i), xctx);
                std::string rhs = eval_expr_string(expr.substr(i + 1), xctx);
                return lhs == rhs;
            }
            if (ch == '>') {
                std::size_t op_len = 1;
                bool is_ge = false;
                if (i + 1 < expr.size() && expr[i + 1] == '=') { op_len = 2; is_ge = true; }
                std::string lhs = eval_expr_string(expr.substr(0, i), xctx);
                std::string rhs = eval_expr_string(expr.substr(i + op_len), xctx);
                double lv = to_number(lhs), rv = to_number(rhs);
                return is_ge ? (lv >= rv) : (lv > rv);
            }
            if (ch == '<') {
                std::size_t op_len = 1;
                bool is_le = false;
                if (i + 1 < expr.size() && expr[i + 1] == '=') { op_len = 2; is_le = true; }
                std::string lhs = eval_expr_string(expr.substr(0, i), xctx);
                std::string rhs = eval_expr_string(expr.substr(i + op_len), xctx);
                double lv = to_number(lhs), rv = to_number(rhs);
                return is_le ? (lv <= rv) : (lv < rv);
            }
        }
    }

    // ── position() — returns a number, but in boolean context check >0 ──
    if (expr == "position()") return xctx.context_position > 0;

    // ── count() ──
    if (expr.size() >= 7 && starts_with(expr, "count(")) {
        std::string arg = extract_func_arg(expr, 5);
        NodeSet ns = eval_expr_nodeset(arg, xctx);
        return !ns.empty();
    }

    // ── @attr — attribute existence ──
    if (!expr.empty() && expr[0] == '@') {
        std::string aname(expr.substr(1));
        return xctx.context_node->get_attr(aname) != nullptr;
    }

    // ── General: evaluate as nodeset, non-empty = true ──
    NodeSet ns = eval_expr_nodeset(expr, xctx);
    return !ns.empty();
}

double eval_expr_number(std::string_view expr, const XPathContext& xctx) {
    expr = trim(expr);
    if (expr.empty()) return 0.0;

    // position()
    if (expr == "position()") return static_cast<double>(xctx.context_position);

    // last()
    if (expr == "last()") return static_cast<double>(xctx.context_size);

    // count(nodeset)
    if (expr.size() >= 7 && starts_with(expr, "count(")) {
        std::string arg = extract_func_arg(expr, 5);
        NodeSet ns = eval_expr_nodeset(arg, xctx);
        return static_cast<double>(ns.size());
    }

    // $variable reference
    if (expr[0] == '$') {
        VarRef vr = parse_var_ref(expr);
        if (vr.len > 0 && vr.len == expr.size() && xctx.vars) {
            std::optional<std::string> val = xctx.vars->get_string(vr.name);
            if (val) return to_number(*val);
        }
        return 0.0;
    }

    // Numeric literal
    return to_number(std::string(expr));
}

} // namespace

// ── Public API ────────────────────────────────────────────────────────

NodeSet xpath_eval_nodeset(const std::string& expr, const XPathContext& xctx) {
    return eval_expr_nodeset(expr, xctx);
}

std::string xpath_eval_string(const std::string& expr, const XPathContext& xctx) {
    return eval_expr_string(expr, xctx);
}

bool xpath_eval_boolean(const std::string& expr, const XPathContext& xctx) {
    return eval_expr_boolean(expr, xctx);
}

double xpath_eval_number(const std::string& expr, const XPathContext& xctx) {
    return eval_expr_number(expr, xctx);
}

} // namespace cpp_xalan
