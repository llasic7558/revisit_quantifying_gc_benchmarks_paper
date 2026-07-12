// XPath.hpp — XPath 1.0 (subset) evaluator for cpp-xalan.
//
// Idiomatic C++ port of c-xalan's xpath.c (recursive-descent evaluator),
// plus the IdIndex/build_id_index/generate_id_str and VarScope logic that
// live in xpath.c / xml_parser.c / xsl_transform.c. Ports the algorithm of
// record (benchmarks/c-xalan/xpath.c) faithfully: only the axes/functions/
// operators xpath.c actually implements are supported here (no XPath
// features it lacks were added — see XPath.cpp header comment for the
// notable omissions and one dead-code-preserving bug this port keeps
// bug-for-bug).
//
// Idiomatic substitutions vs the C original (see task brief):
//   - XPathNodeSet (manual array+capacity) -> NodeSet = std::vector<Node*>
//   - IdIndex hash buckets                 -> std::unordered_map (lookup only)
//   - VarScope linked list                 -> parent-linked VarScope class
//   - char*-owned string returns           -> std::string by value
//   - generate_id_str                      -> generate_id(const Node*)
#ifndef CPP_XALAN_XPATH_HPP
#define CPP_XALAN_XPATH_HPP

#include "Dom.hpp"

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace cpp_xalan {

// Non-owning, document-order collection of node pointers. Mirrors c-xalan's
// XPathNodeSet (manual array+capacity).
using NodeSet = std::vector<Node*>;

// XPath id() index: element-id -> Node*, built via a DFS over the tree.
// LOOKUP ONLY -- never iterate this for output, since unordered_map
// iteration order is not deterministic across runs/platforms. Mirrors
// c-xalan's IdIndex hash-bucket table + id_index_insert/id_index_lookup.
class IdIndex {
public:
    // Pre-order DFS (matches c-xalan's build_id_index), inserting every
    // Element's "id" attribute. When duplicate ids occur, the id
    // encountered LAST in document order wins (matches c-xalan: new
    // entries are inserted at the head of the bucket list and lookup scans
    // from the head, so the most-recently-inserted -- i.e. last document-
    // order occurrence -- shadows earlier ones).
    void build(Node* root);
    Node* lookup(const std::string& id) const;

private:
    std::unordered_map<std::string, Node*> map_;
};

// Parent-linked variable/parameter scope chain. Mirrors c-xalan's VarScope
// singly-linked list of VarBinding entries (var_scope_push/set/set_node/
// get_string/get_node). `parent_` is a non-owning back-pointer; scope
// lifetime/ownership belongs to the caller (xsl_transform, a later task),
// matching how c-xalan callers explicitly var_scope_push/var_scope_pop.
class VarScope {
public:
    explicit VarScope(VarScope* parent = nullptr) : parent_(parent) {}

    void set(const std::string& name, const std::string& value);
    void set_node(const std::string& name, Node* node);

    // Walks this scope, then parent_, then its parent, etc. Returns
    // nullopt only if `name` has no binding anywhere in the chain.
    // Returns "" (NOT nullopt) if the nearest matching binding is a
    // node-only binding (set via set_node) -- this exactly matches
    // c-xalan's var_scope_get_string, which returns a non-NULL "" in that
    // case (see XPath.cpp for why this makes eval_expr_string's "try node
    // value" fallback for standalone $var effectively unreachable, exactly
    // as in xpath.c).
    std::optional<std::string> get_string(const std::string& name) const;
    Node* get_node(const std::string& name) const;

private:
    struct Binding {
        std::string name;
        bool is_node = false;
        std::string string_value;   // valid when !is_node
        Node* node_value = nullptr; // valid when is_node
    };
    std::vector<Binding> bindings_;
    VarScope* parent_ = nullptr;
};

// Owns synthetic NodeType::Attribute Node views so the attribute axis
// (@attr / @*) can return Node* like every other axis, bridging Dom.hpp's
// value-type `Attribute` (no identity / node_id, unlike c-xalan's DOMNode-
// for-everything model) to XPath's `NodeSet = vector<Node*>`. Defined in
// XPath.cpp; forward-declared here so XPathContext can hold one. Scoped to
// one XPathContext lineage (see below) so cached pointers never leak
// across documents or alias a stale address from a prior xml_parse() call.
class AttrNodeCache;

// NOTE: no std::shared_ptr here (disallowed for this project). Ownership of
// the AttrNodeCache is single and explicit:
//
//   * The TOP-LEVEL XPathContext -- the one a public xpath_eval_*() entry
//     point is called with -- owns its AttrNodeCache via `owned_attr_cache_`
//     (a std::unique_ptr, default-constructed).
//   * `attr_cache` is a raw, NON-owning view pointer at the cache, used by
//     every read site (eval_step's attribute axis) and copied verbatim by
//     every recursive `XPathContext sub = xctx;` (eval_path, apply_
//     predicates, id()/$var path continuations, etc.).
//   * The custom copy constructor/assignment below copy ONLY `attr_cache`
//     (never `owned_attr_cache_`), so a copy is never an owner -- mirroring
//     how mutation-through-const already works for `ids`/`vars` (raw
//     pointers, shallow through a const XPathContext&).
//
// Lifetime contract: every `sub`/`sub_ctx` copy created during evaluation
// is a stack-scoped temporary nested inside the single call to
// xpath_eval_*(expr, xctx) that owns `xctx`; all such copies are destroyed
// (unwinding the recursion) strictly before the owning top-level
// XPathContext goes out of scope in the caller. So `attr_cache` is always
// valid for the lifetime of any sub-copy that reads it, and any NodeSet /
// Node* the caller gets back from an attribute-axis query remains valid
// only as long as the ORIGINAL top-level XPathContext passed to
// xpath_eval_*() is still alive (same contract shared_ptr offered
// informally before; now explicit instead of implied by shared ownership).
struct XPathContext {
    Node* context_node = nullptr;
    int context_position = 0;   // 1-based
    int context_size = 0;       // size of current iteration
    const IdIndex* ids = nullptr;
    const VarScope* vars = nullptr;
    AttrNodeCache* attr_cache = nullptr; // non-owning; see lifetime contract above

    XPathContext();
    XPathContext(const XPathContext& other);
    XPathContext& operator=(const XPathContext& other);
    ~XPathContext();

private:
    // Only ever non-null in a default-constructed (top-level) instance.
    // Copies/assignments deliberately leave this untouched (null in a
    // fresh copy) -- see lifetime contract above. Declared here (rather
    // than defaulted) because AttrNodeCache is an incomplete type in this
    // header; all five special members are defined in XPath.cpp where
    // AttrNodeCache is complete (standard Pimpl-style requirement for a
    // unique_ptr-to-incomplete-type member).
    std::unique_ptr<AttrNodeCache> owned_attr_cache_;
};

NodeSet     xpath_eval_nodeset(const std::string& expr, const XPathContext& xctx);
std::string xpath_eval_string(const std::string& expr, const XPathContext& xctx);
bool        xpath_eval_boolean(const std::string& expr, const XPathContext& xctx);
double      xpath_eval_number(const std::string& expr, const XPathContext& xctx);

// "N" + hex(node_id) -- matches c-xalan's generate_id_str format "N%x".
std::string generate_id(const Node* n);

} // namespace cpp_xalan

#endif // CPP_XALAN_XPATH_HPP
