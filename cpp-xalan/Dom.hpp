// Dom.hpp — DOM Node tree + XML parser for cpp-xalan.
//
// Idiomatic C++ port of c-xalan's DOMNode + xml_parser.c. Ports the algorithm
// of record (benchmarks/c-xalan/xml_parser.c) faithfully: xml_parse,
// parse_element, parse_content, parse_attr_value, parse_name, decode_entity,
// and the DOM helpers. IdIndex/build_id_index/generate_id_str belong to the
// XPath module (a later task) and are NOT declared here.
#ifndef CPP_XALAN_DOM_HPP
#define CPP_XALAN_DOM_HPP

#include <memory>
#include <string>
#include <vector>

namespace cpp_xalan {

enum class NodeType { Document, Element, Text, Attribute };

struct Attribute { std::string name; std::string value; };

// Forward declaration only: AttrNodeCache is defined in XPath.cpp (XPath
// module, included via XPath.hpp). It needs friend access to Node's private
// explicit-id constructor below so synthetic attribute-axis Node views can
// get an id WITHOUT advancing Dom.cpp's global g_next_node_id counter (see
// that constructor's doc comment, and AttrNodeCache::nodes_for in
// XPath.cpp for why this matters).
class AttrNodeCache;

class Node {
public:
    NodeType type;
    std::string name;                              // tag or attr name ("" if none)
    std::string value;                             // text/attr value ("" if none)
    Node* parent = nullptr;                        // non-owning back-pointer
    std::vector<std::unique_ptr<Node>> children;
    std::vector<Attribute> attrs;
    int node_id = 0;                               // monotonic, for generate-id()

    Node(NodeType t, std::string n, std::string v);
    Node* add_child(std::unique_ptr<Node> c);      // sets c->parent, returns raw ptr
    void  add_attr(std::string n, std::string v);
    const std::string* get_attr(const std::string& n) const;  // nullptr if absent
    std::string text_content() const;              // concatenated descendant text

private:
    // Private, explicit-id constructor for synthetic Node views that must
    // NOT draw from the global monotonic g_next_node_id counter (Dom.cpp).
    // Used exclusively by AttrNodeCache (XPath.cpp) to materialize
    // synthetic NodeType::Attribute Node views for the attribute axis
    // (@attr / @*): those views are read-only query artifacts of
    // evaluating an XPath expression, not parsed-document nodes, so
    // touching g_next_node_id for them would silently offset the ids of
    // every node constructed afterwards (e.g. a later output tree) as a
    // side effect of a read-only query. `explicit_id` is stored as-is, no
    // counter is read or incremented. The normal public 3-arg constructor
    // is unchanged and still auto-increments g_next_node_id for every real
    // parsed/serialized node.
    Node(NodeType t, std::string n, std::string v, int explicit_id);

    friend class AttrNodeCache;
};

std::unique_ptr<Node> xml_parse(const std::string& text);   // returns Document node

} // namespace cpp_xalan

#endif // CPP_XALAN_DOM_HPP
